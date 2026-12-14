#include "fyre/qt/fyre_qt.h"

#include <QBuffer>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace {

void collectObjectsRecursive(QObject* root, QList<QObject*>& out) {
    if (root == nullptr) {
        return;
    }
    out.append(root);
    for (QObject* child : root->children()) {
        collectObjectsRecursive(child, out);
    }
    if (auto* item = qobject_cast<QQuickItem*>(root)) {
        for (QQuickItem* childItem : item->childItems()) {
            if (!out.contains(childItem)) {
                collectObjectsRecursive(childItem, out);
            }
        }
    }
}

QList<QObject*> findObjectsByInherits(QObject* root, const char* className) {
    QList<QObject*> all;
    collectObjectsRecursive(root, all);
    QList<QObject*> matched;
    for (QObject* obj : all) {
        if (obj->inherits(className)) {
            matched.append(obj);
        }
    }
    return matched;
}

QQuickItem* findNodeViewItem(QObject* root, fyre::bridge::NodeId targetNodeId) {
    const QString targetStr = fyre::qt::nodeIdToString(targetNodeId);
    QList<QObject*> all;
    collectObjectsRecursive(root, all);
    for (QObject* obj : all) {
        auto* item = qobject_cast<QQuickItem*>(obj);
        if (item == nullptr) {
            continue;
        }
        const QVariant v = item->property("nodeId");
        if (v.isValid() && v.toString() == targetStr
            && item->property("isFrozenSnapshot").isValid()) {
            return item;
        }
    }
    return nullptr;
}

QByteArray makeMinimalBmpHeader(uint32_t width, uint32_t height) {
    // 54-byte valid Windows BMP header declaring arbitrary dimensions without allocating pixel payload.
    QByteArray out(54, '\0');
    out[0] = 'B';
    out[1] = 'M';
    auto writeLe32 = [&](int offset, uint32_t v) {
        out[offset + 0] = static_cast<char>(v & 0xFFu);
        out[offset + 1] = static_cast<char>((v >> 8) & 0xFFu);
        out[offset + 2] = static_cast<char>((v >> 16) & 0xFFu);
        out[offset + 3] = static_cast<char>((v >> 24) & 0xFFu);
    };
    auto writeLe16 = [&](int offset, uint16_t v) {
        out[offset + 0] = static_cast<char>(v & 0xFFu);
        out[offset + 1] = static_cast<char>((v >> 8) & 0xFFu);
    };
    writeLe32(2, 54u);    // file size
    writeLe32(10, 54u);   // pixel data offset
    writeLe32(14, 40u);   // BITMAPINFOHEADER size
    writeLe32(18, width);
    writeLe32(22, height);
    writeLe16(26, 1u);    // planes
    writeLe16(28, 24u);   // bits per pixel
    return out;
}

} // namespace

using namespace fyre::bridge;
using namespace fyre::qt;

class FyreQtTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        if (QGuiApplication::platformName() == QLatin1StringView("offscreen")) {
            QFont::insertSubstitution(QStringLiteral("Sans Serif"), QStringLiteral("Helvetica"));
            QFont::insertSubstitution(QStringLiteral("Monospace"), QStringLiteral("Menlo"));
            QGuiApplication::setFont(QFont(QStringLiteral("Helvetica"), 13));
            QtMessageHandler prev = qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString&) {});
            (void)QFontMetricsF(QFontDatabase::systemFont(QFontDatabase::FixedFont)).height();
            (void)QFontMetricsF(QFont(QStringLiteral("Monospace"))).height();
            qInstallMessageHandler(prev);
        }
        QQuickStyle::setStyle(QStringLiteral("Basic"));
        initFyreQtResources();
    }

    void testStyleParserDotChainingAndSemicolons() {
        const QStringList stmts = FyreQtStyleParser::parseStatements(
            u".padding(horizontal=14, vertical=10).background(\"#1f2335\").border(width=2, color=\"#7aa2f7\"); "
            u"radius(12); opacity(0.85); scale(1.05); rotation(15); "
            u"width(240); height(64); minWidth(120); minHeight(32); "
            u"fillWidth(true); fillHeight(false); "
            u"fontSize(18); fontWeight(SemiBold); fontFamily(\"JetBrains Mono\"); "
            u"fontItalic(true); fontMono(true); clip(true); visible(true); "
            u"alignment(Center); spacing(14); margins(top=4, right=6, bottom=8, left=10);");

        QVector<Diagnostic> diags;
        const FyreQtStyle style = FyreQtStyleParser::resolveStyle(stmts, 1, &diags);

        QVERIFY2(diags.isEmpty(), qPrintable(diags.isEmpty() ? QString() : diags.first().message));
        QCOMPARE(style.padLeft, 14.0);
        QCOMPARE(style.padRight, 14.0);
        QCOMPARE(style.padTop, 10.0);
        QCOMPARE(style.padBottom, 10.0);
        QCOMPARE(style.background, QStringLiteral("#1f2335"));
        QCOMPARE(style.borderWidth, 2.0);
        QCOMPARE(style.borderColor, QStringLiteral("#7aa2f7"));
        QCOMPARE(style.radius, 12.0);
        QCOMPARE(style.opacity, 0.85);
        QCOMPARE(style.scale, 1.05);
        QCOMPARE(style.rotation, 15.0);
        QCOMPARE(style.width, 240.0);
        QCOMPARE(style.height, 64.0);
        QCOMPARE(style.minWidth, 120.0);
        QCOMPARE(style.minHeight, 32.0);
        QCOMPARE(style.fillWidth, std::optional<bool>(true));
        QCOMPARE(style.fillHeight, std::optional<bool>(false));
        QCOMPARE(style.fontSize, 18.0);
        QCOMPARE(style.fontWeight, static_cast<int>(QFont::DemiBold));
        QCOMPARE(style.fontFamily, QStringLiteral("JetBrains Mono"));
        QCOMPARE(style.fontItalic, std::optional<bool>(true));
        QCOMPARE(style.fontMono, std::optional<bool>(true));
        QCOMPARE(style.clip, std::optional<bool>(true));
        QCOMPARE(style.visible, std::optional<bool>(true));
        QCOMPARE(style.alignment, QStringLiteral("center"));
        QCOMPARE(style.spacing, 14.0);
        QCOMPARE(style.marginTop, 4.0);
        QCOMPARE(style.marginRight, 6.0);
        QCOMPARE(style.marginBottom, 8.0);
        QCOMPARE(style.marginLeft, 10.0);

        // Verify reset; clears prior modifiers cleanly.
        QVector<Diagnostic> resetDiags;
        const FyreQtStyle resetStyle = FyreQtStyleParser::resolveStyleString(
            u"background(\"#ff0000\"); padding(20); reset; color(\"#9ece6a\");",
            2,
            &resetDiags);
        QVERIFY(resetDiags.isEmpty());
        QVERIFY(resetStyle.background.isEmpty());
        QVERIFY(!resetStyle.hasPadding());
        QCOMPARE(resetStyle.color, QStringLiteral("#9ece6a"));
    }

    void testStyleParserMalformedAndUnknownDiagnosticsAndRejectsDollarSyntax() {
        QVector<Diagnostic> diags;
        const FyreQtStyle style = FyreQtStyleParser::resolveStyleString(
            u"bogusModifier(123); color(\"not-a-color\"); padding(abc); radius(12; opacity(2.5); fontSize(16);",
            7,
            &diags);

        QVERIFY(diags.size() >= 4);
        for (const auto& d : diags) {
            QCOMPARE(d.severity, DiagnosticSeverity::Warning);
            QCOMPARE(d.nodeId, std::optional<NodeId>(7));
        }
        QCOMPARE(style.fontSize, 16.0);

        // Legacy $-prefixed two-way syntax is strictly rejected with FYRE-MOD-004!
        QVector<Diagnostic> dollarDiags;
        const FyreQtStyle dollarStyle = FyreQtStyleParser::resolveStyleString(
            u"sheet(isPresented: $openModal);",
            8,
            &dollarDiags);
        QVERIFY(dollarStyle.presentations.isEmpty());
        bool sawMod004 = false;
        for (const auto& d : dollarDiags) {
            if (d.code == QLatin1StringView("FYRE-MOD-004")) {
                sawMod004 = true;
            }
        }
        QVERIFY(sawMod004);
    }

    void testStoreApplyAllRenderOps() {
        FyreStore store;

        SubtreeNode root;
        root.id = 1;
        root.kind = NodeKind::Element;
        root.tagName = "ColumnLayout";

        SubtreeNode txt;
        txt.id = 2;
        txt.kind = NodeKind::Element;
        txt.tagName = "Text";
        txt.setAttribute("id", "greeting");
        txt.setAttribute("text", "Initial");
        root.children.push_back(std::move(txt));

        RenderCommit c1;
        c1.sequence = 1;
        c1.styleTable = {"color(\"#7aa2f7\")", "fontSize(20)"};
        c1.ops.push_back(RenderOp::resetDocument(std::move(root)));
        c1.ops.push_back(RenderOp::setInternedStyles(2, {0, 1}));

        const FyreStoreApplyResult r1 = store.applyCommit(c1);
        QVERIFY(r1.bridgeResult.applied);
        QCOMPARE(store.nodeCount(), 2);
        QCOMPARE(store.revision(), 1ULL);
        QVERIFY(store.diagnostics().isEmpty());
        QCOMPARE(store.node(2)->resolvedStyle.color, QStringLiteral("#7aa2f7"));
        QCOMPARE(store.node(2)->resolvedStyle.fontSize, 20.0);

        // InsertSubtree + SetAttribute + SetText + ClearStyles (SetResolvedStyles nullopt)
        SubtreeNode badge;
        badge.id = 3;
        badge.kind = NodeKind::Element;
        badge.tagName = "Badge";
        SubtreeNode badgeText;
        badgeText.id = 4;
        badgeText.kind = NodeKind::Text;
        badgeText.textValue = "LIVE";
        badge.children.push_back(std::move(badgeText));

        RenderCommit c2;
        c2.sequence = 2;
        c2.ops.push_back(RenderOp::insertSubtree(1, std::nullopt, std::move(badge)));
        c2.ops.push_back(RenderOp::setAttribute(2, "text", "Updated"));
        c2.ops.push_back(RenderOp::setText(4, "ATOMIC"));
        c2.ops.push_back(RenderOp::setResolvedStyles(2, std::nullopt));

        const FyreStoreApplyResult r2 = store.applyCommit(c2);
        QVERIFY(r2.bridgeResult.applied);
        QCOMPARE(store.nodeCount(), 4);
        QCOMPARE(store.node(1)->children.size(), 2);
        QCOMPARE(store.node(2)->attributes.value(QStringLiteral("text")), QStringLiteral("Updated"));
        QCOMPARE(store.node(4)->text, QStringLiteral("ATOMIC"));
        QVERIFY(store.node(2)->resolvedStyle.color.isEmpty());

        const QVariantMap badgeVar = store.serializeNode(3);
        QCOMPARE(badgeVar.value(QStringLiteral("displayText")).toString(), QStringLiteral("ATOMIC"));

        // RemoveAttribute + RemoveNode
        RenderCommit c3;
        c3.sequence = 3;
        c3.ops.push_back(RenderOp::removeAttribute(2, "text"));
        c3.ops.push_back(RenderOp::removeNode(3));

        const FyreStoreApplyResult r3 = store.applyCommit(c3);
        QVERIFY(r3.bridgeResult.applied);
        QCOMPARE(store.nodeCount(), 2);
        QVERIFY(store.node(3) == nullptr);
        QVERIFY(store.node(4) == nullptr);
        QVERIFY(!store.node(2)->attributes.contains(QStringLiteral("text")));
    }

    void testStoreTagValidationAndFormatting() {
        const std::string vml =
            "<!doctype qt+vml>"
            "<vml><body>"
            "<ColumnLayout>"
            "  <Text id=\"price\" format=\"currency\" currency=\"USD\">1284.5</Text>"
            "  <Text id=\"ratio\" format=\"percent\">0.842</Text>"
            "  <Text id=\"count\" format=\"number\">1284560</Text>"
            "  <Text id=\"ctx\" context=\"errorMessage\"/>"
            "  <button id=\"typo\">Typo Button</button>"
            "  <QuantumFluxWidget id=\"unknown\"><Text>Still alive</Text></QuantumFluxWidget>"
            "</ColumnLayout>"
            "</body></vml>";

        NodeId nextId = 1;
        auto env = parseVmlEnvelope(vml, nextId);
        QVERIFY(env.has_value());

        FyreStore store;
        RenderCommit commit;
        commit.sequence = 1;
        commit.ops.push_back(RenderOp::resetDocument(env->root.cloneIterative()));
        QVERIFY(store.applyCommit(commit).bridgeResult.applied);

        bool sawCasing = false;
        bool sawUnknown = false;
        for (const auto& d : store.diagnostics()) {
            if (d.code == QLatin1StringView("FYRE-TAG-002")) {
                sawCasing = true;
            }
            if (d.code == QLatin1StringView("FYRE-TAG-001")) {
                sawUnknown = true;
            }
        }
        QVERIFY(sawCasing);
        QVERIFY(sawUnknown);

        const LifecycleContext ctx{QStringLiteral("Service unavailable (503)"), 503, QStringLiteral("/lifecycle")};
        QCOMPARE(store.serializeNode(store.findByElementId(u"price")->id, ctx).value(QStringLiteral("displayText")).toString(),
                 QStringLiteral("$1,284.50"));
        QCOMPARE(store.serializeNode(store.findByElementId(u"ratio")->id, ctx).value(QStringLiteral("displayText")).toString(),
                 QStringLiteral("84.2%"));
        QCOMPARE(store.serializeNode(store.findByElementId(u"count")->id, ctx).value(QStringLiteral("displayText")).toString(),
                 QStringLiteral("1,284,560"));
        QCOMPARE(store.serializeNode(store.findByElementId(u"ctx")->id, ctx).value(QStringLiteral("displayText")).toString(),
                 QStringLiteral("Service unavailable (503)"));
        QCOMPARE(store.findByElementId(u"typo")->canonicalTag, QStringLiteral("Button"));
        QVERIFY(store.findByElementId(u"unknown")->unknownTag);
    }

    void testFontRegistry() {
        FyreFontRegistry registry;

        const QStringList candidateFonts = {
            QStringLiteral("/System/Library/Fonts/Supplemental/Courier New.ttf"),
            QStringLiteral("/System/Library/Fonts/Supplemental/Arial.ttf"),
            QStringLiteral("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"),
        };

        bool loadedRealBytes = false;
        for (const QString& path : candidateFonts) {
            QFile f(path);
            if (f.exists() && f.open(QIODevice::ReadOnly)) {
                const QByteArray bytes = f.readAll();
                if (!bytes.isEmpty()) {
                    QVERIFY(registry.registerFontBytes(QStringLiteral("FyreTestFont"), bytes));
                    QVERIFY(registry.isLoaded(QStringLiteral("FyreTestFont")));
                    QVERIFY(!registry.resolveFamily(QStringLiteral("FyreTestFont")).isEmpty());
                    loadedRealBytes = true;
                    break;
                }
            }
        }

        // Invalid bytes fail cleanly
        QVERIFY(!registry.registerFontBytes(QStringLiteral("BrokenFont"), QByteArray("not-a-ttf")));
        QVERIFY(!registry.isLoaded(QStringLiteral("BrokenFont")));

        QVERIFY(registry.registerFromAttributes(QStringLiteral("FyreDisplayMono"), QStringLiteral("system://Menlo")));
        QVERIFY(registry.isLoaded(QStringLiteral("FyreDisplayMono")));
        QCOMPARE(registry.resolveFamily(QStringLiteral("FyreDisplayMono")), QStringLiteral("Menlo"));

        if (loadedRealBytes) {
            QVERIFY(registry.loadedCount() >= 2);
        }

        registry.clearRemoteFonts();
        QCOMPARE(registry.loadedCount(), 0);
        QVERIFY(!registry.isLoaded(QStringLiteral("FyreDisplayMono")));
    }

    void testProceduralImageProvider() {
        FyreProceduralImageProvider provider;

        for (const QString& key : {QStringLiteral("aurora"), QStringLiteral("sunset"), QStringLiteral("emerald")}) {
            QSize outSize;
            const QImage img = provider.requestImage(key, &outSize, QSize(320, 180));
            QVERIFY2(!img.isNull(), qPrintable(key));
            QCOMPARE(img.size(), QSize(320, 180));
            QCOMPARE(outSize, QSize(320, 180));
        }

        QSize brokenSize(10, 10);
        const QImage broken = provider.requestImage(QStringLiteral("broken"), &brokenSize, QSize(320, 180));
        QVERIFY(broken.isNull());
        QVERIFY(!brokenSize.isValid());
    }

    void testEngineSessionAndLiveThemeMedia() {
        FyreEngine engine;
        (void)engine.localMockHost()->registerStylesheet(
            "/styles/test.vss",
            "text/qt+vss",
            ".accent-box { background(\"#7aa2f7\"); }\n"
            "@media (theme: catppuccin) { .accent-box { background(\"#cba6f7\"); } }\n"
            "@media (color-scheme: light) { .accent-box { background(\"#3b6cf5\"); } }\n",
            true);

        (void)engine.localMockHost()->registerRoute(
            "/theme-test",
            "<!doctype qt+vml>"
            "<vml>"
            "<head><link rel=\"stylesheet\" type=\"text/qt+vss\" href=\"/styles/test.vss\"/></head>"
            "<body><ColumnLayout><Card id=\"box\" class=\"accent-box\"><Text>Themed</Text></Card></ColumnLayout></body>"
            "</vml>",
            true);

        FyreTabSession* session = engine.createSession(QStringLiteral("/theme-test"));
        QVERIFY(session != nullptr);
        QCOMPARE(session->diagnosticCount(), 0);
        QCOMPARE(session->store().findByElementId(u"box")->resolvedStyle.background, QStringLiteral("#7aa2f7"));

        engine.setTheme(QStringLiteral("catppuccin"));
        QCOMPARE(engine.themeId(), QStringLiteral("catppuccin"));
        QVERIFY(engine.acceptHeader().contains(QStringLiteral("theme=catppuccin")));
        QCOMPARE(session->store().findByElementId(u"box")->resolvedStyle.background, QStringLiteral("#cba6f7"));

        engine.setTheme(QStringLiteral("system-light"));
        QCOMPARE(engine.themeId(), QStringLiteral("system-light"));
        QVERIFY(engine.acceptHeader().contains(QStringLiteral("color-scheme=light")));
        QCOMPARE(session->store().findByElementId(u"box")->resolvedStyle.background, QStringLiteral("#3b6cf5"));
    }

    void testQmlComponentsLoadZeroWarnings() {
        if (QGuiApplication::platformName() == QLatin1StringView("offscreen")) {
            // Re-warm Qt offscreen font alias table (previous font-registry tests mutate QFontDatabase).
            QtMessageHandler warmPrev = qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString&) {});
            (void)QFontMetricsF(QFontDatabase::systemFont(QFontDatabase::FixedFont)).height();
            (void)QFontMetricsF(QFont(QStringLiteral("Monospace"))).height();
            qInstallMessageHandler(warmPrev);
        }
        static QStringList capturedWarnings;
        capturedWarnings.clear();

        QtMessageHandler prev = qInstallMessageHandler([](QtMsgType type, const QMessageLogContext&, const QString& msg) {
            if (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg) {
                capturedWarnings.append(msg);
            }
        });

        FyreEngine engine;
        (void)engine.localMockHost()->registerRoute(
            "/qml-smoke",
            "<!doctype qt+vml>"
            "<vml><body>"
            "<ColumnLayout spacing=\"12\">"
            "  <Card><Text>Hello Qt Quick</Text><Markdown>**Bold** and `code`</Markdown></Card>"
            "  <RowLayout><Button text=\"Primary\"/><TonalButton text=\"Tonal\"/><Badge text=\"OK\" variant=\"success\"/></RowLayout>"
            "  <RowLayout><Switch text=\"Toggle\" checked=\"true\"/><CheckBox text=\"Check\" checked=\"true\"/><RadioButton text=\"Radio\" checked=\"true\"/></RowLayout>"
            "  <TextField placeholder=\"Name\" value=\"Fyre\"/>"
            "  <Slider from=\"0\" to=\"100\" value=\"42\"/>"
            "  <ProgressBar value=\"0.65\"/>"
            "  <BusyIndicator running=\"false\"/>"
            "  <Image source=\"image://fyre/aurora\" width=\"240\" height=\"120\"/>"
            "  <AnimatedBox offsetX=\"0.5\">Spring</AnimatedBox>"
            "  <PhaseAnimator running=\"false\"/>"
            "  <AnimatedCounter value=\"42\"/>"
            "  <AnimatedVisibility shown=\"true\"><Text>Visible</Text></AnimatedVisibility>"
            "</ColumnLayout>"
            "</body></vml>",
            true);

        FyreTabSession* session = engine.createSession(QStringLiteral("/qml-smoke"));
        QVERIFY(session != nullptr);
        QCOMPARE(session->diagnosticCount(), 0);

        QQmlEngine qmlEngine;
        FyreEngine::registerQmlImageProvider(&qmlEngine, &engine.imageLoader());

        QQmlComponent viewComp(&qmlEngine, QUrl(QStringLiteral("qrc:/qt/qml/Fyre/Qt/FyreView.qml")));
        QVERIFY2(viewComp.isReady(), qPrintable(viewComp.errorString()));

        std::unique_ptr<QObject> instance(viewComp.createWithInitialProperties({
            {QStringLiteral("session"), QVariant::fromValue(session)},
            {QStringLiteral("theme"), engine.theme()},
            {QStringLiteral("width"), 900},
            {QStringLiteral("height"), 700},
        }));
        QVERIFY2(instance != nullptr, qPrintable(viewComp.errorString()));
        QCoreApplication::processEvents();

        qInstallMessageHandler(prev);

        auto* viewItem = qobject_cast<QQuickItem*>(instance.get());
        QVERIFY(viewItem != nullptr);
        QQuickItem* firstLoader = findNodeViewItem(viewItem, session->rawRootNodeId());
        QVERIFY(firstLoader != nullptr);
        QVERIFY(firstLoader->isVisible());
        QVERIFY2(firstLoader->implicitHeight() > 200.0,
                 qPrintable(QStringLiteral("Expected rendered FyreView height > 200, got %1")
                                .arg(firstLoader->implicitHeight())));

        QVERIFY2(capturedWarnings.isEmpty(),
                 qPrintable(QStringLiteral("Unexpected QML warnings:\n") + capturedWarnings.join(u'\n')));
    }

    void testFyreDiagnosticsDedupeRing1024AndStandardCodes() {
        FyreDiagnostics::shared().clear();
        QCOMPARE(FyreDiagnostics::shared().dedupeRingSize(), 0);

        QVERIFY(FyreDiagnostics::shared().emitDiagnostic(
            DiagnosticSeverity::Warning, DiagnosticCodes::kUnknownTag, QStringLiteral("dup-msg"), 1));
        QVERIFY(!FyreDiagnostics::shared().emitDiagnostic(
            DiagnosticSeverity::Warning, DiagnosticCodes::kUnknownTag, QStringLiteral("dup-msg"), 1));
        QCOMPARE(FyreDiagnostics::shared().totalSuppressedCount(), 1ULL);

        for (int i = 0; i < 1050; ++i) {
            QVERIFY(FyreDiagnostics::shared().emitDiagnostic(
                DiagnosticSeverity::Info, DiagnosticCodes::kAttributeSanitized,
                QStringLiteral("unique-diag-%1").arg(i)));
        }
        QCOMPARE(FyreDiagnostics::shared().dedupeRingSize(), FyreDiagnostics::kDedupeRingCapacity);
        QVERIFY(FyreDiagnostics::shared().emitDiagnostic(
            DiagnosticSeverity::Warning, DiagnosticCodes::kUnknownTag, QStringLiteral("dup-msg"), 1));
        FyreDiagnostics::shared().clear();
    }

    void testDynamicElementRegistryQrcOnlySecurityAndFaultIsolation() {
        FyreElementRegistry registry;
        QVERIFY(registry.isKnownTag(u"Button"));
        QVERIFY(registry.isKnownTag(u"NavigationSplitView"));
        QVERIFY(registry.isKnownTag(u"Dialog"));
        QVERIFY(registry.isKnownTag(u"RoundedRectangle"));

        // Reserved lowercase VML envelope tags rejected with FYRE-TAG-004
        QVERIFY(!registry.registerView(QStringLiteral("script"), QUrl(QStringLiteral("qrc:/fyre/test/BadgeCard.qml"))));
        QVERIFY(!registry.registerView(QStringLiteral("vml"), QUrl(QStringLiteral("qrc:/fyre/test/BadgeCard.qml"))));

        // Untrusted remote HTTP(S) and local file:// QML URLs MUST be blocked (P0 RCE defense)!
        QVERIFY(!FyreElementRegistry::isAllowedQmlComponentUrl(QUrl(QStringLiteral("https://evil.example/pwn.qml"))));
        QVERIFY(!FyreElementRegistry::isAllowedQmlComponentUrl(QUrl(QStringLiteral("http://127.0.0.1:8080/x.qml"))));
        QVERIFY(!FyreElementRegistry::isAllowedQmlComponentUrl(QUrl(QStringLiteral("file:///tmp/evil.qml"))));
        QVERIFY(!FyreElementRegistry::isAllowedQmlComponentUrl(QUrl(QStringLiteral("qrc:/fyre/../etc/passwd.qml"))));
        QVERIFY(!registry.registerView(QStringLiteral("RemoteEvil"), QUrl(QStringLiteral("https://evil.example/pwn.qml"))));
        QVERIFY(!registry.registerView(QStringLiteral("FileEvil"), QUrl(QStringLiteral("file:///tmp/evil.qml"))));

        // Invalid tag name emits FYRE-TAG-003
        FyreDiagnostics::shared().clear();
        QVERIFY(!registry.registerView(QStringLiteral("123BadTag"), QUrl(QStringLiteral("qrc:/fyre/test/BadgeCard.qml"))));
        QVERIFY(FyreDiagnostics::shared().totalEmittedCount() >= 1);

        // Bundled qrc:/ custom QML views succeed (valid & intentionally broken to verify FYRE-VIEW-001 isolation)
        QVERIFY(registry.registerView(QStringLiteral("CustomSparkBadge"), QUrl(QStringLiteral("qrc:/fyre/test/BadgeCard.qml"))));
        QVERIFY(registry.registerView(QStringLiteral("BrokenCustomWidget"), QUrl(QStringLiteral("qrc:/fyre/test/BrokenView.qml"))));

        // Register native function
        QVERIFY(registry.registerFunction(QStringLiteral("qt.doubleVal"), [](TabId, NodeId, const QString& argJson) {
            const QJsonDocument d = QJsonDocument::fromJson(argJson.toUtf8());
            const int v = d.object().value(QStringLiteral("n")).toInt(0);
            return QStringLiteral("{\"result\":%1}").arg(v * 2);
        }));

        FyreEngine engine(nullptr, &registry);
        const auto manifest = engine.craneMockHost()->queryDialectManifest();
        QVERIFY(manifest.has_value());
        QVERIFY(std::find(manifest->nativeFunctions.begin(), manifest->nativeFunctions.end(), "qt.doubleVal")
                != manifest->nativeFunctions.end());

        FyreTabSession* tab = engine.openTab();
        std::string fnOut;
        QCOMPARE(engine.host()->invokeNativeFunction(tab->rawTabId(), 1, "qt.doubleVal", "{\"n\":21}", fnOut),
                 Status::Ok);
        QCOMPARE(toQString(fnOut), QStringLiteral("{\"result\":42}"));

        (void)engine.localMockHost()->registerRoute(
            "/custom-views",
            "<!doctype qt+vml><vml><body><ColumnLayout>"
            "<CustomSparkBadge id=\"good\"/>"
            "<BrokenCustomWidget id=\"bad\"><Text>Fallback child</Text></BrokenCustomWidget>"
            "</ColumnLayout></body></vml>",
            true);
        tab->navigate(QStringLiteral("/custom-views"));

        QQmlEngine qmlEngine;
        FyreEngine::registerQmlImageProvider(&qmlEngine, &engine.imageLoader());
        QQmlComponent viewComp(&qmlEngine, QUrl(QStringLiteral("qrc:/qt/qml/Fyre/Qt/FyreView.qml")));
        QVERIFY(viewComp.isReady());

        QtMessageHandler prev = qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString&) {});
        std::unique_ptr<QObject> inst(viewComp.createWithInitialProperties({
            {QStringLiteral("session"), QVariant::fromValue(tab)},
            {QStringLiteral("theme"), engine.theme()},
            {QStringLiteral("width"), 640},
            {QStringLiteral("height"), 480},
        }));
        QCoreApplication::processEvents();
        qInstallMessageHandler(prev);
        QVERIFY(inst != nullptr);

        bool sawViewFault = false;
        for (const auto& d : tab->store().diagnostics()) {
            if (d.code == QLatin1StringView("FYRE-VIEW-001")) {
                sawViewFault = true;
            }
        }
        QVERIFY(sawViewFault);
    }

    void testStyleParserCustomModifierLruCacheCapsSanitizationContextAndAttr() {
        FyreQtStyleParser::clearCache();
        const quint64 genBefore = FyreQtStyleParser::cacheGeneration();

        FyreQtStyleParser::registerCustomModifier(
            QStringLiteral("glassTint"),
            [](const ParsedModifierCall& call, FyreQtStyle& out, QString&) {
                QString v = call.positional.isEmpty() ? QStringLiteral("default") : call.positional.first();
                if (v.size() >= 2 && v.front() == u'"' && v.back() == u'"') {
                    v = v.mid(1, v.size() - 2);
                }
                out.customProperties.insert(QStringLiteral("glassTint"), v);
                return true;
            });
        QVERIFY(FyreQtStyleParser::cacheGeneration() > genBefore);
        QVERIFY(FyreQtStyleParser::hasModifier(u"glassTint"));

        // One-way attr() + custom modifier + LRU hit
        QMap<QString, QString> attrs{{QStringLiteral("data-pad"), QStringLiteral("18")}};
        QVector<Diagnostic> diags;
        const FyreQtStyle s1 = FyreQtStyleParser::resolveStyle(
            {QStringLiteral("padding(attr(data-pad))"), QStringLiteral("glassTint(\"frost\")")},
            1, &diags, ElementModifierCategory::Generic, &attrs);
        QVERIFY(diags.isEmpty());
        QCOMPARE(s1.padTop, 18.0);
        QCOMPARE(s1.customProperties.value(QStringLiteral("glassTint")).toString(), QStringLiteral("frost"));

        const quint64 hitsBefore = FyreQtStyleParser::cacheHits();
        (void)FyreQtStyleParser::resolveStyle(
            {QStringLiteral("padding(attr(data-pad))"), QStringLiteral("glassTint(\"frost\")")},
            1, &diags, ElementModifierCategory::Generic, &attrs);
        QCOMPARE(FyreQtStyleParser::cacheHits(), hitsBefore + 1);

        // 512-entry LRU bound check
        for (int i = 0; i < 550; ++i) {
            (void)FyreQtStyleParser::resolveStyle({QStringLiteral("padding(%1)").arg(i % 40 + i)});
        }
        QVERIFY(FyreQtStyleParser::cacheSize() <= FyreQtStyleParser::kMaxCacheEntries);

        // > 32 KB style string cap -> FYRE-MOD-004
        QVector<Diagnostic> capDiags;
        const QString huge = QStringLiteral("padding(8);").repeated(3500);
        (void)FyreQtStyleParser::resolveStyleString(huge, 2, &capDiags);
        QVERIFY(!capDiags.isEmpty());
        QCOMPARE(capDiags.first().code, QStringLiteral("FYRE-MOD-004"));

        // > 128 modifiers cap -> FYRE-MOD-004
        QVector<Diagnostic> countDiags;
        QStringList manyMods;
        for (int i = 0; i < 140; ++i) {
            manyMods.append(QStringLiteral("padding(4)"));
        }
        (void)FyreQtStyleParser::resolveStyle(manyMods, 3, &countDiags);
        bool sawModCap = false;
        for (const auto& d : countDiags) {
            if (d.code == QLatin1StringView("FYRE-MOD-004")) sawModCap = true;
        }
        QVERIFY(sawModCap);

        // NaN / negative sanitization -> FYRE-ATTR-001
        QVector<Diagnostic> sanDiags;
        const FyreQtStyle sanStyle = FyreQtStyleParser::resolveStyle(
            {QStringLiteral("padding(-10)"), QStringLiteral("opacity(NaN)"), QStringLiteral("width(Inf)")},
            4, &sanDiags);
        QVERIFY(!sanStyle.hasPadding());
        QVERIFY(sanStyle.opacity < 0.0);
        bool sawSan = false;
        for (const auto& d : sanDiags) {
            if (d.code == QLatin1StringView("FYRE-ATTR-001")) sawSan = true;
        }
        QVERIFY(sawSan);

        // VSS context ordering: view modifier before Shape/Text/Image modifier -> FYRE-MOD-003
        QVector<Diagnostic> ctxDiags;
        (void)FyreQtStyleParser::resolveStyle(
            {QStringLiteral("padding(8)"), QStringLiteral("fill(\"#7aa2f7\")")},
            5, &ctxDiags, ElementModifierCategory::Shape);
        bool sawCtx = false;
        for (const auto& d : ctxDiags) {
            if (d.code == QLatin1StringView("FYRE-MOD-003")) sawCtx = true;
        }
        QVERIFY(sawCtx);

        QVERIFY(FyreQtStyleParser::probeModifierSignature(u"padding(12)"));
        QVERIFY(!FyreQtStyleParser::probeModifierSignature(u"padding(-9)"));
        QVERIFY(!FyreQtStyleParser::probeModifierSignature(u"unknownFooMod()"));

        QVERIFY(FyreQtStyleParser::unregisterCustomModifier(QStringLiteral("glassTint")));
    }

    void testUnidirectionalPresentationsCustomEventsAndFrozenSnapshot() {
        FyreEngine engine;
        std::vector<InputEvent> events;
        engine.localMockHost()->setInputHook([&](TabId, const InputEvent& ev) { events.push_back(ev); });

        (void)engine.localMockHost()->registerRoute(
            "/pres-test",
            "<!doctype qt+vml><vml><body><ColumnLayout>"
            "<Button id=\"b1\" open=\"false\" style=\"sheet(isPresented: attr(open), title: 'Settings', dismissEvent: 'dismiss'); onTapGesture(count: 2, action: 'doubleTap');\">Open</Button>"
            "</ColumnLayout></body></vml>",
            true);

        FyreTabSession* tab = engine.openTab(QStringLiteral("/pres-test"));
        const fyre::qt::FyreNode* btn = tab->store().findByElementId(u"b1");
        QVERIFY(btn != nullptr);
        QVERIFY(btn->resolvedStyle.presentations.contains(QStringLiteral("sheet")));
        QCOMPARE(btn->resolvedStyle.eventHandlers.value(QStringLiteral("onTapGesture")).toString(),
                 QStringLiteral("doubleTap"));

        // Valid JSON custom event succeeds (tag = 6, never mutates DOM attribute locally!)
        QVERIFY(tab->dispatchCustomEventJson(btn->id, QStringLiteral("dismiss"), QStringLiteral("{\"reason\":\"user\"}")));
        QCOMPARE(events.size(), static_cast<size_t>(1));
        QCOMPARE(events.back().tag, InputEventTag::CustomEvent);
        QCOMPARE(events.back().name, std::string("dismiss"));
        QCOMPARE(tab->store().node(btn->id)->attributes.value(QStringLiteral("open")), QStringLiteral("false"));

        // Malformed JSON rejected with FYRE-EVT-001
        QVERIFY(!tab->dispatchCustomEventJson(btn->id, QStringLiteral("bad"), QStringLiteral("{broken json")));
        QCOMPARE(events.size(), static_cast<size_t>(1));
        bool sawEvt001 = false;
        for (const auto& d : tab->store().diagnostics()) {
            if (d.code == QLatin1StringView("FYRE-EVT-001")) sawEvt001 = true;
        }
        QVERIFY(sawEvt001);

        // Frozen snapshot marks isFrozenSnapshot = true & QML suppresses events
        const QVariantMap frozen = tab->store().createFrozenSnapshot();
        QVERIFY(frozen.value(QStringLiteral("isFrozenSnapshot")).toBool());

        QQmlEngine qmlEngine;
        FyreEngine::registerQmlImageProvider(&qmlEngine, &engine.imageLoader());
        QQmlComponent nodeComp(&qmlEngine, QUrl(QStringLiteral("qrc:/qt/qml/Fyre/Qt/FyreNodeView.qml")));
        QVERIFY(nodeComp.isReady());
        std::unique_ptr<QObject> frozenItem(nodeComp.createWithInitialProperties({
            {QStringLiteral("session"), QVariant::fromValue(tab)},
            {QStringLiteral("theme"), engine.theme()},
            {QStringLiteral("nodeId"), nodeIdToString(btn->id)},
            {QStringLiteral("staticNodeData"), frozen},
            {QStringLiteral("isFrozenSnapshot"), true},
        }));
        QVERIFY(frozenItem != nullptr);
        QCOMPARE(frozenItem->property("canDispatchEvents").toBool(), false);
    }

    void testAllThirteenRenderOpsInStoreAndSession() {
        ProgrammaticMockHost host("qt");
        FyreEngine engine(&host);
        FyreTabSession* tab = engine.openTab(QStringLiteral("/ops"));

        SubtreeNode root;
        root.id = 1;
        root.kind = NodeKind::Element;
        root.tagName = "ColumnLayout";

        SubtreeNode tf;
        tf.id = 2;
        tf.kind = NodeKind::Element;
        tf.tagName = "TextField";
        tf.setAttribute("aria-label", "Username Input");
        root.children.push_back(std::move(tf));

        QSignalSpy focusSpy(tab, &FyreTabSession::focusChanged);
        QSignalSpy scrollSpy(tab, &FyreTabSession::scrollCommandChanged);
        QSignalSpy a11ySpy(tab, &FyreTabSession::accessibilityAnnouncement);

        std::vector<RenderOp> ops;
        ops.push_back(RenderOp::resetDocument(std::move(root)));
        ops.push_back(RenderOp::setControlState(2, ControlState::text("ada"), 0));
        ops.push_back(RenderOp::setFocus(2));
        ops.push_back(RenderOp::setInteractionStates(2, InteractionBits::kFocus | InteractionBits::kHover));
        ops.push_back(RenderOp::scrollTo(1, 0.0, 240.0, true));
        ops.push_back(RenderOp::scrollIntoView(2, ScrollAnchor::Center, false));
        ops.push_back(RenderOp::setResolvedStyles(2, std::vector<std::string>{"padding(10)"}));
        QCOMPARE(host.emitOps(tab->rawTabId(), ops), Status::Ok);

        QCOMPARE(tab->rawFocusedNodeId(), static_cast<NodeId>(2));
        QCOMPARE(tab->focusedNodeId(), QStringLiteral("2"));
        QVERIFY(focusSpy.count() >= 1);
        QVERIFY(scrollSpy.count() >= 1);
        QCOMPARE(tab->latestScrollCommand().value(QStringLiteral("kind")).toString(),
                 QStringLiteral("scrollIntoView"));

        const QVariantMap ser = tab->nodeVariant(static_cast<NodeId>(2));
        QCOMPARE(ser.value(QStringLiteral("isFocused")).toBool(), true);
        QCOMPARE(ser.value(QStringLiteral("aria")).toMap().value(QStringLiteral("label")).toString(),
                 QStringLiteral("Username Input"));
        QCOMPARE(ser.value(QStringLiteral("aria")).toMap().value(QStringLiteral("role")).toString(),
                 QStringLiteral("textbox"));
        QCOMPARE(ser.value(QStringLiteral("style")).toMap().value(QStringLiteral("padTop")).toDouble(), 10.0);

        tab->reportNodeGeometry(static_cast<NodeId>(2), 10.0, 20.0, 200.0, 38.0, true, 1.0, QStringLiteral("ada"));
        QCOMPARE(host.geometrySnapshot(tab->rawTabId())->hitTest(50.0, 35.0), std::optional<NodeId>(2));
        tab->notifyAccessibilityAnnouncement(static_cast<NodeId>(2), QStringLiteral("Input focused"));
        QCOMPARE(a11ySpy.count(), 1);
    }

    void testNavigationCoordinatorGoHistoryFrozenLruAndErrorBanner() {
        FyreEngine engine;
        for (int i = 0; i < 20; ++i) {
            (void)engine.localMockHost()->registerRoute(
                "/p/" + std::to_string(i),
                "<!doctype qt+vml><vml><body><Text>Page " + std::to_string(i) + "</Text></body></vml>",
                true);
        }

        FyreTabSession* tab = engine.openTab(QStringLiteral("/p/0"));
        for (int i = 1; i < 20; ++i) {
            tab->navigate(QStringLiteral("/p/%1").arg(i));
        }
        QVERIFY(tab->navigation()->frozenSnapshotCount()
                <= static_cast<int>(FyreNavigationCoordinator::kMaxFrozenSnapshots));

        QVERIFY(tab->goHistory(-3));
        QCOMPARE(tab->currentUrl(), QStringLiteral("/p/16"));
        QVERIFY(tab->goHistory(2));
        QCOMPARE(tab->currentUrl(), QStringLiteral("/p/18"));

        // Out of bounds triggers FYRE-NAV-002 banner
        QVERIFY(!tab->goHistory(100));
        QVERIFY(tab->navigation()->errorBanner().value(QStringLiteral("active")).toBool());
        QCOMPARE(tab->navigation()->errorBanner().value(QStringLiteral("code")).toString(),
                 QStringLiteral("FYRE-NAV-002"));
        tab->navigation()->dismissErrorBanner();
        QVERIFY(!tab->navigation()->errorBanner().value(QStringLiteral("active")).toBool());

        // Unsafe scheme triggers FYRE-NAV-001 banner
        tab->navigate(QStringLiteral("javascript:alert(1)"));
        QVERIFY(tab->navigation()->errorBanner().value(QStringLiteral("active")).toBool());
        QCOMPARE(tab->navigation()->errorBanner().value(QStringLiteral("code")).toString(),
                 QStringLiteral("FYRE-NAV-001"));

        // Presentation hints (sheet / fullScreenCover)
        NavigationEvent sheetEv;
        sheetEv.tabId = tab->rawTabId();
        sheetEv.kind = NavigationKind::Committed;
        sheetEv.url = "/sheet-view";
        sheetEv.title = "Inspector Sheet";
        sheetEv.presentationHint = PresentationHint::Sheet;
        tab->navigation()->applyNavigationEvent(sheetEv, {}, tab->store().createFrozenSnapshot());
        QVERIFY(tab->navigation()->activeSheet().value(QStringLiteral("active")).toBool());
        tab->navigation()->dismissSheet();
        QVERIFY(!tab->navigation()->activeSheet().value(QStringLiteral("active")).toBool());
    }

    void testFifoPendingDialogsQueue() {
        FyreEngine engine;
        FyreTabSession* tab = engine.openTab();
        const TabId tid = tab->rawTabId();

        engine.localMockHost()->emitDialog(DialogRequest{1, tid, DialogKind::Alert, "First\nOne", ""});
        engine.localMockHost()->emitDialog(DialogRequest{2, tid, DialogKind::Confirm, "Second\nTwo", ""});
        engine.localMockHost()->emitDialog(DialogRequest{3, tid, DialogKind::Prompt, "Third\nThree", "default"});

        QCOMPARE(tab->pendingDialogCount(), 3);
        QVERIFY(tab->activeDialog().value(QStringLiteral("message")).toString().contains(QStringLiteral("First")));

        tab->respondDialog(true);
        QCOMPARE(tab->pendingDialogCount(), 2);
        QVERIFY(tab->activeDialog().value(QStringLiteral("message")).toString().contains(QStringLiteral("Second")));

        tab->respondDialog(false);
        QCOMPARE(tab->pendingDialogCount(), 1);
        QVERIFY(tab->activeDialog().value(QStringLiteral("message")).toString().contains(QStringLiteral("Third")));

        tab->respondDialog(true, QStringLiteral("answer"));
        QCOMPARE(tab->pendingDialogCount(), 0);
        QVERIFY(!tab->activeDialog().value(QStringLiteral("active")).toBool());
    }

    void testMultiTabEngineWindowCoordinatorDeepLinkAndRestorableState() {
        FyreEngine engine;
        (void)engine.localMockHost()->registerRoute("/tab-a", "<!doctype qt+vml><vml><body><Text>A</Text></body></vml>", true);
        (void)engine.localMockHost()->registerRoute("/tab-b", "<!doctype qt+vml><vml><body><Text>B</Text></body></vml>", true);

        FyreTabSession* t1 = engine.openTab(QStringLiteral("/tab-a"));
        FyreTabSession* t2 = engine.openTab(QStringLiteral("/tab-b"));
        QCOMPARE(engine.tabCount(), 2);
        QCOMPARE(engine.session(t1->rawTabId()), t1);
        QCOMPARE(engine.activeSession(), t2);
        QVERIFY(engine.setActiveTab(t1->rawTabId()));
        QCOMPARE(engine.activeSession(), t1);

        // Window coordinator rejects unsafe schemes, opens safe URLs
        QCOMPARE(engine.windowCoordinator()->openWindow(QStringLiteral("javascript:alert(1)")), 0ULL);
        QCOMPARE(engine.windowCoordinator()->openWindow(QStringLiteral("file:///etc/passwd")), 0ULL);
        const quint64 winId = engine.windowCoordinator()->openWindow(QStringLiteral("/tab-b"), QStringLiteral("Secondary"));
        QVERIFY(winId > 0);
        QVERIFY(engine.windowCoordinator()->closeWindow(winId));

        // Deep link router guards scheme & traversal (routes to active session t1)
        QVERIFY(engine.setActiveTab(t1->rawTabId()));
        engine.deepLinkRouter()->registerScheme(QStringLiteral("fyre"));
        QVERIFY(!engine.deepLinkRouter()->handleDeepLink(QUrl(QStringLiteral("javascript:void(0)"))));
        QVERIFY(!engine.deepLinkRouter()->handleDeepLink(QUrl(QStringLiteral("fyre://app/../../etc/passwd"))));
        QVERIFY(engine.deepLinkRouter()->handleDeepLink(QUrl(QStringLiteral("fyre://tab-b"))));
        QCOMPARE(t1->currentUrl(), QStringLiteral("/tab-b"));

        // 64 KB Restorable Session State round-trip
        const auto jsonOpt = engine.serializeSessionState();
        QVERIFY(jsonOpt.has_value());
        QVERIFY(jsonOpt->size() <= FyreRestorableSessionState::kMaxJsonBytes);

        FyreEngine engine2;
        (void)engine2.localMockHost()->registerRoute("/tab-a", "<!doctype qt+vml><vml><body><Text>A</Text></body></vml>", true);
        (void)engine2.localMockHost()->registerRoute("/tab-b", "<!doctype qt+vml><vml><body><Text>B</Text></body></vml>", true);
        QVERIFY(engine2.restoreSessionStateJson(*jsonOpt));
        QCOMPARE(engine2.tabCount(), 2);

        QVERIFY(engine.closeTab(t2->rawTabId()));
        QCOMPARE(engine.tabCount(), 1);
    }

    void testMemoryPressureFlushStorageAndCommitSequenceGapResync() {
        ProgrammaticMockHost host("qt");
        FyreEngine engine(&host);
        FyreTabSession* tab = engine.openTab(QStringLiteral("/gap"));
        const TabId tid = tab->rawTabId();

        SubtreeNode root;
        root.id = 1;
        root.kind = NodeKind::Element;
        root.tagName = "Text";
        root.setAttribute("text", "Initial");

        std::vector<RenderOp> initOps;
        initOps.push_back(RenderOp::resetDocument(std::move(root)));
        QCOMPARE(host.emitOps(tid, initOps, 1), Status::Ok);
        QCOMPARE(tab->revision(), 1ULL);

        // Gap: skip revision 2, send incremental revision 5 -> FYRE-BRIDGE-001, zero mutation, requestResync!
        FyreDiagnostics::shared().clear();
        std::vector<RenderOp> gapOps;
        gapOps.push_back(RenderOp::setAttribute(1, "text", "Skipped"));
        QCOMPARE(host.emitOps(tid, gapOps, 5), Status::Ok);
        QCOMPARE(tab->store().node(1)->attributes.value(QStringLiteral("text")), QStringLiteral("Initial"));

        bool sawGap = false;
        for (const auto& d : FyreDiagnostics::shared().recentDiagnostics()) {
            if (d.code == QLatin1StringView("FYRE-BRIDGE-001")) sawGap = true;
        }
        QVERIFY(sawGap);

        // Memory pressure & flush storage
        engine.handleMemoryPressure(MemoryPressureLevel::Critical);
        const auto pressures = host.queryRecordedMemoryPressure();
        QVERIFY(!pressures.empty());
        QCOMPARE(pressures.back(), static_cast<uint8_t>(MemoryPressureLevel::Critical));

        engine.flushStorage();
        const auto summary = host.querySummary();
        QVERIFY(summary.has_value());
        QVERIFY(summary->resyncRequestCount >= 1);
    }

    void testNetworkMonitorAutoReloadAndPreserveStoreUnderReplaceOverlay() {
        FyreEngine engine;
        engine.setAutoReloadOnReconnect(true);

        int loadCount = 0;
        (void)engine.localMockHost()->registerDynamicRoute(
            "/live",
            [&](std::string_view, std::string_view, const ClientProfile&) {
                ++loadCount;
                return "<!doctype qt+vml><vml><body><Text id=\"live-txt\">Live Visit #"
                    + std::to_string(loadCount) + "</Text></body></vml>";
            },
            true);
        (void)engine.localMockHost()->registerFailingRoute("/fail-503", 503, "Service Unavailable", false);

        FyreTabSession* tab = engine.openTab(QStringLiteral("/live"));
        QCOMPARE(loadCount, 1);
        QVERIFY(tab->store().findByElementId(u"live-txt") != nullptr);

        ReachabilityState off;
        off.isConnected = false;
        off.interfaceKind = "none";
        engine.networkMonitor()->setSimulatedReachability(off);
        QVERIFY(tab->isOffline());

        ReachabilityState on;
        on.isConnected = true;
        on.interfaceKind = "wifi";
        engine.networkMonitor()->setSimulatedReachability(on);
        QVERIFY(!tab->isOffline());
        QVERIFY(loadCount >= 2);

        // Simulated 503 Replace fallback preserves underlying FyreStore!
        tab->navigate(QStringLiteral("/fail-503"));
        QVERIFY(tab->store().findByElementId(u"live-txt") != nullptr);
        QVERIFY(tab->lifecycleTemplateVariant().value(QStringLiteral("active")).toBool());
    }

    void testFontRegistryHttpFetchDiskCacheCssLevel4AndFontFaceEvents() {
        QTemporaryDir cacheDir;
        QVERIFY(cacheDir.isValid());

        QByteArray realFontBytes;
        for (const QString& path : {
                 QStringLiteral("/System/Library/Fonts/Supplemental/Courier New.ttf"),
                 QStringLiteral("/System/Library/Fonts/Supplemental/Arial.ttf"),
                 QStringLiteral("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"),
             }) {
            QFile f(path);
            if (f.exists() && f.open(QIODevice::ReadOnly)) {
                realFontBytes = f.readAll();
                if (!realFontBytes.isEmpty()) break;
            }
        }

        FyreEngine engine;
        engine.fontRegistry().setDiskCacheDirectory(cacheDir.path());

        int fetchCalls = 0;
        engine.fontRegistry().setRemoteFetcher([&](const QString& url, auto done) {
            ++fetchCalls;
            if (url.contains(QStringLiteral("bad.ttf"))) {
                done({}, QStringLiteral("HTTP 404"));
            } else {
                done(realFontBytes, {});
            }
        });

        std::vector<InputEvent> customEvs;
        engine.localMockHost()->setInputHook([&](TabId, const InputEvent& ev) {
            if (ev.tag == InputEventTag::CustomEvent) customEvs.push_back(ev);
        });

        (void)engine.localMockHost()->registerRoute(
            "/fonts-ev",
            "<!doctype qt+vml><vml><body>"
            "<FontFace id=\"ff-ok\" family=\"RemoteSans\" src=\"https://cdn.example.com/ok.ttf\" weight=\"700\" style=\"italic\"/>"
            "<FontFace id=\"ff-bad\" family=\"MissingSans\" src=\"https://cdn.example.com/bad.ttf\"/>"
            "</body></vml>",
            true);

        FyreTabSession* tab = engine.openTab(QStringLiteral("/fonts-ev"));
        const fyre::qt::FyreNode* okNode = tab->store().findByElementId(u"ff-ok");
        const fyre::qt::FyreNode* badNode = tab->store().findByElementId(u"ff-bad");
        QVERIFY(okNode != nullptr);
        QVERIFY(badNode != nullptr);

        tab->loadFontFaceNode(badNode->id, QStringLiteral("MissingSans"), QStringLiteral("https://cdn.example.com/bad.ttf"));
        bool sawErrorEvent = false;
        for (const auto& ev : customEvs) {
            if (ev.name == "error") sawErrorEvent = true;
        }
        QVERIFY(sawErrorEvent);

        if (!realFontBytes.isEmpty()) {
            tab->loadFontFaceNode(
                okNode->id, QStringLiteral("RemoteSans"), QStringLiteral("https://cdn.example.com/ok.ttf"),
                QStringLiteral("700"), QStringLiteral("italic"));
            QVERIFY(engine.fontRegistry().isLoaded(QStringLiteral("RemoteSans")));
            QVERIFY(QFile::exists(engine.fontRegistry().cachedFilePathForUrl(QStringLiteral("https://cdn.example.com/ok.ttf"))));

            const auto matched = engine.fontRegistry().matchFontFace(QStringLiteral("RemoteSans"), 700, QStringLiteral("italic"));
            QVERIFY(matched.has_value());
            QCOMPARE(matched->weight, 700);
            QCOMPARE(matched->style, QStringLiteral("italic"));

            FyreFontRegistry second;
            second.setDiskCacheDirectory(cacheDir.path());
            int secondFetches = 0;
            second.setRemoteFetcher([&](const QString&, auto done) {
                ++secondFetches;
                done({}, QStringLiteral("should not hit network"));
            });
            QVERIFY(second.registerFromAttributes(QStringLiteral("RemoteSans"), QStringLiteral("https://cdn.example.com/ok.ttf")));
            QCOMPARE(secondFetches, 0);
        }
    }

    void testImageLoaderBoundedLruAndAsyncImagePhaseSlots() {
        FyreImageLoader loader(2, 1024 * 1024);
        QByteArray pngBytes;
        {
            QImage img(16, 16, QImage::Format_ARGB32);
            img.fill(Qt::cyan);
            QBuffer buf(&pngBytes);
            buf.open(QIODevice::WriteOnly);
            QVERIFY(img.save(&buf, "PNG"));
        }

        loader.setRemoteFetcher([&](const QString& url, auto done) {
            if (url.contains(QStringLiteral("fail"))) {
                done({}, QStringLiteral("404"));
            } else {
                done(pngBytes, {});
            }
        });

        loader.requestLoad(QStringLiteral("https://img.example.com/1.png"));
        loader.requestLoad(QStringLiteral("https://img.example.com/2.png"));
        QCOMPARE(loader.phaseForUrl(QStringLiteral("https://img.example.com/1.png")), QStringLiteral("success"));
        QCOMPARE(loader.entryCount(), static_cast<std::size_t>(2));

        loader.requestLoad(QStringLiteral("https://img.example.com/3.png"));
        QCOMPARE(loader.entryCount(), static_cast<std::size_t>(2));

        loader.requestLoad(QStringLiteral("https://img.example.com/fail.png"));
        QCOMPARE(loader.phaseForUrl(QStringLiteral("https://img.example.com/fail.png")), QStringLiteral("failure"));

        FyreAsyncImageProvider provider(&loader);
        QSize sz;
        const QImage served = provider.requestImage(
            QString::fromUtf8(QUrl::toPercentEncoding(QStringLiteral("https://img.example.com/3.png"))),
            &sz, QSize());
        QVERIFY(!served.isNull());
        QCOMPARE(sz, QSize(16, 16));
    }

    void testEnvironmentMonitorPhysicalCssEnvAndDevToolsIntegration() {
        FyreEngine engine;
        FyreTabSession* tab = engine.openTab();

        engine.environmentMonitor()->setReducedMotion(true);
        engine.environmentMonitor()->setHighContrast(true);
        engine.environmentMonitor()->setSafeAreaInsets(59.0, 0.0, 34.0, 12.5, 336.25);
        QVERIFY(tab->reducedMotion());
        QVERIFY(engine.acceptHeader().contains(QStringLiteral("high-contrast=true")));

        const CSSEnv env = engine.environmentMonitor()->cssEnv();
        QCOMPARE(env.safeAreaTop, 59.0);
        QCOMPARE(env.safeAreaRight, 0.0);
        QCOMPARE(env.safeAreaBottom, 34.0);
        QCOMPARE(env.safeAreaLeft, 12.5);
        QCOMPARE(env.keyboardHeight, 336.25);

        DevToolsOptions opts;
        opts.port = 9333;
        const auto info = engine.startDevTools(opts);
        QVERIFY(info.has_value() && info->active);
        QVERIFY(engine.devToolsInfo().has_value() && engine.devToolsInfo()->active);
        engine.stopDevTools();
    }

    void testSwiftUiParityControlsRenderZeroQmlWarnings() {
        static QStringList warnings;
        warnings.clear();

        QtMessageHandler prev = qInstallMessageHandler([](QtMsgType type, const QMessageLogContext&, const QString& msg) {
            if (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg) {
                warnings.append(msg);
            }
        });

        FyreEngine engine;
        (void)engine.localMockHost()->registerRoute(
            "/parity-all",
            "<!doctype qt+vml><vml><body>"
            "<NavigationStack>"
            "  <Section header=\"Containers\" footer=\"All SwiftUI-parity containers\">"
            "    <GroupBox title=\"Group\"><LabeledContent label=\"Key\" value=\"Val\"/></GroupBox>"
            "    <DisclosureGroup title=\"More\" isExpanded=\"true\"><Text>Inside</Text></DisclosureGroup>"
            "    <List><Text>Item 1</Text><Text>Item 2</Text></List>"
            "    <Table headers=\"Name,Role\"><RowLayout><Text>Ada</Text><Text>Engineer</Text></RowLayout></Table>"
            "    <Form><Stepper label=\"Count\" value=\"3\" min=\"0\" max=\"10\"/></Form>"
            "    <LazyVStack><Text>LV</Text></LazyVStack>"
            "    <LazyHStack><Text>LH</Text></LazyHStack>"
            "    <LazyVGrid columns=\"2\"><Text>G1</Text><Text>G2</Text></LazyVGrid>"
            "    <LazyHGrid columns=\"2\"><Text>H1</Text><Text>H2</Text></LazyHGrid>"
            "    <TabView currentIndex=\"0\"><Card title=\"One\"><Text>T1</Text></Card><Card title=\"Two\"><Text>T2</Text></Card></TabView>"
            "    <HSplitView height=\"120\"><Text>Left</Text><Text>Right</Text></HSplitView>"
            "    <VSplitView height=\"120\"><Text>Top</Text><Text>Bottom</Text></VSplitView>"
            "    <NavigationSplitView height=\"120\"><Text>Side</Text><Text>Detail</Text></NavigationSplitView>"
            "  </Section>"
            "  <Section header=\"Controls &amp; Shapes\">"
            "    <NavigationLink destination=\"/parity-all\">Nav Link</NavigationLink>"
            "    <Menu title=\"Actions\"><Button>Copy</Button></Menu>"
            "    <Picker label=\"API\" options=\"Metal,Vulkan\" selection=\"Metal\"/>"
            "    <ComboBox label=\"Mode\" options=\"Fast,Accurate\" selection=\"Fast\"/>"
            "    <DatePicker label=\"Date\" value=\"2026-12-13\"/>"
            "    <ColorPicker label=\"Tint\" value=\"#7aa2f7\"/>"
            "    <Gauge value=\"72\" min=\"0\" max=\"100\" label=\"Load\"/>"
            "    <Gauge value=\"45\" min=\"0\" max=\"100\" gaugeStyle=\"circular\"/>"
            "    <ZStack><Circle size=\"48\" style=\"fill('#7aa2f7');\"/><Text>Z</Text></ZStack>"
            "    <Rectangle width=\"60\" height=\"24\" style=\"fill('#9ece6a');\"/>"
            "    <RoundedRectangle cornerRadius=\"8\" width=\"60\" height=\"24\" style=\"stroke('#7aa2f7', lineWidth: 2);\"/>"
            "    <Capsule width=\"64\" height=\"24\" style=\"fill('#bb9af7');\"/>"
            "    <Ellipse width=\"64\" height=\"32\" style=\"trim(from: 0.0, to: 0.7); stroke('#e0af68', lineWidth: 3);\"/>"
            "    <KeyframeAnimator running=\"false\">KF</KeyframeAnimator>"
            "    <AsyncImage url=\"image://fyre/aurora\" width=\"120\" height=\"60\"/>"
            "    <ContentUnavailableView title=\"Empty\" description=\"Nothing here\"/>"
            "    <Dialog title=\"Confirm\" open=\"false\"><Text>Dialog body</Text></Dialog>"
            "  </Section>"
            "</NavigationStack>"
            "</body></vml>",
            true);

        FyreTabSession* tab = engine.openTab(QStringLiteral("/parity-all"));
        QCOMPARE(tab->diagnosticCount(), 0);

        QQmlEngine qmlEngine;
        FyreEngine::registerQmlImageProvider(&qmlEngine, &engine.imageLoader());
        QQmlComponent viewComp(&qmlEngine, QUrl(QStringLiteral("qrc:/qt/qml/Fyre/Qt/FyreView.qml")));
        QVERIFY2(viewComp.isReady(), qPrintable(viewComp.errorString()));

        std::unique_ptr<QObject> instance(viewComp.createWithInitialProperties({
            {QStringLiteral("engine"), QVariant::fromValue(&engine)},
            {QStringLiteral("session"), QVariant::fromValue(tab)},
            {QStringLiteral("theme"), engine.theme()},
            {QStringLiteral("width"), 980},
            {QStringLiteral("height"), 760},
        }));
        QVERIFY2(instance != nullptr, qPrintable(viewComp.errorString()));
        QCoreApplication::processEvents();

        qInstallMessageHandler(prev);

        QVERIFY2(warnings.isEmpty(),
                 qPrintable(QStringLiteral("Unexpected QML warnings in parity controls:\n") + warnings.join(u'\n')));
    }

    void testAllKeyAlignmentsAndSemanticLightContrast() {
        QVector<Diagnostic> shapeDiags;
        const FyreQtStyle shapeStyle = FyreQtStyleParser::resolveStyleString(
            u"fill('#7aa2f7'); stroke('#bb9af7', lineWidth: 2);", 1, &shapeDiags, ElementModifierCategory::Shape);
        QVERIFY(shapeDiags.isEmpty());
        const QVariantMap shapeMap = shapeStyle.toVariantMap();
        QCOMPARE(shapeMap.value(QStringLiteral("hasFillColor")).toBool(), true);
        QCOMPARE(shapeMap.value(QStringLiteral("fillColor")).toString(), QStringLiteral("#7aa2f7"));

        QVector<Diagnostic> textDiags;
        const FyreQtStyle textStyle = FyreQtStyleParser::resolveStyleString(
            u"underline(true); strikethrough(true); lineLimit(2); color(primary);", 2, &textDiags, ElementModifierCategory::Text);
        QVERIFY(textDiags.isEmpty());
        const QVariantMap textMap = textStyle.toVariantMap();
        QCOMPARE(textMap.value(QStringLiteral("fontUnderline")).toBool(), true);
        QCOMPARE(textMap.value(QStringLiteral("fontStrikethrough")).toBool(), true);
        QCOMPARE(textMap.value(QStringLiteral("hasLineLimit")).toBool(), true);
        QCOMPARE(textMap.value(QStringLiteral("lineLimit")).toInt(), 2);
        QCOMPARE(textMap.value(QStringLiteral("color")).toString(), QStringLiteral("theme:primary"));

        QVector<Diagnostic> presDiags;
        QMap<QString, QString> presAttrs{{QStringLiteral("openSheet"), QStringLiteral("true")}};
        const FyreQtStyle presStyle = FyreQtStyleParser::resolveStyle(
            {QStringLiteral("sheet(isPresented: attr(openSheet), title: 'Settings', dismissEvent: 'dismiss')"),
             QStringLiteral("onTapGesture(count: 2, action: 'dbl')")},
            3, &presDiags, ElementModifierCategory::Generic, &presAttrs);
        QVERIFY(presDiags.isEmpty());
        const QVariantMap presMap = presStyle.toVariantMap();
        const QVariantMap evMap = presMap.value(QStringLiteral("events")).toMap();
        QCOMPARE(evMap.value(QStringLiteral("onTapGestureCount")).toInt(), 2);
        const QVariantMap sheetPres = presMap.value(QStringLiteral("presentations")).toMap().value(QStringLiteral("sheet")).toMap();
        QCOMPARE(sheetPres.value(QStringLiteral("kind")).toString(), QStringLiteral("sheet"));
        QCOMPARE(sheetPres.value(QStringLiteral("presented")).toBool(), true);
        QCOMPARE(sheetPres.value(QStringLiteral("dismissEvent")).toString(), QStringLiteral("dismiss"));
        QCOMPARE(sheetPres.value(QStringLiteral("title")).toString(), QStringLiteral("Settings"));

        // Semantic color(primary) adapts to System Light vs Tokyo Night in a real QQuickWindow
        FyreEngine engine;
        (void)engine.localMockHost()->registerRoute(
            "/contrast",
            "<!doctype qt+vml><vml><body><Text id=\"sem-txt\" style=\"color(primary);\">Contrast</Text></body></vml>",
            true);
        engine.setTheme(QStringLiteral("system-light"));
        FyreTabSession* tab = engine.openTab(QStringLiteral("/contrast"));
        const fyre::qt::FyreNode* txtNode = tab->store().findByElementId(u"sem-txt");
        QVERIFY(txtNode != nullptr);

        QQuickWindow win;
        win.resize(640, 480);
        QQmlEngine qmlEngine;
        FyreEngine::registerQmlImageProvider(&qmlEngine, &engine.imageLoader());
        QQmlComponent viewComp(&qmlEngine, QUrl(QStringLiteral("qrc:/qt/qml/Fyre/Qt/FyreView.qml")));
        QVERIFY2(viewComp.isReady(), qPrintable(viewComp.errorString()));
        std::unique_ptr<QObject> viewObj(viewComp.createWithInitialProperties({
            {QStringLiteral("engine"), QVariant::fromValue(&engine)},
            {QStringLiteral("session"), QVariant::fromValue(tab)},
            {QStringLiteral("theme"), engine.theme()},
            {QStringLiteral("width"), 640},
            {QStringLiteral("height"), 480},
        }));
        auto* viewItem = qobject_cast<QQuickItem*>(viewObj.get());
        QVERIFY(viewItem != nullptr);
        viewItem->setParentItem(win.contentItem());
        win.show();
        QCoreApplication::processEvents();

        QQuickItem* nv = findNodeViewItem(viewItem, txtNode->id);
        QVERIFY(nv != nullptr);
        const QList<QObject*> textItems = findObjectsByInherits(nv, "QQuickText");
        QVERIFY(!textItems.isEmpty());
        QObject* txtItem = textItems.first();
        const QColor lightColor = txtItem->property("color").value<QColor>();
        QVERIFY2(lightColor.isValid() && lightColor.lightnessF() < 0.3,
                 qPrintable(QStringLiteral("Expected dark primary text on System Light, got %1").arg(lightColor.name())));

        engine.setTheme(QStringLiteral("tokyo-night"));
        viewItem->setProperty("theme", engine.theme());
        QCoreApplication::processEvents();
        const QColor darkColor = txtItem->property("color").value<QColor>();
        QVERIFY2(darkColor.isValid() && darkColor.lightnessF() > 0.7,
                 qPrintable(QStringLiteral("Expected light primary text on Tokyo Night, got %1").arg(darkColor.name())));
    }

    void testMountedWindowUnidirectionalPresentationSheetNavSheetAndGoBackStack() {
        FyreEngine engine;
        std::vector<InputEvent> events;
        engine.localMockHost()->setInputHook([&](TabId, const InputEvent& ev) {
            events.push_back(ev);
        });

        (void)engine.localMockHost()->registerRoute(
            "/page1",
            "<!doctype qt+vml><vml><body>"
            "<ColumnLayout>"
            "  <Card id=\"host-card\" openSheet=\"false\" style=\"sheet(isPresented: attr(openSheet), title: 'Live Sheet', dismissEvent: 'dismiss');\">"
            "    <Text>Main View</Text>"
            "    <Text template=\"content\">Sheet Body</Text>"
            "  </Card>"
            "</ColumnLayout>"
            "</body></vml>",
            true);
        (void)engine.localMockHost()->registerRoute(
            "/page2",
            "<!doctype qt+vml><vml><body><Text>Page Two</Text></body></vml>",
            true);

        FyreTabSession* tab = engine.openTab(QStringLiteral("/page1"));
        const fyre::qt::FyreNode* card = tab->store().findByElementId(u"host-card");
        QVERIFY(card != nullptr);

        QQuickWindow win;
        win.resize(800, 600);
        QQmlEngine qmlEngine;
        FyreEngine::registerQmlImageProvider(&qmlEngine, &engine.imageLoader());
        QQmlComponent viewComp(&qmlEngine, QUrl(QStringLiteral("qrc:/qt/qml/Fyre/Qt/FyreView.qml")));
        QVERIFY2(viewComp.isReady(), qPrintable(viewComp.errorString()));
        std::unique_ptr<QObject> viewObj(viewComp.createWithInitialProperties({
            {QStringLiteral("engine"), QVariant::fromValue(&engine)},
            {QStringLiteral("session"), QVariant::fromValue(tab)},
            {QStringLiteral("theme"), engine.theme()},
            {QStringLiteral("width"), 800},
            {QStringLiteral("height"), 600},
        }));
        auto* viewItem = qobject_cast<QQuickItem*>(viewObj.get());
        QVERIFY(viewItem != nullptr);
        viewItem->setParentItem(win.contentItem());
        win.show();
        QCoreApplication::processEvents();

        // 1. Server sets openSheet="true" -> sheet opens; user closes -> dispatches CustomEvent("dismiss"), NEVER mutates openSheet locally!
        (void)engine.localMockHost()->emitOps(tab->rawTabId(), {RenderOp::setAttribute(card->id, "openSheet", "true")});
        QCoreApplication::processEvents();

        QQuickItem* nv = findNodeViewItem(viewItem, card->id);
        QVERIFY(nv != nullptr);
        const QList<QObject*> popups = findObjectsByInherits(nv, "QQuickPopup");
        QVERIFY(!popups.isEmpty());
        QObject* sheetPopup = popups.first();
        QTRY_VERIFY(sheetPopup->property("opened").toBool());

        QVERIFY(QMetaObject::invokeMethod(sheetPopup, "close"));
        QCoreApplication::processEvents();
        QTRY_VERIFY(!sheetPopup->property("opened").toBool());

        bool sawDismissCustomEvent = false;
        for (const auto& ev : events) {
            if (ev.tag == InputEventTag::CustomEvent && ev.nodeId == card->id && ev.name == "dismiss") {
                sawDismissCustomEvent = true;
            }
        }
        QVERIFY(sawDismissCustomEvent);
        // DOM attribute MUST remain "true" until server sends SetAttribute("openSheet", "false")!
        QCOMPARE(tab->store().node(card->id)->attributes.value(QStringLiteral("openSheet")), QStringLiteral("true"));

        // Server acknowledges close then re-opens cleanly
        (void)engine.localMockHost()->emitOps(tab->rawTabId(), {RenderOp::setAttribute(card->id, "openSheet", "false")});
        QCoreApplication::processEvents();
        (void)engine.localMockHost()->emitOps(tab->rawTabId(), {RenderOp::setAttribute(card->id, "openSheet", "true")});
        QCoreApplication::processEvents();
        QTRY_VERIFY(sheetPopup->property("opened").toBool());

        (void)engine.localMockHost()->emitOps(tab->rawTabId(), {RenderOp::setAttribute(card->id, "openSheet", "false")});
        QCoreApplication::processEvents();

        // 2. NavigationCoordinator Sheet renders snapshot
        NavigationEvent sheetEv;
        sheetEv.tabId = tab->rawTabId();
        sheetEv.kind = NavigationKind::Committed;
        sheetEv.url = "/sheet-detail";
        sheetEv.title = "Nav Sheet";
        sheetEv.presentationHint = PresentationHint::Sheet;
        tab->navigation()->applyNavigationEvent(sheetEv, {}, tab->store().createFrozenSnapshot());
        QVERIFY(tab->navigation()->activeSheet().contains(QStringLiteral("snapshot")));
        QVERIFY(!tab->navigation()->activeSheet().value(QStringLiteral("snapshot")).toMap().isEmpty());
        QCoreApplication::processEvents();

        tab->navigation()->dismissSheet();
        QCoreApplication::processEvents();

        // 3. goBack() decrements NavigationCoordinator stackDepth cleanly
        const int depth1 = tab->navigation()->stackDepth();
        tab->navigate(QStringLiteral("/page2"));
        QCOMPARE(tab->navigation()->stackDepth(), depth1 + 1);
        tab->goBack();
        QCOMPARE(tab->navigation()->stackDepth(), depth1);
    }

    void testIncrementalChildModelPreservesSiblingDelegates() {
        FyreEngine engine;
        (void)engine.localMockHost()->registerRoute(
            "/inc",
            "<!doctype qt+vml><vml><body>"
            "<ColumnLayout id=\"box\">"
            "  <Text id=\"t1\">First</Text>"
            "  <Text id=\"t2\">Second</Text>"
            "</ColumnLayout>"
            "</body></vml>",
            true);

        FyreTabSession* tab = engine.openTab(QStringLiteral("/inc"));
        const fyre::qt::FyreNode* box = tab->store().findByElementId(u"box");
        const fyre::qt::FyreNode* t1 = tab->store().findByElementId(u"t1");
        const fyre::qt::FyreNode* t2 = tab->store().findByElementId(u"t2");
        QVERIFY(box != nullptr && t1 != nullptr && t2 != nullptr);

        QQuickWindow win;
        win.resize(640, 480);
        QQmlEngine qmlEngine;
        FyreEngine::registerQmlImageProvider(&qmlEngine, &engine.imageLoader());
        QQmlComponent viewComp(&qmlEngine, QUrl(QStringLiteral("qrc:/qt/qml/Fyre/Qt/FyreView.qml")));
        QVERIFY2(viewComp.isReady(), qPrintable(viewComp.errorString()));
        std::unique_ptr<QObject> viewObj(viewComp.createWithInitialProperties({
            {QStringLiteral("engine"), QVariant::fromValue(&engine)},
            {QStringLiteral("session"), QVariant::fromValue(tab)},
            {QStringLiteral("theme"), engine.theme()},
            {QStringLiteral("width"), 640},
            {QStringLiteral("height"), 480},
        }));
        auto* viewItem = qobject_cast<QQuickItem*>(viewObj.get());
        QVERIFY(viewItem != nullptr);
        viewItem->setParentItem(win.contentItem());
        win.show();
        QCoreApplication::processEvents();

        QQuickItem* t1Before = findNodeViewItem(viewItem, t1->id);
        QVERIFY(t1Before != nullptr);

        SubtreeNode t3;
        t3.id = 9001;
        t3.kind = NodeKind::Element;
        t3.tagName = "Text";
        t3.setAttribute("id", "t3");
        t3.setAttribute("text", "Third");

        (void)engine.localMockHost()->emitOps(
            tab->rawTabId(),
            {RenderOp::insertSubtree(box->id, std::nullopt, std::move(t3))});
        QCoreApplication::processEvents();

        QQuickItem* t1AfterInsert = findNodeViewItem(viewItem, t1->id);
        QCOMPARE(t1AfterInsert, t1Before);
        QVERIFY(findNodeViewItem(viewItem, 9001ULL) != nullptr);

        (void)engine.localMockHost()->emitOps(
            tab->rawTabId(),
            {RenderOp::removeNode(t2->id)});
        QCoreApplication::processEvents();

        QQuickItem* t1AfterRemove = findNodeViewItem(viewItem, t1->id);
        QCOMPARE(t1AfterRemove, t1Before);
    }

    void testWindowResizePreservesThemeGeometryResetAndSecurityGuards() {
        FyreEngine engine;
        (void)engine.localMockHost()->registerRoute(
            "/geo-a",
            "<!doctype qt+vml><vml><body><ColumnLayout id=\"gbox\"><Text id=\"g1\">A</Text><Text id=\"g2\">B</Text></ColumnLayout></body></vml>",
            true);
        (void)engine.localMockHost()->registerRoute(
            "/geo-b",
            "<!doctype qt+vml><vml><body><Text id=\"g3\">C</Text></body></vml>",
            true);

        engine.setTheme(QStringLiteral("system-light"));
        QCOMPARE(engine.themeId(), QStringLiteral("system-light"));
        QQuickWindow win;
        win.resize(1000, 700);
        engine.environmentMonitor()->attachWindow(&win);
        win.show();
        QCoreApplication::processEvents();

        QSignalSpy themeSpy(&engine, &FyreEngine::themeChanged);
        win.resize(1280, 820);
        QCoreApplication::processEvents();
        win.resize(960, 640);
        QCoreApplication::processEvents();
        QCOMPARE(engine.themeId(), QStringLiteral("system-light"));
        QCOMPARE(themeSpy.count(), 0);

        FyreTabSession* tab = engine.openTab(QStringLiteral("/geo-a"));
        const fyre::qt::FyreNode* g1 = tab->store().findByElementId(u"g1");
        const fyre::qt::FyreNode* g2 = tab->store().findByElementId(u"g2");
        QVERIFY(g1 != nullptr && g2 != nullptr);
        tab->reportNodeGeometry(g1->id, 10, 20, 100, 30, true, 1.0, QStringLiteral("A"));
        tab->reportNodeGeometry(g2->id, 10, 60, 100, 30, true, 1.0, QStringLiteral("B"));
        QVERIFY(tab->nodeGeometry(g1->id).value(QStringLiteral("found")).toBool());

        (void)engine.localMockHost()->emitOps(tab->rawTabId(), {RenderOp::removeNode(g2->id)});
        QVERIFY(!tab->nodeGeometry(g2->id).value(QStringLiteral("found")).toBool());
        QVERIFY(tab->nodeGeometry(g1->id).value(QStringLiteral("found")).toBool());

        tab->navigate(QStringLiteral("/geo-b"));
        QVERIFY(!tab->nodeGeometry(g1->id).value(QStringLiteral("found")).toBool());

        // file:// security parity on ImageLoader & FontRegistry + dangling-free FyreAsyncImageProvider
        std::unique_ptr<FyreAsyncImageProvider> provider;
        {
            FyreImageLoader loader(4, 1024 * 1024);
            loader.requestLoad(QStringLiteral("file:///etc/passwd"));
            QCOMPARE(loader.phaseForUrl(QStringLiteral("file:///etc/passwd")), QStringLiteral("failure"));
            provider = std::make_unique<FyreAsyncImageProvider>(&loader);
        }
        QSize sz;
        const QImage afterDestroy = provider->requestImage(QStringLiteral("https%3A%2F%2Fexample.com%2Fa.png"), &sz, QSize());
        QVERIFY(afterDestroy.isNull());

        FyreFontRegistry fontReg;
        QVERIFY(!fontReg.registerFromAttributes(
            QStringLiteral("BlockedFont"), QStringLiteral("file:///System/Library/Fonts/Supplemental/Arial.ttf")));
        QVERIFY(!fontReg.registerFromAttributes(
            QStringLiteral("BlockedRelFont"), QStringLiteral("/System/Library/Fonts/Supplemental/Arial.ttf")));
    }

    // =========================================================================
    // CATEGORY 11 / ADVERSARIAL HARDENING REGRESSION TESTS
    // =========================================================================

    void testQmlLosslessUint64MaxNodeIdRoundTrip() {
        constexpr NodeId kMaxId = std::numeric_limits<uint64_t>::max(); // 18446744073709551615
        constexpr NodeId kNearMaxId = kMaxId - 1ULL;                    // 18446744073709551614

        ProgrammaticMockHost host("qt");
        FyreEngine engine(&host);
        std::vector<InputEvent> captured;
        host.setInputHook([&](TabId, const InputEvent& ev) { captured.push_back(ev); });

        FyreTabSession* tab = engine.openTab(QStringLiteral("/u64max"));

        SubtreeNode root;
        root.id = kNearMaxId;
        root.kind = NodeKind::Element;
        root.tagName = "ColumnLayout";

        SubtreeNode btn;
        btn.id = kMaxId;
        btn.kind = NodeKind::Element;
        btn.tagName = "Button";
        btn.setAttribute("id", "max-btn");
        btn.setAttribute("text", "Max 64-bit Node");
        root.children.push_back(std::move(btn));

        QCOMPARE(host.emitOps(tab->rawTabId(), {RenderOp::resetDocument(std::move(root))}, 1), Status::Ok);
        QCOMPARE(tab->rootNodeId(), QStringLiteral("18446744073709551614"));

        QQuickWindow win;
        win.resize(640, 480);
        QQmlEngine qmlEngine;
        FyreEngine::registerQmlImageProvider(&qmlEngine, &engine.imageLoader());
        QQmlComponent viewComp(&qmlEngine, QUrl(QStringLiteral("qrc:/qt/qml/Fyre/Qt/FyreView.qml")));
        QVERIFY2(viewComp.isReady(), qPrintable(viewComp.errorString()));
        std::unique_ptr<QObject> viewObj(viewComp.createWithInitialProperties({
            {QStringLiteral("engine"), QVariant::fromValue(&engine)},
            {QStringLiteral("session"), QVariant::fromValue(tab)},
            {QStringLiteral("theme"), engine.theme()},
            {QStringLiteral("width"), 640},
            {QStringLiteral("height"), 480},
        }));
        auto* viewItem = qobject_cast<QQuickItem*>(viewObj.get());
        QVERIFY(viewItem != nullptr);
        viewItem->setParentItem(win.contentItem());
        win.show();
        QCoreApplication::processEvents();

        // QML FyreNodeView MUST hold the lossless decimal string "18446744073709551615"!
        QQuickItem* maxNv = findNodeViewItem(viewItem, kMaxId);
        QVERIFY(maxNv != nullptr);
        QCOMPARE(maxNv->property("nodeId").toString(), QStringLiteral("18446744073709551615"));

        // Trigger QML string-encoded slot directly as QML JS does
        tab->activate(maxNv->property("nodeId").toString());
        tab->editControl(maxNv->property("nodeId").toString(), QStringLiteral("text"), QStringLiteral("exact"));
        tab->dispatchCustomEvent(maxNv->property("nodeId").toString(), QStringLiteral("ping"), {});

        QCOMPARE(captured.size(), static_cast<size_t>(3));
        QCOMPARE(captured[0].tag, InputEventTag::Activate);
        QCOMPARE(captured[0].nodeId, kMaxId);
        QCOMPARE(captured[1].tag, InputEventTag::EditControl);
        QCOMPARE(captured[1].nodeId, kMaxId);
        QCOMPARE(captured[2].tag, InputEventTag::CustomEvent);
        QCOMPARE(captured[2].nodeId, kMaxId);
    }

    void testVirtualizedListLazyVStackTable10000Rows() {
        ProgrammaticMockHost host("qt");
        FyreEngine engine(&host);
        FyreTabSession* tab = engine.openTab(QStringLiteral("/virt"));

        auto verifyVirtualizedTag = [&](const std::string& tagName, uint64_t seq) {
            SubtreeNode root;
            root.id = 1;
            root.kind = NodeKind::Element;
            root.tagName = tagName;
            if (tagName == "Table") {
                root.setAttribute("headers", "Row");
            }
            root.setAttribute("height", "320");

            root.children.reserve(10000);
            for (int i = 0; i < 10000; ++i) {
                SubtreeNode row;
                row.id = static_cast<NodeId>(i + 2);
                row.kind = NodeKind::Element;
                row.tagName = "Text";
                row.setAttribute("text", "Row #" + std::to_string(i));
                root.children.push_back(std::move(row));
            }

            QCOMPARE(host.emitOps(tab->rawTabId(), {RenderOp::resetDocument(std::move(root))}, seq), Status::Ok);
            QCOMPARE(tab->nodeCount(), 10001);

            QQuickWindow win;
            win.resize(640, 480);
            QQmlEngine qmlEngine;
            FyreEngine::registerQmlImageProvider(&qmlEngine, &engine.imageLoader());
            QQmlComponent viewComp(&qmlEngine, QUrl(QStringLiteral("qrc:/qt/qml/Fyre/Qt/FyreView.qml")));
            QVERIFY2(viewComp.isReady(), qPrintable(viewComp.errorString()));
            std::unique_ptr<QObject> viewObj(viewComp.createWithInitialProperties({
                {QStringLiteral("engine"), QVariant::fromValue(&engine)},
                {QStringLiteral("session"), QVariant::fromValue(tab)},
                {QStringLiteral("theme"), engine.theme()},
                {QStringLiteral("width"), 640},
                {QStringLiteral("height"), 480},
            }));
            auto* viewItem = qobject_cast<QQuickItem*>(viewObj.get());
            QVERIFY(viewItem != nullptr);
            viewItem->setParentItem(win.contentItem());
            win.show();
            QCoreApplication::processEvents();

            QList<QObject*> all;
            collectObjectsRecursive(viewItem, all);

            QObject* listView = nullptr;
            int nodeViewCount = 0;
            for (QObject* obj : all) {
                if (obj->objectName() == QLatin1StringView("fyreVirtualizedListView")) {
                    listView = obj;
                }
                if (QString::fromLatin1(obj->metaObject()->className()).contains(QLatin1StringView("FyreNodeView"))) {
                    ++nodeViewCount;
                }
            }
            QVERIFY2(listView != nullptr, tagName.c_str());
            QCOMPARE(listView->property("count").toInt(), 10000);
            QVERIFY2(nodeViewCount > 1 && nodeViewCount < 100,
                     qPrintable(QStringLiteral("Tag %1 instantiated %2 delegates for 10,000 rows (expected < 100)")
                                    .arg(QString::fromStdString(tagName))
                                    .arg(nodeViewCount)));
        };

        verifyVirtualizedTag("List", 1);
        verifyVirtualizedTag("LazyVStack", 2);
        verifyVirtualizedTag("Table", 3);
    }

    void testScopedProxyO1ReactivityNoWholeTreeStorm() {
        ProgrammaticMockHost host("qt");
        FyreEngine engine(&host);
        FyreTabSession* tab = engine.openTab(QStringLiteral("/scoped"));

        SubtreeNode root;
        root.id = 1;
        root.kind = NodeKind::Element;
        root.tagName = "ColumnLayout";
        for (int i = 0; i < 500; ++i) {
            SubtreeNode t;
            t.id = static_cast<NodeId>(i + 2);
            t.kind = NodeKind::Element;
            t.tagName = "Text";
            t.setAttribute("text", "Item " + std::to_string(i));
            root.children.push_back(std::move(t));
        }

        QCOMPARE(host.emitOps(tab->rawTabId(), {RenderOp::resetDocument(std::move(root))}, 1), Status::Ok);

        FyreNodeProxy* proxyA = tab->nodeProxy(static_cast<NodeId>(2));
        FyreNodeProxy* proxyB = tab->nodeProxy(static_cast<NodeId>(3));
        FyreNodeProxy* proxyLast = tab->nodeProxy(static_cast<NodeId>(501));
        QVERIFY(proxyA != nullptr && proxyB != nullptr && proxyLast != nullptr);

        QSignalSpy spyA(proxyA, &FyreNodeProxy::dataChanged);
        QSignalSpy spyB(proxyB, &FyreNodeProxy::dataChanged);
        QSignalSpy spyLast(proxyLast, &FyreNodeProxy::dataChanged);

        // Mutate ONLY node #2 -> ONLY proxyA emits dataChanged(); sibling proxies stay silent (O(changed_nodes))!
        QCOMPARE(host.emitOps(tab->rawTabId(), {RenderOp::setAttribute(2, "text", "Changed A")}, 2), Status::Ok);
        QCOMPARE(spyA.count(), 1);
        QCOMPARE(spyB.count(), 0);
        QCOMPARE(spyLast.count(), 0);
        QCOMPARE(proxyA->data().value(QStringLiteral("displayText")).toString(), QStringLiteral("Changed A"));
    }

    void testImageBombPreDecodeGuardWoff2FontRejectionAndBinaryFontEvent() {
        // 1. Pre-decode image bomb guard: 5000x5000 BMP rejected BEFORE allocating pixel buffer!
        const QByteArray bombImgBytes = makeMinimalBmpHeader(5000, 5000);
        QString err;
        const QImage bombImg = FyreImageLoader::decodeImageSafely(bombImgBytes, &err);
        QVERIFY(bombImg.isNull());
        QVERIFY2(err.contains(QStringLiteral("4096")), qPrintable(err));

        // 2. WOFF / WOFF2 magic detection -> FYRE-FONT-002!
        FyreFontRegistry reg;
        FyreDiagnostics::shared().clear();
        QVERIFY(!reg.registerFontBytes(QStringLiteral("WoffTest"), QByteArray("wOFF\x00\x01\x00\x00dummy", 13)));
        QVERIFY(!reg.registerFontBytes(QStringLiteral("Woff2Test"), QByteArray("wOF2\x00\x01\x00\x00dummy", 13)));
        bool sawFont002 = false;
        for (const auto& d : FyreDiagnostics::shared().recentDiagnostics()) {
            if (d.code == QLatin1StringView("FYRE-FONT-002")) sawFont002 = true;
        }
        QVERIFY(sawFont002);

        // 3. Binary CRANE_EVENT_FONT_FACE with nodeId dispatches "load"/"error" CustomEvent!
        ProgrammaticMockHost host("qt");
        FyreEngine engine(&host);
        std::vector<InputEvent> fontEvs;
        host.setInputHook([&](TabId, const InputEvent& ev) {
            if (ev.tag == InputEventTag::CustomEvent) fontEvs.push_back(ev);
        });
        (void)engine.openTab(QStringLiteral("/bin-font"));

        // Invalid binary font payload on nodeId=42 dispatches "error"
        FontFacePayload badPayload;
        badPayload.nodeId = 42;
        badPayload.family = "BadBinaryFont";
        badPayload.fontBytes = std::vector<uint8_t>{'w', 'O', 'F', '2', 0x00, 0x01, 0x02, 0x03};
        host.emitFontFace(badPayload);
        bool sawErrOn42 = false;
        for (const auto& ev : fontEvs) {
            if (ev.nodeId == 42 && ev.name == "error") sawErrOn42 = true;
        }
        QVERIFY(sawErrOn42);

        // Valid real TTF bytes on nodeId=77 dispatches "load"
        QByteArray realFontBytes;
        for (const QString& path : {
                 QStringLiteral("/System/Library/Fonts/Supplemental/Courier New.ttf"),
                 QStringLiteral("/System/Library/Fonts/Supplemental/Arial.ttf"),
                 QStringLiteral("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"),
             }) {
            QFile f(path);
            if (f.exists() && f.open(QIODevice::ReadOnly)) {
                realFontBytes = f.readAll();
                if (!realFontBytes.isEmpty()) break;
            }
        }
        if (!realFontBytes.isEmpty()) {
            FontFacePayload goodPayload;
            goodPayload.nodeId = 77;
            goodPayload.family = "GoodBinaryFont";
            goodPayload.weight = 600;
            goodPayload.fontBytes = std::vector<uint8_t>(
                reinterpret_cast<const uint8_t*>(realFontBytes.constData()),
                reinterpret_cast<const uint8_t*>(realFontBytes.constData()) + realFontBytes.size());
            host.emitFontFace(goodPayload);
            QVERIFY(engine.fontRegistry().isLoaded(QStringLiteral("GoodBinaryFont")));
            bool sawLoadOn77 = false;
            for (const auto& ev : fontEvs) {
                if (ev.nodeId == 77 && ev.name == "load") sawLoadOn77 = true;
            }
            QVERIFY(sawLoadOn77);
        }
    }

    void testUnidirectionalControlReconciliationAndNoLocalAttrWriteback() {
        ProgrammaticMockHost host("qt");
        FyreEngine engine(&host);
        std::vector<InputEvent> emitted;
        host.setInputHook([&](TabId, const InputEvent& ev) { emitted.push_back(ev); });

        FyreTabSession* tab = engine.openTab(QStringLiteral("/unidir"));
        SubtreeNode root;
        root.id = 4;
        root.kind = NodeKind::Element;
        root.tagName = "TextField";
        root.setAttribute("value", "initial");
        root.setAttribute("data-open", "false");
        QCOMPARE(host.emitOps(tab->rawTabId(), {RenderOp::resetDocument(std::move(root))}, 1), Status::Ok);

        // Local edits increment editRevision and emit InputEvent::EditControl WITHOUT mutating DOM attributes!
        tab->editControl(static_cast<NodeId>(4), QStringLiteral("text"), QStringLiteral("H"));
        tab->editControl(static_cast<NodeId>(4), QStringLiteral("text"), QStringLiteral("Hi"));

        QCOMPARE(emitted.size(), static_cast<size_t>(2));
        QCOMPARE(emitted[0].tag, InputEventTag::EditControl);
        QCOMPARE(emitted[0].editRevision, 1ULL);
        QCOMPARE(emitted[1].tag, InputEventTag::EditControl);
        QCOMPARE(emitted[1].editRevision, 2ULL);
        QCOMPARE(tab->store().node(4)->attributes.value(QStringLiteral("value")), QStringLiteral("initial"));
        QCOMPARE(tab->store().node(4)->attributes.value(QStringLiteral("data-open")), QStringLiteral("false"));

        // Stale echo (ack = 1 < 2) MUST be ignored (effective text stays "Hi")
        QCOMPARE(host.emitOps(tab->rawTabId(), {RenderOp::setControlState(4, ControlState::text("H"), 1)}, 2), Status::Ok);
        QCOMPARE(tab->store().node(4)->controlState.textValue, std::string("Hi"));

        // Matching ack (ack = 2) reconciles cleanly
        QCOMPARE(host.emitOps(tab->rawTabId(), {RenderOp::setControlState(4, ControlState::text("Hi"), 2)}, 3), Status::Ok);
        QCOMPARE(tab->store().node(4)->controlState.textValue, std::string("Hi"));

        // Authoritative server override (ack = 0) wins unconditionally
        QCOMPARE(host.emitOps(tab->rawTabId(), {RenderOp::setControlState(4, ControlState::text("SERVER_RESET"), 0)}, 4), Status::Ok);
        QCOMPARE(tab->store().node(4)->controlState.textValue, std::string("SERVER_RESET"));
    }

    void testZeroStyleKeyDriftBetweenCppAndQml() {
        QFile nodeViewFile(QStringLiteral(":/qt/qml/Fyre/Qt/FyreNodeView.qml"));
        QFile templatesFile(QStringLiteral(":/qt/qml/Fyre/Qt/FyreNodeTemplates.qml"));
        QVERIFY(nodeViewFile.open(QIODevice::ReadOnly));
        QVERIFY(templatesFile.open(QIODevice::ReadOnly));
        const QString combinedQml = QString::fromUtf8(nodeViewFile.readAll())
            + QStringLiteral("\n")
            + QString::fromUtf8(templatesFile.readAll());

        const QVariantMap sampleStyle = FyreQtStyle{}.toVariantMap();
        QVERIFY(sampleStyle.size() >= 70);
        for (auto it = sampleStyle.constBegin(); it != sampleStyle.constEnd(); ++it) {
            QVERIFY2(combinedQml.contains(it.key()),
                     qPrintable(QStringLiteral("C++ FyreQtStyle key '%1' is unused in QML!").arg(it.key())));
        }
    }
};

QTEST_MAIN(FyreQtTests)
#include "fyre_qt_tests.moc"
