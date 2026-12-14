#include "fyre/location/qt_location_capability.h"
#include "fyre/motion/qt_motion_capability.h"
#include "fyre/notifications/qt_notifications_capability.h"
#include "fyre/qt/fyre_qt.h"

#include <QDir>
#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTest>

#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <vector>

using namespace fyre::bridge;
using namespace fyre::qt;
using namespace fyre::location;
using namespace fyre::motion;
using namespace fyre::notifications;

namespace {

QString resolveTckDir() {
    const QString envDir = qEnvironmentVariable("FYRE_TCK_DIR").trimmed();
    if (!envDir.isEmpty() && QDir(envDir).exists()) {
        return envDir;
    }
#ifdef FYRE_DEFAULT_TCK_DIR
    const QString defDir = QStringLiteral(FYRE_DEFAULT_TCK_DIR);
    if (QDir(defDir).exists()) {
        return defDir;
    }
#endif
    return QStringLiteral("../fyre-tck");
}

QByteArray readBinaryFile(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    return f.readAll();
}

QJsonObject readJsonObject(const QString& path) {
    const QByteArray raw = readBinaryFile(path);
    return QJsonDocument::fromJson(raw).object();
}

std::optional<UrlContext> urlContextFromString(const QString& name) {
    if (name == QLatin1StringView("navigation")) return UrlContext::Navigation;
    if (name == QLatin1StringView("link")) return UrlContext::Link;
    if (name == QLatin1StringView("share")) return UrlContext::Share;
    if (name == QLatin1StringView("image")) return UrlContext::Image;
    if (name == QLatin1StringView("font")) return UrlContext::Font;
    if (name == QLatin1StringView("deep_link")) return UrlContext::DeepLink;
    return std::nullopt;
}

uint64_t parseJsonUint64(const QJsonObject& obj, const QString& key, const QString& strKey = {}) {
    if (!strKey.isEmpty() && obj.contains(strKey)) {
        bool ok = false;
        const qulonglong v = obj.value(strKey).toString().toULongLong(&ok, 10);
        if (ok) {
            return static_cast<uint64_t>(v);
        }
    }
    const QJsonValue val = obj.value(key);
    if (val.isString()) {
        bool ok = false;
        const qulonglong v = val.toString().toULongLong(&ok, 10);
        return ok ? static_cast<uint64_t>(v) : 0ULL;
    }
    return static_cast<uint64_t>(val.toInteger(0));
}

SubtreeNode parseSubtreeJson(const QJsonObject& obj) {
    SubtreeNode node;
    node.id = parseJsonUint64(obj, QStringLiteral("id"));
    node.kind = static_cast<NodeKind>(obj.value(QStringLiteral("kind")).toInt(1));
    node.tagName = toStdString(obj.value(QStringLiteral("tag_name")).toString());
    node.textValue = toStdString(obj.value(QStringLiteral("text_value")).toString());

    const QJsonArray attrs = obj.value(QStringLiteral("attributes")).toArray();
    for (const QJsonValue& av : attrs) {
        const QJsonObject ao = av.toObject();
        node.setAttribute(
            toStdString(ao.value(QStringLiteral("key")).toString()),
            toStdString(ao.value(QStringLiteral("value")).toString()));
    }

    const QJsonArray children = obj.value(QStringLiteral("children")).toArray();
    node.children.reserve(static_cast<size_t>(children.size()));
    for (const QJsonValue& cv : children) {
        node.children.push_back(parseSubtreeJson(cv.toObject()));
    }
    return node;
}

RenderOp parseRenderOpJson(const QJsonObject& obj) {
    const QString op = obj.value(QStringLiteral("op")).toString();
    if (op == QLatin1StringView("reset_document")) {
        return RenderOp::resetDocument(parseSubtreeJson(obj.value(QStringLiteral("root")).toObject()));
    }
    if (op == QLatin1StringView("set_attribute")) {
        return RenderOp::setAttribute(
            parseJsonUint64(obj, QStringLiteral("node_id")),
            toStdString(obj.value(QStringLiteral("name")).toString()),
            toStdString(obj.value(QStringLiteral("value")).toString()));
    }
    if (op == QLatin1StringView("insert_subtree")) {
        std::optional<NodeId> prevSib;
        if (obj.contains(QStringLiteral("previous_sibling_id"))
            && !obj.value(QStringLiteral("previous_sibling_id")).isNull()) {
            prevSib = parseJsonUint64(obj, QStringLiteral("previous_sibling_id"));
        }
        return RenderOp::insertSubtree(
            parseJsonUint64(obj, QStringLiteral("parent_id")),
            prevSib,
            parseSubtreeJson(obj.value(QStringLiteral("node")).toObject()));
    }
    if (op == QLatin1StringView("set_control_state")) {
        const QJsonObject st = obj.value(QStringLiteral("state")).toObject();
        ControlState cs = ControlState::none();
        if (st.value(QStringLiteral("kind")).toString() == QLatin1StringView("text")) {
            std::optional<int32_t> sStart;
            std::optional<int32_t> sEnd;
            if (!st.value(QStringLiteral("selection_start")).isNull()) {
                sStart = static_cast<int32_t>(st.value(QStringLiteral("selection_start")).toInt());
            }
            if (!st.value(QStringLiteral("selection_end")).isNull()) {
                sEnd = static_cast<int32_t>(st.value(QStringLiteral("selection_end")).toInt());
            }
            cs = ControlState::text(toStdString(st.value(QStringLiteral("value")).toString()), sStart, sEnd);
        }
        return RenderOp::setControlState(
            parseJsonUint64(obj, QStringLiteral("node_id")),
            std::move(cs),
            parseJsonUint64(obj, QStringLiteral("acknowledged_edit_revision")));
    }
    return RenderOp::removeNode(0);
}

RenderCommit parseCommitJson(const QJsonObject& obj) {
    RenderCommit commit;
    commit.tabId = 1;
    commit.sequence = parseJsonUint64(obj, QStringLiteral("sequence"), QStringLiteral("sequence_str"));
    const QJsonArray ops = obj.value(QStringLiteral("ops")).toArray();
    commit.ops.reserve(static_cast<size_t>(ops.size()));
    for (const QJsonValue& ov : ops) {
        commit.ops.push_back(parseRenderOpJson(ov.toObject()));
    }
    return commit;
}

class TckGeolocationProvider final : public LocationProvider {
public:
    QString authorizationStatus() const override { return QStringLiteral("granted"); }
    std::optional<LocationCoordinate> currentPosition(bool, double) override {
        return LocationCoordinate{42.3601, -71.0589, 5.0, 1700000000000.0};
    }
};

class TckMotionProvider final : public MotionProvider {
public:
    bool isAvailable() const override { return true; }
    std::optional<MotionSnapshot> currentMotion() override {
        return MotionSnapshot{
            AccelerationSample{0.1, -9.8, 0.2},
            RotationRateSample{0.01, 0.02, 0.03},
            1700000000100.0,
        };
    }
};

class TckNotificationProvider final : public NotificationProvider {
public:
    QString requestPermission() override { return QStringLiteral("granted"); }
    bool post(const NotificationSpec& spec) override { return !spec.title.isEmpty(); }
};

class TckAliasProbe final : public FyreCapabilityProvider {
public:
    explicit TckAliasProbe(QString id) : m_id(std::move(id)) {}
    QString capabilityId() const override { return m_id; }
    QJsonObject invoke(const QString&, const QJsonObject&) override { return {}; }
private:
    QString m_id;
};

void collectTreeObjects(QObject* root, QList<QObject*>& out) {
    if (root == nullptr) return;
    out.append(root);
    for (QObject* c : root->children()) collectTreeObjects(c, out);
    if (auto* item = qobject_cast<QQuickItem*>(root)) {
        for (QQuickItem* ci : item->childItems()) {
            if (!out.contains(ci)) collectTreeObjects(ci, out);
        }
    }
}

} // namespace

class FyreQtTckTest : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        if (QGuiApplication::platformName() == QLatin1StringView("offscreen")) {
            QFont::insertSubstitution(QStringLiteral("Sans Serif"), QStringLiteral("Helvetica"));
            QFont::insertSubstitution(QStringLiteral("Monospace"), QStringLiteral("Menlo"));
            QGuiApplication::setFont(QFont(QStringLiteral("Helvetica"), 13));
            QtMessageHandler prev = qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString&) {});
            (void)QFontMetricsF(QFontDatabase::systemFont(QFontDatabase::FixedFont)).height();
            qInstallMessageHandler(prev);
        }
        QQuickStyle::setStyle(QStringLiteral("Basic"));
        initFyreQtResources();

        m_tckDir = resolveTckDir();
        QVERIFY2(QDir(m_tckDir + QStringLiteral("/fixtures")).exists(),
                 qPrintable(QStringLiteral("FYRE_TCK_DIR fixtures not found at: %1").arg(m_tckDir)));
    }

    void testWireFixturesValidAndInvalid() {
        const QString wireDir = m_tckDir + QStringLiteral("/fixtures/wire");
        const QJsonObject manifest = readJsonObject(wireDir + QStringLiteral("/manifest.json"));
        QVERIFY(!manifest.isEmpty());

        // 1. All valid binary fixtures
        const QJsonArray validArr = manifest.value(QStringLiteral("valid")).toArray();
        QVERIFY(validArr.size() >= 7);

        for (const QJsonValue& val : validArr) {
            const QJsonObject entry = val.toObject();
            const QString name = entry.value(QStringLiteral("name")).toString();
            const QString binFile = entry.value(QStringLiteral("bin")).toString();
            const QString jsonFile = entry.value(QStringLiteral("json")).toString();
            const QString kind = entry.value(QStringLiteral("record_kind")).toString();

            const QByteArray raw = readBinaryFile(wireDir + QLatin1Char('/') + binFile);
            QVERIFY2(!raw.isEmpty(), qPrintable(binFile));
            const QJsonObject expected = readJsonObject(wireDir + QLatin1Char('/') + jsonFile);
            const std::span<const uint8_t> bytes(
                reinterpret_cast<const uint8_t*>(raw.constData()),
                static_cast<size_t>(raw.size()));

            if (kind == QLatin1StringView("RenderCommit")) {
                const auto res = decodeRenderCommit(bytes);
                QVERIFY2(res.ok(), qPrintable(name + QStringLiteral(": ") + toQString(wireErrorName(res.error))));
                if (name == QLatin1StringView("render_commit_u64_max")) {
                    QCOMPARE(res.value->tabId, std::numeric_limits<uint64_t>::max());
                    QCOMPARE(res.value->sequence, std::numeric_limits<uint64_t>::max());
                    QCOMPARE(res.value->ops.front().subtree.id, std::numeric_limits<uint64_t>::max());
                } else if (name == QLatin1StringView("deep_tree_2000")) {
                    // Apply full 2,000-depth tree into FyreStore without stack overflow!
                    FyreStore deepStore;
                    const FyreStoreApplyResult applyRes = deepStore.applyCommit(*res.value);
                    QVERIFY(applyRes.bridgeResult.applied);
                    QCOMPARE(deepStore.nodeCount(), 2001);
                    const fyre::qt::FyreNode* leaf = deepStore.node(2001);
                    QVERIFY(leaf != nullptr);
                    QCOMPARE(leaf->text, QStringLiteral("deep-leaf-2000"));
                } else {
                    QCOMPARE(res.value->tabId, parseJsonUint64(expected, QStringLiteral("tab_id")));
                    QCOMPARE(res.value->sequence, parseJsonUint64(expected, QStringLiteral("sequence")));
                    QCOMPARE(static_cast<int>(res.value->ops.size()),
                             expected.value(QStringLiteral("ops")).toArray().size());
                }
            } else if (kind == QLatin1StringView("InputEventBundle")) {
                const auto res = decodeInputEventBundle(bytes);
                QVERIFY2(res.ok(), qPrintable(name));
                QCOMPARE(static_cast<int>(res.value->size()), expected.value(QStringLiteral("count")).toInt());
                for (size_t i = 0; i < res.value->size(); ++i) {
                    QCOMPARE(static_cast<uint8_t>((*res.value)[i].tag), static_cast<uint8_t>(i));
                }
            } else if (kind == QLatin1StringView("FontFacePayload")) {
                const auto res = decodeFontFacePayload(bytes);
                QVERIFY2(res.ok(), qPrintable(name));
                QCOMPARE(res.value->nodeId, parseJsonUint64(expected, QStringLiteral("node_id")));
                QCOMPARE(toQString(res.value->family), expected.value(QStringLiteral("family")).toString());
                QVERIFY(res.value->fontBytes.has_value());
                const QByteArray expectedBytes = QByteArray::fromHex(
                    expected.value(QStringLiteral("font_bytes_hex")).toString().toLatin1());
                QCOMPARE(static_cast<qsizetype>(res.value->fontBytes->size()), expectedBytes.size());
            } else if (kind == QLatin1StringView("CSSEnv")) {
                const auto res = decodeCssEnv(bytes);
                QVERIFY2(res.ok(), qPrintable(name));
                QCOMPARE(res.value->safeAreaTop, expected.value(QStringLiteral("safe_area_top")).toDouble());
                QCOMPARE(res.value->safeAreaRight, expected.value(QStringLiteral("safe_area_right")).toDouble());
                QCOMPARE(res.value->safeAreaBottom, expected.value(QStringLiteral("safe_area_bottom")).toDouble());
                QCOMPARE(res.value->safeAreaLeft, expected.value(QStringLiteral("safe_area_left")).toDouble());
                QCOMPARE(res.value->keyboardHeight, expected.value(QStringLiteral("keyboard_height")).toDouble());
            } else if (kind == QLatin1StringView("DialectManifest")) {
                const auto res = decodeDialectManifest(bytes);
                QVERIFY2(res.ok(), qPrintable(name));
                QCOMPARE(toQString(res.value->dialect), expected.value(QStringLiteral("dialect")).toString());
                QCOMPARE(static_cast<int>(res.value->elements.size()),
                         expected.value(QStringLiteral("elements")).toArray().size());
            } else {
                QFAIL(qPrintable(QStringLiteral("Unexpected valid fixture record_kind: %1").arg(kind)));
            }
        }

        // 2. All invalid binary fixtures MUST be rejected with expected WireError
        const QJsonArray invalidArr = manifest.value(QStringLiteral("invalid")).toArray();
        QVERIFY(invalidArr.size() >= 8);

        for (const QJsonValue& val : invalidArr) {
            const QJsonObject entry = val.toObject();
            const QString name = entry.value(QStringLiteral("name")).toString();
            const QString binFile = entry.value(QStringLiteral("bin")).toString();
            const QString kind = entry.value(QStringLiteral("record_kind")).toString();
            QStringList expectedErrors;
            for (const QJsonValue& ev : entry.value(QStringLiteral("expected_errors")).toArray()) {
                expectedErrors.append(ev.toString());
            }

            const QByteArray raw = readBinaryFile(wireDir + QLatin1Char('/') + binFile);
            QVERIFY2(!raw.isEmpty(), qPrintable(binFile));
            const std::span<const uint8_t> bytes(
                reinterpret_cast<const uint8_t*>(raw.constData()),
                static_cast<size_t>(raw.size()));

            WireError err = WireError::Ok;
            bool ok = false;
            if (kind == QLatin1StringView("RenderCommit")) {
                const auto res = decodeRenderCommit(bytes);
                ok = res.ok();
                err = res.error;
            } else if (kind == QLatin1StringView("InputEvent")) {
                const auto res = decodeInputEvent(bytes);
                ok = res.ok();
                err = res.error;
            } else {
                QFAIL(qPrintable(QStringLiteral("Unexpected invalid record_kind: %1").arg(kind)));
            }

            QVERIFY2(!ok, qPrintable(QStringLiteral("Invalid fixture '%1' unexpectedly succeeded!").arg(name)));
            const QString actualName = toQString(wireErrorName(err));
            QVERIFY2(expectedErrors.contains(actualName),
                     qPrintable(QStringLiteral("Fixture '%1' returned %2, expected one of [%3]")
                                    .arg(name, actualName, expectedErrors.join(QStringLiteral(", ")))));
        }
    }

    void testStoreSequenceWraparoundAndAtomicityFixture() {
        const QJsonObject doc = readJsonObject(m_tckDir + QStringLiteral("/fixtures/store/sequence_and_atomicity.json"));
        const QJsonArray cases = doc.value(QStringLiteral("cases")).toArray();
        QCOMPARE(cases.size(), 7);

        for (const QJsonValue& cv : cases) {
            const QJsonObject tc = cv.toObject();
            const QString id = tc.value(QStringLiteral("id")).toString();

            if (id == QLatin1StringView("seq_zero_rejected")) {
                FyreStore store;
                const RenderCommit c = parseCommitJson(tc.value(QStringLiteral("commits")).toArray().first().toObject());
                const FyreStoreApplyResult r = store.applyCommit(c);
                QVERIFY(!r.bridgeResult.applied);
                QVERIFY(r.bridgeResult.needsResync);
                QCOMPARE(store.revision(), 0ULL);
                QCOMPARE(store.nodeCount(), 0);
            } else if (id == QLatin1StringView("seq_duplicate_ignored")) {
                FyreStore store;
                const QJsonArray commits = tc.value(QStringLiteral("commits")).toArray();
                const FyreStoreApplyResult r1 = store.applyCommit(parseCommitJson(commits[0].toObject()));
                QVERIFY(r1.bridgeResult.applied);
                const FyreStoreApplyResult r2 = store.applyCommit(parseCommitJson(commits[1].toObject()));
                QVERIFY(r2.bridgeResult.ignoredDuplicate);
                QCOMPARE(store.revision(), 1ULL);
                QCOMPARE(store.node(1)->attributes.value(QStringLiteral("title")), QStringLiteral("first"));
            } else if (id == QLatin1StringView("seq_gap_rejected_no_mutation")) {
                FyreStore store;
                const QJsonArray commits = tc.value(QStringLiteral("commits")).toArray();
                QVERIFY(store.applyCommit(parseCommitJson(commits[0].toObject())).bridgeResult.applied);
                const FyreStoreApplyResult r2 = store.applyCommit(parseCommitJson(commits[1].toObject()));
                QVERIFY(!r2.bridgeResult.applied);
                QVERIFY(r2.bridgeResult.needsResync);
                QCOMPARE(store.revision(), 1ULL);
                QCOMPARE(store.node(1)->attributes.value(QStringLiteral("state")), QStringLiteral("clean"));
            } else if (id == QLatin1StringView("seq_u64_max_wraps_to_1")) {
                FyreStore store;
                RenderCommit init;
                init.sequence = std::numeric_limits<uint64_t>::max();
                init.ops.push_back(RenderOp::resetDocument(parseSubtreeJson(tc.value(QStringLiteral("initial_tree")).toObject())));
                QVERIFY(store.applyCommit(init).bridgeResult.applied);
                QCOMPARE(store.revision(), std::numeric_limits<uint64_t>::max());

                const QJsonArray steps = tc.value(QStringLiteral("steps")).toArray();
                // Step 0: wrap to 0 rejected
                const FyreStoreApplyResult s0 = store.applyCommit(parseCommitJson(steps[0].toObject().value(QStringLiteral("commit")).toObject()));
                QVERIFY(!s0.bridgeResult.applied);
                QCOMPARE(store.revision(), std::numeric_limits<uint64_t>::max());
                QCOMPARE(store.node(1)->attributes.value(QStringLiteral("step")), QStringLiteral("max"));

                // Step 1: wrap to 1 accepted
                const FyreStoreApplyResult s1 = store.applyCommit(parseCommitJson(steps[1].toObject().value(QStringLiteral("commit")).toObject()));
                QVERIFY(s1.bridgeResult.applied);
                QCOMPARE(store.revision(), 1ULL);
                QCOMPARE(store.node(1)->attributes.value(QStringLiteral("step")), QStringLiteral("wrapped-1"));
            } else if (id == QLatin1StringView("atomic_batch_rollback_duplicate_id")) {
                FyreStore store;
                QVERIFY(store.applyCommit(parseCommitJson(tc.value(QStringLiteral("setup_commit")).toObject())).bridgeResult.applied);
                const FyreStoreApplyResult r = store.applyCommit(parseCommitJson(tc.value(QStringLiteral("failing_commit")).toObject()));
                QVERIFY(!r.bridgeResult.applied);
                QVERIFY(r.bridgeResult.needsResync);
                QCOMPARE(store.revision(), 1ULL);
                QVERIFY(!store.node(1)->attributes.contains(QStringLiteral("k")));
                QCOMPARE(store.node(1)->children.size(), 0);
            } else if (id == QLatin1StringView("atomic_batch_rollback_cycle")) {
                const QJsonArray subcases = tc.value(QStringLiteral("subcases")).toArray();
                for (const QJsonValue& sv : subcases) {
                    FyreStore store;
                    QVERIFY(store.applyCommit(parseCommitJson(tc.value(QStringLiteral("setup_commit")).toObject())).bridgeResult.applied);
                    const FyreStoreApplyResult r = store.applyCommit(
                        parseCommitJson(sv.toObject().value(QStringLiteral("failing_commit")).toObject()));
                    QVERIFY(!r.bridgeResult.applied);
                    QCOMPARE(store.revision(), 1ULL);
                    QVERIFY(!store.node(2)->attributes.contains(QStringLiteral("mutated")));
                    QVERIFY(store.node(3) == nullptr);
                    QVERIFY(store.node(10) == nullptr);
                }
            } else if (id == QLatin1StringView("unidirectional_no_local_attr_mutation")) {
                ProgrammaticMockHost host("qt");
                FyreEngine engine(&host);
                std::vector<InputEvent> emitted;
                host.setInputHook([&](TabId, const InputEvent& ev) { emitted.push_back(ev); });

                FyreTabSession* tab = engine.openTab(QStringLiteral("/tck-unidir"));
                const NodeId targetId = parseJsonUint64(tc, QStringLiteral("node_id"));
                SubtreeNode root;
                root.id = targetId;
                root.kind = NodeKind::Element;
                root.tagName = "TextField";
                const QJsonObject initAttrs = tc.value(QStringLiteral("initial_attributes")).toObject();
                for (auto it = initAttrs.constBegin(); it != initAttrs.constEnd(); ++it) {
                    root.setAttribute(toStdString(it.key()), toStdString(it.value().toString()));
                }
                QCOMPARE(host.emitOps(tab->rawTabId(), {RenderOp::resetDocument(std::move(root))}, 1), Status::Ok);

                const QJsonArray localEdits = tc.value(QStringLiteral("local_edits")).toArray();
                for (const QJsonValue& ev : localEdits) {
                    const QJsonObject eo = ev.toObject();
                    const QJsonArray sel = eo.value(QStringLiteral("selection_utf16")).toArray();
                    ControlState cs = ControlState::text(
                        toStdString(eo.value(QStringLiteral("text")).toString()),
                        static_cast<int32_t>(sel[0].toInt()),
                        static_cast<int32_t>(sel[1].toInt()));
                    const uint64_t rev = tab->store().recordLocalControlEdit(targetId, cs);
                    QCOMPARE(rev, parseJsonUint64(eo, QStringLiteral("edit_revision")));
                    host.dispatchInput(tab->rawTabId(), InputEvent::editControl(targetId, std::move(cs), rev));
                }

                // Invariants: DOM attributes untouched, emitted tags strictly [1, 1], never 7
                QCOMPARE(emitted.size(), static_cast<size_t>(2));
                QCOMPARE(static_cast<uint8_t>(emitted[0].tag), static_cast<uint8_t>(1));
                QCOMPARE(static_cast<uint8_t>(emitted[1].tag), static_cast<uint8_t>(1));
                QCOMPARE(tab->store().node(targetId)->attributes.value(QStringLiteral("value")), QStringLiteral("initial"));
                QCOMPARE(tab->store().node(targetId)->attributes.value(QStringLiteral("data-open")), QStringLiteral("false"));

                // Reconciliation steps
                uint64_t seq = 2;
                const QJsonArray reconSteps = tc.value(QStringLiteral("reconciliation_steps")).toArray();
                for (const QJsonValue& rv : reconSteps) {
                    const QJsonObject ro = rv.toObject();
                    RenderOp op = parseRenderOpJson(ro.value(QStringLiteral("incoming_op")).toObject());
                    QCOMPARE(host.emitOps(tab->rawTabId(), {std::move(op)}, seq++), Status::Ok);
                    const ControlState& eff = tab->store().node(targetId)->controlState;
                    QCOMPARE(toQString(eff.textValue), ro.value(QStringLiteral("expected_displayed_text")).toString());
                    const QJsonArray expSel = ro.value(QStringLiteral("expected_selection_utf16")).toArray();
                    QCOMPARE(eff.selectionStart, std::optional<int32_t>(expSel[0].toInt()));
                    QCOMPARE(eff.selectionEnd, std::optional<int32_t>(expSel[1].toInt()));
                }
            }
        }
    }

    void testSecurityUrlMatrixAndFontExtensionsAndQrcOnlyGuard() {
        const QJsonObject doc = readJsonObject(m_tckDir + QStringLiteral("/fixtures/security/url_and_injection.json"));
        const QJsonArray vectors = doc.value(QStringLiteral("url_vectors")).toArray();
        QVERIFY(vectors.size() >= 26);

        for (const QJsonValue& vv : vectors) {
            const QJsonObject vo = vv.toObject();
            const std::string url = toStdString(vo.value(QStringLiteral("url")).toString());
            const QString cat = vo.value(QStringLiteral("category")).toString();

            for (const QJsonValue& ctxVal : vo.value(QStringLiteral("allowed_contexts")).toArray()) {
                const auto ctx = urlContextFromString(ctxVal.toString());
                QVERIFY(ctx.has_value());
                const auto sanitized = sanitizeUrl(url, *ctx);
                QVERIFY2(sanitized.has_value(),
                         qPrintable(QStringLiteral("Expected ALLOWED for [%1] in context %2")
                                        .arg(cat, ctxVal.toString())));
            }
            for (const QJsonValue& ctxVal : vo.value(QStringLiteral("denied_contexts")).toArray()) {
                const auto ctx = urlContextFromString(ctxVal.toString());
                QVERIFY(ctx.has_value());
                const auto sanitized = sanitizeUrl(url, *ctx);
                QVERIFY2(!sanitized.has_value(),
                         qPrintable(QStringLiteral("Expected DENIED for [%1] in context %2")
                                        .arg(cat, ctxVal.toString())));
            }
        }

        const QJsonObject fontExt = doc.value(QStringLiteral("font_extension_allowlist")).toObject();
        for (const QJsonValue& av : fontExt.value(QStringLiteral("allowed")).toArray()) {
            QVERIFY2(isSafeFontExtension(toStdString(av.toString())), qPrintable(av.toString()));
        }
        for (const QJsonValue& dv : fontExt.value(QStringLiteral("denied")).toArray()) {
            QVERIFY2(!isSafeFontExtension(toStdString(dv.toString())), qPrintable(dv.toString()));
        }

        // QML component URLs MUST be strictly bundled qrc:/
        QVERIFY(FyreElementRegistry::isAllowedQmlComponentUrl(QUrl(QStringLiteral("qrc:/fyre/test/BadgeCard.qml"))));
        QVERIFY(!FyreElementRegistry::isAllowedQmlComponentUrl(QUrl(QStringLiteral("https://evil.example/a.qml"))));
        QVERIFY(!FyreElementRegistry::isAllowedQmlComponentUrl(QUrl(QStringLiteral("file:///tmp/a.qml"))));
    }

    void testCapabilitiesSchemasFixture() {
        const QJsonObject doc = readJsonObject(m_tckDir + QStringLiteral("/fixtures/capabilities/schemas.json"));
        const QJsonArray canonicalIds = doc.value(QStringLiteral("canonical_ids")).toArray();
        const QJsonArray forbiddenAliases = doc.value(QStringLiteral("forbidden_alias_ids")).toArray();
        QCOMPARE(canonicalIds.size(), 7);

        FyreEngine engine;
        QString clipBuf = QStringLiteral("tck-clip");
        QVERIFY(engine.registerCapability(std::make_shared<QtClipboardCapability>(
            [&]() -> std::optional<QString> { return clipBuf; },
            [&](const QString& t) { clipBuf = t; return true; })));
        QVERIFY(engine.registerCapability(std::make_shared<QtFilePickerCapability>(
            [](const QJsonObject&) -> std::vector<PickedFileInfo> {
                return {PickedFileInfo{QStringLiteral("a.txt"), QStringLiteral("file:///tmp/a.txt"), QStringLiteral("text/plain"), 12}};
            })));
        QVERIFY(engine.registerCapability(std::make_shared<QtShareCapability>(
            [](const QString&, const QString&, const QString&) { return true; })));
        QVERIFY(engine.registerCapability(std::make_shared<QtHapticsCapability>(
            [](const QString&) { return true; })));
        QVERIFY(engine.registerCapability(std::make_shared<QtGeolocationCapability>(
            std::make_shared<TckGeolocationProvider>())));
        QVERIFY(engine.registerCapability(std::make_shared<QtMotionCapability>(
            std::make_shared<TckMotionProvider>())));
        QVERIFY(engine.registerCapability(std::make_shared<QtNotificationsCapability>(
            std::make_shared<TckNotificationProvider>())));

        // Verify all 7 canonical IDs registered
        const QStringList regIds = engine.registeredCapabilityIds();
        for (const QJsonValue& cid : canonicalIds) {
            QVERIFY2(regIds.contains(cid.toString()), qPrintable(cid.toString()));
        }

        // Verify all 14 forbidden alias IDs rejected
        for (const QJsonValue& fid : forbiddenAliases) {
            QVERIFY2(!engine.registerCapability(std::make_shared<TckAliasProbe>(fid.toString())),
                     qPrintable(fid.toString()));
        }

        auto invoke = [&](const char* capId, const char* method, const char* payload) -> QJsonObject {
            std::string out;
            const Status st = engine.host()->invokeCapability(capId, method, payload, out);
            if (st != Status::Ok) return {};
            return QJsonDocument::fromJson(QByteArray::fromStdString(out)).object();
        };

        // 1. fyre.clipboard
        QCOMPARE(invoke("fyre.clipboard", "write", "{\"text\":\"ok\"}").value(QStringLiteral("ok")).toBool(), true);
        QCOMPARE(invoke("fyre.clipboard", "read", "{}").value(QStringLiteral("text")).toString(), QStringLiteral("ok"));

        // 2. fyre.filePicker + forbidden methods
        const QJsonObject pickRes = invoke("fyre.filePicker", "pick", "{}");
        QVERIFY(pickRes.contains(QStringLiteral("files")) && pickRes.contains(QStringLiteral("cancelled")));
        const QJsonArray fpForbidden = doc.value(QStringLiteral("capabilities")).toObject()
                                           .value(QStringLiteral("fyre.filePicker")).toObject()
                                           .value(QStringLiteral("forbidden_methods")).toArray();
        for (const QJsonValue& fm : fpForbidden) {
            const QJsonObject err = invoke("fyre.filePicker", toStdString(fm.toString()).c_str(), "{}");
            QVERIFY2(err.contains(QStringLiteral("error")), qPrintable(fm.toString()));
        }

        // 3. fyre.share + forbidden schemes
        QCOMPARE(invoke("fyre.share", "share", "{\"url\":\"https://fyre.dev\"}").value(QStringLiteral("shared")).toBool(), true);
        const QJsonArray shareBadSchemes = doc.value(QStringLiteral("capabilities")).toObject()
                                               .value(QStringLiteral("fyre.share")).toObject()
                                               .value(QStringLiteral("url_forbidden_schemes")).toArray();
        for (const QJsonValue& sc : shareBadSchemes) {
            const std::string payload = "{\"url\":\"" + toStdString(sc.toString()) + "://evil/path\"}";
            const QJsonObject err = invoke("fyre.share", "share", payload.c_str());
            QVERIFY2(err.contains(QStringLiteral("error")), qPrintable(sc.toString()));
        }

        // 4. fyre.haptics
        const QJsonArray styles = doc.value(QStringLiteral("capabilities")).toObject()
                                      .value(QStringLiteral("fyre.haptics")).toObject()
                                      .value(QStringLiteral("methods")).toObject()
                                      .value(QStringLiteral("trigger")).toObject()
                                      .value(QStringLiteral("allowed_styles")).toArray();
        for (const QJsonValue& st : styles) {
            const std::string payload = "{\"style\":\"" + toStdString(st.toString()) + "\"}";
            QCOMPARE(invoke("fyre.haptics", "trigger", payload.c_str()).value(QStringLiteral("ok")).toBool(), true);
        }

        // 5. fyre.geolocation
        const QJsonObject geo = invoke("fyre.geolocation", "getCurrentPosition", "{}");
        QVERIFY(geo.contains(QStringLiteral("latitude")) && geo.contains(QStringLiteral("longitude"))
                && geo.contains(QStringLiteral("accuracy")) && geo.contains(QStringLiteral("timestamp")));
        const QJsonArray stubs = doc.value(QStringLiteral("capabilities")).toObject()
                                     .value(QStringLiteral("fyre.geolocation")).toObject()
                                     .value(QStringLiteral("forbidden_stub_coordinates")).toArray();
        QtGeolocationCapability defaultGeo;
        const QJsonObject defGeo = defaultGeo.invoke(QStringLiteral("getCurrentPosition"), {});
        if (!defGeo.contains(QStringLiteral("error"))) {
            const double lat = defGeo.value(QStringLiteral("latitude")).toDouble();
            const double lon = defGeo.value(QStringLiteral("longitude")).toDouble();
            for (const QJsonValue& sv : stubs) {
                const QJsonObject so = sv.toObject();
                const double eps = so.value(QStringLiteral("epsilon")).toDouble(0.001);
                QVERIFY(!(std::abs(lat - so.value(QStringLiteral("latitude")).toDouble()) < eps
                          && std::abs(lon - so.value(QStringLiteral("longitude")).toDouble()) < eps));
            }
        }

        // 6. fyre.motion
        const QJsonObject mot = invoke("fyre.motion", "requestCurrentMotion", "{}");
        QVERIFY(mot.contains(QStringLiteral("acceleration")) && mot.contains(QStringLiteral("rotationRate"))
                && mot.contains(QStringLiteral("timestamp")));

        // 7. fyre.notifications
        const QJsonObject np = invoke("fyre.notifications", "requestPermission", "{}");
        QCOMPARE(np.value(QStringLiteral("status")).toString(), QStringLiteral("granted"));
        const QJsonObject post = invoke("fyre.notifications", "post", "{\"id\":\"tck-1\",\"title\":\"Hello\"}");
        QCOMPARE(post.value(QStringLiteral("delivered")).toBool(), true);
    }

    void testQmlUint64MaxNodeIdRoundTrip() {
        constexpr NodeId kMax = std::numeric_limits<uint64_t>::max(); // 18446744073709551615
        ProgrammaticMockHost host("qt");
        FyreEngine engine(&host);
        std::vector<InputEvent> events;
        host.setInputHook([&](TabId, const InputEvent& ev) { events.push_back(ev); });

        FyreTabSession* tab = engine.openTab(QStringLiteral("/tck-u64"));
        SubtreeNode root;
        root.id = kMax;
        root.kind = NodeKind::Element;
        root.tagName = "Button";
        root.setAttribute("text", "TCK Max Node");
        QCOMPARE(host.emitOps(tab->rawTabId(), {RenderOp::resetDocument(std::move(root))}, 1), Status::Ok);

        QQuickWindow win;
        win.resize(400, 300);
        QQmlEngine qmlEngine;
        FyreEngine::registerQmlImageProvider(&qmlEngine, &engine.imageLoader());
        QQmlComponent viewComp(&qmlEngine, QUrl(QStringLiteral("qrc:/qt/qml/Fyre/Qt/FyreView.qml")));
        QVERIFY2(viewComp.isReady(), qPrintable(viewComp.errorString()));
        std::unique_ptr<QObject> viewObj(viewComp.createWithInitialProperties({
            {QStringLiteral("engine"), QVariant::fromValue(&engine)},
            {QStringLiteral("session"), QVariant::fromValue(tab)},
            {QStringLiteral("theme"), engine.theme()},
            {QStringLiteral("width"), 400},
            {QStringLiteral("height"), 300},
        }));
        auto* viewItem = qobject_cast<QQuickItem*>(viewObj.get());
        QVERIFY(viewItem != nullptr);
        viewItem->setParentItem(win.contentItem());
        win.show();
        QCoreApplication::processEvents();

        QList<QObject*> all;
        collectTreeObjects(viewItem, all);
        QString qmlNodeId;
        for (QObject* o : all) {
            if (o->property("isFrozenSnapshot").isValid() && o->property("nodeId").toString() == QStringLiteral("18446744073709551615")) {
                qmlNodeId = o->property("nodeId").toString();
                break;
            }
        }
        QCOMPARE(qmlNodeId, QStringLiteral("18446744073709551615"));

        tab->activate(qmlNodeId);
        QCOMPARE(events.size(), static_cast<size_t>(1));
        QCOMPARE(events.front().nodeId, kMax);
    }

private:
    QString m_tckDir;
};

QTEST_MAIN(FyreQtTckTest)
#include "fyre_qt_tck_test.moc"
