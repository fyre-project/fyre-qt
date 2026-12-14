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

QQuickItem* findNodeViewItem(QObject* root, qulonglong targetNodeId) {
    QList<QObject*> all;
    collectObjectsRecursive(root, all);
    for (QObject* obj : all) {
        auto* item = qobject_cast<QQuickItem*>(obj);
        if (item == nullptr) {
            continue;
        }
        const QVariant v = item->property("nodeId");
        if (v.isValid() && v.toULongLong() == targetNodeId
            && item->property("isFrozenSnapshot").isValid()) {
            return item;
        }
    }
    return nullptr;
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
            // Pre-warm QOffscreenIntegration's one-time font alias table before strict QML warning capture.
            QtMessageHandler prev = qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString&) {});
            (void)QFontMetricsF(QFontDatabase::systemFont(QFontDatabase::FixedFont)).height();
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

    void testStyleParserMalformedAndUnknownDiagnostics() {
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
        // Valid modifier after broken ones still applies!
        QCOMPARE(style.fontSize, 16.0);
    }

    void testStoreApplyAllRenderOps() {
        FyreStore store;

        SubtreeNode root;
        root.id = 1;
        root.kind = NodeKind::Element;
        root.tag = QStringLiteral("ColumnLayout");

        SubtreeNode txt;
        txt.id = 2;
        txt.kind = NodeKind::Element;
        txt.tag = QStringLiteral("Text");
        txt.attributes.insert(QStringLiteral("id"), QStringLiteral("greeting"));
        txt.attributes.insert(QStringLiteral("text"), QStringLiteral("Initial"));
        root.children.append(txt);

        RenderCommit c1;
        c1.revision = 1;
        c1.title = QStringLiteral("Store Test");
        c1.styleTable = {QStringLiteral("color(\"#7aa2f7\")"), QStringLiteral("fontSize(20)")};
        c1.ops.append(RenderOp::replaceRoot(root));
        c1.ops.append(RenderOp::setInternedStyles(2, {0, 1}));

        QVERIFY(store.applyCommit(c1));
        QCOMPARE(store.nodeCount(), 2);
        QCOMPARE(store.revision(), 1ULL);
        QVERIFY(store.diagnostics().isEmpty());
        QCOMPARE(store.node(2)->resolvedStyle.color, QStringLiteral("#7aa2f7"));
        QCOMPARE(store.node(2)->resolvedStyle.fontSize, 20.0);

        // CreateNode + InsertChild + SetAttribute + SetText + ClearStyles
        SubtreeNode badge;
        badge.id = 3;
        badge.kind = NodeKind::Element;
        badge.tag = QStringLiteral("Badge");
        SubtreeNode badgeText;
        badgeText.id = 4;
        badgeText.kind = NodeKind::Text;
        badgeText.text = QStringLiteral("LIVE");
        badge.children.append(badgeText);

        RenderCommit c2;
        c2.revision = 2;
        c2.ops.append(RenderOp::createNode(badge));
        c2.ops.append(RenderOp::insertChild(1, 3, -1));
        c2.ops.append(RenderOp::setAttribute(2, QStringLiteral("text"), QStringLiteral("Updated")));
        c2.ops.append(RenderOp::setText(4, QStringLiteral("ATOMIC")));
        c2.ops.append(RenderOp::clearStyles(2));

        QVERIFY(store.applyCommit(c2));
        QCOMPARE(store.nodeCount(), 4);
        QCOMPARE(store.node(1)->children.size(), 2);
        QCOMPARE(store.node(2)->attributes.value(QStringLiteral("text")), QStringLiteral("Updated"));
        QCOMPARE(store.node(4)->text, QStringLiteral("ATOMIC"));
        QVERIFY(store.node(2)->resolvedStyle.color.isEmpty());

        const QVariantMap badgeVar = store.serializeNode(3);
        QCOMPARE(badgeVar.value(QStringLiteral("displayText")).toString(), QStringLiteral("ATOMIC"));

        // RemoveAttribute + RemoveNode
        RenderCommit c3;
        c3.revision = 3;
        c3.ops.append(RenderOp::removeAttribute(2, QStringLiteral("text")));
        c3.ops.append(RenderOp::removeNode(3));

        QVERIFY(store.applyCommit(c3));
        QCOMPARE(store.nodeCount(), 2);
        QVERIFY(store.node(3) == nullptr);
        QVERIFY(store.node(4) == nullptr);
        QVERIFY(!store.node(2)->attributes.contains(QStringLiteral("text")));
    }

    void testStoreTagValidationAndFormatting() {
        const QString vml = QStringLiteral(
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
            "</body></vml>");

        const VmlParseResult parsed = VmlParser::parse(vml);
        QVERIFY(parsed.ok);

        FyreStore store;
        RenderCommit commit;
        commit.revision = 1;
        commit.ops.append(RenderOp::replaceRoot(parsed.document->root));
        store.applyCommit(commit);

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

        // Try loading a real local TTF if present on macOS/Linux, plus test descriptor + alias + clear.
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

        // Invalid bytes must fail cleanly without crashing.
        QVERIFY(!registry.registerFontBytes(QStringLiteral("BrokenFont"), QByteArray("not-a-ttf")));
        QVERIFY(!registry.isLoaded(QStringLiteral("BrokenFont")));

        FontFaceDescriptor desc;
        desc.family = QStringLiteral("FyreDisplayMono");
        desc.src = QStringLiteral("system://Menlo");
        QVERIFY(registry.registerFromDescriptor(desc));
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
        engine.localMockHost()->registerStylesheet(
            QStringLiteral("/styles/test.vss"),
            QStringLiteral("text/qt+vss"),
            QStringLiteral(
                ".accent-box { background(\"#7aa2f7\"); }\n"
                "@media (theme: catppuccin) { .accent-box { background(\"#cba6f7\"); } }\n"
                "@media (color-scheme: light) { .accent-box { background(\"#3b6cf5\"); } }\n"));

        engine.localMockHost()->registerStaticRoute(
            QStringLiteral("/theme-test"),
            QStringLiteral(
                "<!doctype qt+vml>"
                "<vml>"
                "<head><link rel=\"stylesheet\" type=\"text/qt+vss\" href=\"/styles/test.vss\"/></head>"
                "<body><ColumnLayout><Card id=\"box\" class=\"accent-box\"><Text>Themed</Text></Card></ColumnLayout></body>"
                "</vml>"));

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
            QtMessageHandler warmPrev = qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString&) {});
            (void)QFontMetricsF(QFontDatabase::systemFont(QFontDatabase::FixedFont)).height();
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
        engine.localMockHost()->registerStaticRoute(
            QStringLiteral("/qml-smoke"),
            QStringLiteral(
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
                "</body></vml>"));

        FyreTabSession* session = engine.createSession(QStringLiteral("/qml-smoke"));
        QVERIFY(session != nullptr);
        QCOMPARE(session->diagnosticCount(), 0);

        QQmlEngine qmlEngine;
        FyreEngine::registerQmlImageProvider(&qmlEngine);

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
        QQuickItem* firstLoader = nullptr;
        for (QQuickItem* it : viewItem->findChildren<QQuickItem*>()) {
            if (QString::fromLatin1(it->metaObject()->className()).contains(QLatin1StringView("FyreNodeView"))
                && it->property("nodeId").toULongLong() == session->rootNodeId()) {
                firstLoader = it;
                break;
            }
        }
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

        // Fill > 1024 unique diagnostics to verify ring cap and oldest eviction
        for (int i = 0; i < 1050; ++i) {
            QVERIFY(FyreDiagnostics::shared().emitDiagnostic(
                DiagnosticSeverity::Info, DiagnosticCodes::kAttributeSanitized,
                QStringLiteral("unique-diag-%1").arg(i)));
        }
        QCOMPARE(FyreDiagnostics::shared().dedupeRingSize(), FyreDiagnostics::kDedupeRingCapacity);
        // Original entry was evicted and can now be emitted again
        QVERIFY(FyreDiagnostics::shared().emitDiagnostic(
            DiagnosticSeverity::Warning, DiagnosticCodes::kUnknownTag, QStringLiteral("dup-msg"), 1));
        FyreDiagnostics::shared().clear();
    }

    void testDynamicElementRegistryCustomViewFaultIsolationAndNativeFunctions() {
        FyreElementRegistry registry;
        QVERIFY(registry.isKnownTag(u"Button"));
        QVERIFY(registry.isKnownTag(u"NavigationSplitView"));
        QVERIFY(registry.isKnownTag(u"Dialog"));
        QVERIFY(registry.isKnownTag(u"RoundedRectangle"));

        // Invalid tag name emits FYRE-TAG-003
        FyreDiagnostics::shared().clear();
        QVERIFY(!registry.registerView(QStringLiteral("123BadTag"), QUrl(QStringLiteral("qrc:/fake.qml"))));
        QVERIFY(FyreDiagnostics::shared().totalEmittedCount() >= 1);

        // Register valid custom QML view & broken QML view
        QTemporaryDir tmpDir;
        QVERIFY(tmpDir.isValid());
        const QString goodPath = tmpDir.filePath(QStringLiteral("CustomBadgeView.qml"));
        {
            QFile f(goodPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("import QtQuick\nRectangle { implicitWidth: 90; implicitHeight: 32; color: '#7aa2f7' }\n");
        }
        QVERIFY(registry.registerView(QStringLiteral("CustomSparkBadge"), QUrl::fromLocalFile(goodPath)));
        QVERIFY(registry.registerView(
            QStringLiteral("BrokenCustomWidget"),
            QUrl::fromLocalFile(tmpDir.filePath(QStringLiteral("DoesNotExist.qml")))));

        // Register native function
        QVERIFY(registry.registerFunction(QStringLiteral("qt.doubleVal"), [](TabId, NodeId, const QString& argJson) {
            const QJsonDocument d = QJsonDocument::fromJson(argJson.toUtf8());
            const int v = d.object().value(QStringLiteral("n")).toInt(0);
            return QStringLiteral("{\"result\":%1}").arg(v * 2);
        }));

        FyreEngine engine(nullptr, &registry);
        const auto manifest = engine.host()->queryDialectManifest();
        QVERIFY(manifest.has_value());
        QVERIFY(manifest->nativeFunctions.contains(QStringLiteral("qt.doubleVal")));

        const auto tab = engine.openTab();
        const auto fnOut = engine.host()->invokeNativeFunction(
            static_cast<TabId>(tab->tabId()), 1, QStringLiteral("qt.doubleVal"), QStringLiteral("{\"n\":21}"));
        QVERIFY(fnOut.has_value());
        QCOMPARE(*fnOut, QStringLiteral("{\"result\":42}"));

        // Render both custom view and broken custom view -> broken view emits FYRE-VIEW-001 without crashing!
        engine.localMockHost()->registerStaticRoute(
            QStringLiteral("/custom-views"),
            QStringLiteral(
                "<!doctype qt+vml><vml><body><ColumnLayout>"
                "<CustomSparkBadge id=\"good\"/>"
                "<BrokenCustomWidget id=\"bad\"><Text>Fallback child</Text></BrokenCustomWidget>"
                "</ColumnLayout></body></vml>"));
        tab->navigate(QStringLiteral("/custom-views"));

        QQmlEngine qmlEngine;
        FyreEngine::registerQmlImageProvider(&qmlEngine);
        QQmlComponent viewComp(&qmlEngine, QUrl(QStringLiteral("qrc:/qt/qml/Fyre/Qt/FyreView.qml")));
        QVERIFY(viewComp.isReady());

        // Suppress expected Loader.Error warning from intentional missing QML file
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

        // Custom modifier registration bumps cache generation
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

        // Standalone attr() + custom modifier + LRU hit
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

        // VSS §11 context ordering: view modifier before Shape/Text/Image modifier -> FYRE-MOD-003
        QVector<Diagnostic> ctxDiags;
        (void)FyreQtStyleParser::resolveStyle(
            {QStringLiteral("padding(8)"), QStringLiteral("fill(\"#7aa2f7\")")},
            5, &ctxDiags, ElementModifierCategory::Shape);
        bool sawCtx = false;
        for (const auto& d : ctxDiags) {
            if (d.code == QLatin1StringView("FYRE-MOD-003")) sawCtx = true;
        }
        QVERIFY(sawCtx);

        // Signature probe
        QVERIFY(FyreQtStyleParser::probeModifierSignature(u"padding(12)"));
        QVERIFY(!FyreQtStyleParser::probeModifierSignature(u"padding(-9)"));
        QVERIFY(!FyreQtStyleParser::probeModifierSignature(u"unknownFooMod()"));

        QVERIFY(FyreQtStyleParser::unregisterCustomModifier(QStringLiteral("glassTint")));
    }

    void testBindingsCustomEventJsonValidationAndFrozenSnapshotSuppression() {
        FyreEngine engine;
        QVector<InputEvent> events;
        engine.host()->setInputHandler([&](const InputEvent& ev) { events.append(ev); });

        engine.localMockHost()->registerStaticRoute(
            QStringLiteral("/bind-test"),
            QStringLiteral(
                "<!doctype qt+vml><vml><body><ColumnLayout>"
                "<Button id=\"b1\" style=\"sheet(isPresented: $openSheet); onTapGesture(count: 2, action: 'doubleTap');\">Open</Button>"
                "</ColumnLayout></body></vml>"));

        FyreTabSession* tab = engine.openTab(QStringLiteral("/bind-test"));
        const FyreNode* btn = tab->store().findByElementId(u"b1");
        QVERIFY(btn != nullptr);
        QVERIFY(btn->resolvedStyle.bindings.contains(QStringLiteral("sheet")));
        QCOMPARE(btn->resolvedStyle.eventHandlers.value(QStringLiteral("onTapGesture")).toString(),
                 QStringLiteral("doubleTap"));

        // $binding updateBinding dispatches AttributeMutation
        tab->updateBinding(btn->id, QStringLiteral("openSheet"), false, QStringLiteral("sheet:dismiss"));
        QCOMPARE(events.size(), 1);
        QCOMPARE(events.last().kind, InputEvent::Kind::AttributeMutation);
        QCOMPARE(events.last().attributeName, QStringLiteral("openSheet"));
        QCOMPARE(events.last().attributeValue, std::optional<QString>(QStringLiteral("false")));

        // Valid JSON custom event succeeds
        QVERIFY(tab->dispatchCustomEventJson(btn->id, QStringLiteral("ping"), QStringLiteral("{\"ok\":true}")));
        QCOMPARE(events.size(), 2);

        // Malformed JSON rejected with FYRE-EVT-001
        QVERIFY(!tab->dispatchCustomEventJson(btn->id, QStringLiteral("bad"), QStringLiteral("{broken json")));
        QCOMPARE(events.size(), 2);
        bool sawEvt001 = false;
        for (const auto& d : tab->store().diagnostics()) {
            if (d.code == QLatin1StringView("FYRE-EVT-001")) sawEvt001 = true;
        }
        QVERIFY(sawEvt001);

        // Frozen snapshot marks isFrozenSnapshot = true & QML suppresses events
        const QVariantMap frozen = tab->store().createFrozenSnapshot();
        QVERIFY(frozen.value(QStringLiteral("isFrozenSnapshot")).toBool());

        QQmlEngine qmlEngine;
        FyreEngine::registerQmlImageProvider(&qmlEngine);
        QQmlComponent nodeComp(&qmlEngine, QUrl(QStringLiteral("qrc:/qt/qml/Fyre/Qt/FyreNodeView.qml")));
        QVERIFY(nodeComp.isReady());
        std::unique_ptr<QObject> frozenItem(nodeComp.createWithInitialProperties({
            {QStringLiteral("session"), QVariant::fromValue(tab)},
            {QStringLiteral("theme"), engine.theme()},
            {QStringLiteral("nodeId"), QVariant::fromValue(static_cast<qulonglong>(btn->id))},
            {QStringLiteral("staticNodeData"), frozen},
            {QStringLiteral("isFrozenSnapshot"), true},
        }));
        QVERIFY(frozenItem != nullptr);
        QCOMPARE(frozenItem->property("canDispatchEvents").toBool(), false);
    }

    void testAllThirteenRenderOpsInStoreAndSession() {
        ProgrammaticMockHost host(ClientProfile::omarchyDefault());
        FyreEngine engine(&host);
        FyreTabSession* tab = engine.openTab(QStringLiteral("/ops"));

        SubtreeNode root;
        root.id = 1;
        root.kind = NodeKind::Element;
        root.tag = QStringLiteral("ColumnLayout");

        SubtreeNode tf;
        tf.id = 2;
        tf.kind = NodeKind::Element;
        tf.tag = QStringLiteral("TextField");
        tf.attributes.insert(QStringLiteral("aria-label"), QStringLiteral("Username Input"));
        root.children.append(tf);

        QSignalSpy focusSpy(tab, &FyreTabSession::focusChanged);
        QSignalSpy scrollSpy(tab, &FyreTabSession::scrollCommandChanged);
        QSignalSpy a11ySpy(tab, &FyreTabSession::accessibilityAnnouncement);

        (void)host.emitOps(static_cast<TabId>(tab->tabId()), {
            RenderOp::replaceRoot(root),
            RenderOp::setControlState(2, ControlState::fromText(QStringLiteral("ada"))),
            RenderOp::setFocus(2),
            RenderOp::setInteractionStates(2, InteractionStateBits::kFocus | InteractionStateBits::kHover),
            RenderOp::scrollTo(1, 0.0, 240.0, true),
            RenderOp::scrollIntoView(2, ScrollAnchor::Center, false),
            RenderOp::setResolvedStyles(2, QStringList{QStringLiteral("padding(10)")}),
        });

        QCOMPARE(tab->focusedNodeId(), 2ULL);
        QVERIFY(focusSpy.count() >= 1);
        QVERIFY(scrollSpy.count() >= 1);
        QCOMPARE(tab->latestScrollCommand().value(QStringLiteral("kind")).toString(),
                 QStringLiteral("scrollIntoView"));

        const QVariantMap ser = tab->nodeVariant(2);
        QCOMPARE(ser.value(QStringLiteral("isFocused")).toBool(), true);
        QCOMPARE(ser.value(QStringLiteral("aria")).toMap().value(QStringLiteral("label")).toString(),
                 QStringLiteral("Username Input"));
        QCOMPARE(ser.value(QStringLiteral("aria")).toMap().value(QStringLiteral("role")).toString(),
                 QStringLiteral("textbox"));
        QCOMPARE(ser.value(QStringLiteral("style")).toMap().value(QStringLiteral("padTop")).toDouble(), 10.0);

        // Geometry & a11y announcement hooks
        tab->reportNodeGeometry(2, 10.0, 20.0, 200.0, 38.0, true, 1.0, QStringLiteral("ada"));
        QCOMPARE(host.geometry().hitTest(50.0, 35.0), std::optional<NodeId>(2));
        tab->notifyAccessibilityAnnouncement(2, QStringLiteral("Input focused"));
        QCOMPARE(a11ySpy.count(), 1);
    }

    void testNavigationCoordinatorGoHistoryFrozenLruAndErrorBanner() {
        FyreEngine engine;
        for (int i = 0; i < 20; ++i) {
            engine.localMockHost()->registerStaticRoute(
                QStringLiteral("/p/%1").arg(i),
                QStringLiteral("<!doctype qt+vml><vml><body><Text>Page %1</Text></body></vml>").arg(i));
        }

        FyreTabSession* tab = engine.openTab(QStringLiteral("/p/0"));
        for (int i = 1; i < 20; ++i) {
            tab->navigate(QStringLiteral("/p/%1").arg(i));
        }
        QVERIFY(tab->navigation()->frozenSnapshotCount()
                <= static_cast<int>(FyreNavigationCoordinator::kMaxFrozenSnapshots));

        // goHistory(delta)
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
        sheetEv.tabId = static_cast<TabId>(tab->tabId());
        sheetEv.kind = NavigationEventKind::Committed;
        sheetEv.path = QStringLiteral("/sheet-view");
        sheetEv.title = QStringLiteral("Inspector Sheet");
        sheetEv.presentationHint = PresentationHint::Sheet;
        tab->navigation()->applyNavigationEvent(sheetEv, {}, tab->store().createFrozenSnapshot());
        QVERIFY(tab->navigation()->activeSheet().value(QStringLiteral("active")).toBool());
        tab->navigation()->dismissSheet();
        QVERIFY(!tab->navigation()->activeSheet().value(QStringLiteral("active")).toBool());
    }

    void testFifoPendingDialogsQueue() {
        FyreEngine engine;
        FyreTabSession* tab = engine.openTab();
        const auto tid = static_cast<TabId>(tab->tabId());

        engine.localMockHost()->requestDialog(tid, DialogKind::Alert, QStringLiteral("First"), QStringLiteral("One"));
        engine.localMockHost()->requestDialog(tid, DialogKind::Confirm, QStringLiteral("Second"), QStringLiteral("Two"));
        engine.localMockHost()->requestDialog(tid, DialogKind::Prompt, QStringLiteral("Third"), QStringLiteral("Three"));

        QCOMPARE(tab->pendingDialogCount(), 3);
        QCOMPARE(tab->activeDialog().value(QStringLiteral("title")).toString(), QStringLiteral("First"));

        tab->respondDialog(true);
        QCOMPARE(tab->pendingDialogCount(), 2);
        QCOMPARE(tab->activeDialog().value(QStringLiteral("title")).toString(), QStringLiteral("Second"));

        tab->respondDialog(false);
        QCOMPARE(tab->pendingDialogCount(), 1);
        QCOMPARE(tab->activeDialog().value(QStringLiteral("title")).toString(), QStringLiteral("Third"));

        tab->respondDialog(true, QStringLiteral("answer"));
        QCOMPARE(tab->pendingDialogCount(), 0);
        QVERIFY(!tab->activeDialog().value(QStringLiteral("active")).toBool());
    }

    void testMultiTabEngineWindowCoordinatorDeepLinkAndRestorableState() {
        FyreEngine engine;
        engine.localMockHost()->registerStaticRoute(
            QStringLiteral("/tab-a"), QStringLiteral("<!doctype qt+vml><vml><body><Text>A</Text></body></vml>"));
        engine.localMockHost()->registerStaticRoute(
            QStringLiteral("/tab-b"), QStringLiteral("<!doctype qt+vml><vml><body><Text>B</Text></body></vml>"));

        FyreTabSession* t1 = engine.openTab(QStringLiteral("/tab-a"));
        FyreTabSession* t2 = engine.openTab(QStringLiteral("/tab-b"));
        QCOMPARE(engine.tabCount(), 2);
        QCOMPARE(engine.session(t1->tabId()), t1);
        QCOMPARE(engine.activeSession(), t2);
        QVERIFY(engine.setActiveTab(t1->tabId()));
        QCOMPARE(engine.activeSession(), t1);

        // Window coordinator rejects unsafe schemes, opens safe URLs
        QCOMPARE(engine.windowCoordinator()->openWindow(QStringLiteral("javascript:alert(1)")), 0ULL);
        QCOMPARE(engine.windowCoordinator()->openWindow(QStringLiteral("file:///etc/passwd")), 0ULL);
        const quint64 winId = engine.windowCoordinator()->openWindow(QStringLiteral("/tab-b"), QStringLiteral("Secondary"));
        QVERIFY(winId > 0);
        QVERIFY(engine.windowCoordinator()->closeWindow(winId));

        // Deep link router guards scheme & traversal (routes to active session t1)
        QVERIFY(engine.setActiveTab(t1->tabId()));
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
        engine2.localMockHost()->registerStaticRoute(
            QStringLiteral("/tab-a"), QStringLiteral("<!doctype qt+vml><vml><body><Text>A</Text></body></vml>"));
        engine2.localMockHost()->registerStaticRoute(
            QStringLiteral("/tab-b"), QStringLiteral("<!doctype qt+vml><vml><body><Text>B</Text></body></vml>"));
        QVERIFY(engine2.restoreSessionStateJson(*jsonOpt));
        QCOMPARE(engine2.tabCount(), 2);

        QVERIFY(engine.closeTab(t2->tabId()));
        QCOMPARE(engine.tabCount(), 1);
    }

    void testMemoryPressureFlushStorageAndCommitSequenceGapResync() {
        ProgrammaticMockHost host(ClientProfile::omarchyDefault());
        FyreEngine engine(&host);
        FyreTabSession* tab = engine.openTab(QStringLiteral("/gap"));
        const auto tid = static_cast<TabId>(tab->tabId());

        SubtreeNode root;
        root.id = 1;
        root.kind = NodeKind::Element;
        root.tag = QStringLiteral("Text");
        root.attributes.insert(QStringLiteral("text"), QStringLiteral("Initial"));

        // Revision 1 (ReplaceRoot)
        (void)host.emitOpsWithSequence(tid, {RenderOp::replaceRoot(root)}, 1);
        QCOMPARE(tab->revision(), 1ULL);

        // Gap: skip revision 2, send incremental revision 5 -> FYRE-BRIDGE-001 + requestResync()!
        FyreDiagnostics::shared().clear();
        (void)host.emitOpsWithSequence(
            tid,
            {RenderOp::setAttribute(1, QStringLiteral("text"), QStringLiteral("Skipped"))},
            5);
        QVERIFY(host.resyncRequestCount() >= 1);

        bool sawGap = false;
        for (const auto& d : FyreDiagnostics::shared().recentDiagnostics()) {
            if (d.code == QLatin1StringView("FYRE-BRIDGE-001")) sawGap = true;
        }
        QVERIFY(sawGap);

        // Memory pressure & flush storage
        engine.handleMemoryPressure(MemoryPressureLevel::Critical);
        QVERIFY(!host.recordedMemoryPressure().isEmpty());
        QCOMPARE(host.recordedMemoryPressure().last(), MemoryPressureLevel::Critical);

        engine.flushStorage();
        QVERIFY(host.flushStorageCount() >= 1);
    }

    void testNetworkMonitorAutoReloadAndPreserveStoreUnderReplaceOverlay() {
        FyreEngine engine;
        engine.setAutoReloadOnReconnect(true);

        int loadCount = 0;
        engine.localMockHost()->registerRoute(QStringLiteral("/live"), [&](const ClientProfile&) {
            ++loadCount;
            return MockRouteResponse::ok(
                QStringLiteral("<!doctype qt+vml><vml><body><Text id=\"live-txt\">Live Visit #%1</Text></body></vml>").arg(loadCount),
                QStringLiteral("text/qt+vml"), true);
        });
        engine.localMockHost()->registerRoute(QStringLiteral("/fail-503"), [](const ClientProfile&) {
            return MockRouteResponse::serviceUnavailable();
        });

        FyreTabSession* tab = engine.openTab(QStringLiteral("/live"));
        QCOMPARE(loadCount, 1);
        QVERIFY(tab->store().findByElementId(u"live-txt") != nullptr);

        // Network goes offline then reconnects -> triggers autoReloadOnReconnect on /live!
        ReachabilityState off;
        off.isConnected = false;
        off.interfaceKind = QStringLiteral("none");
        engine.networkMonitor()->setSimulatedReachability(off);
        QVERIFY(tab->isOffline());

        ReachabilityState on;
        on.isConnected = true;
        on.interfaceKind = QStringLiteral("wifi");
        engine.networkMonitor()->setSimulatedReachability(on);
        QVERIFY(!tab->isOffline());
        QVERIFY(loadCount >= 2);

        // Simulated 503 Replace fallback preserves underlying FyreStore!
        tab->navigate(QStringLiteral("/fail-503"));
        QVERIFY(tab->store().findByElementId(u"live-txt") != nullptr);
        QVERIFY(tab->lifecycleTemplateVariant().value(QStringLiteral("active")).toBool());
        QCOMPARE(tab->lifecycleTemplateVariant().value(QStringLiteral("presentation")).toString(),
                 QStringLiteral("replace"));
    }

    void testFontRegistryHttpFetchDiskCacheCssLevel4AndFontFaceEvents() {
        QTemporaryDir cacheDir;
        QVERIFY(cacheDir.isValid());

        // Find a real local TTF so Qt's QFontDatabase::addApplicationFontFromData succeeds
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

        QVector<InputEvent> customEvs;
        engine.host()->setInputHandler([&](const InputEvent& ev) {
            if (ev.kind == InputEvent::Kind::CustomEvent) customEvs.append(ev);
        });

        engine.localMockHost()->registerStaticRoute(
            QStringLiteral("/fonts-ev"),
            QStringLiteral(
                "<!doctype qt+vml><vml><body>"
                "<FontFace id=\"ff-ok\" family=\"RemoteSans\" src=\"https://cdn.example.com/ok.ttf\" weight=\"700\" style=\"italic\"/>"
                "<FontFace id=\"ff-bad\" family=\"MissingSans\" src=\"https://cdn.example.com/bad.ttf\"/>"
                "</body></vml>"));

        FyreTabSession* tab = engine.openTab(QStringLiteral("/fonts-ev"));
        const FyreNode* okNode = tab->store().findByElementId(u"ff-ok");
        const FyreNode* badNode = tab->store().findByElementId(u"ff-bad");
        QVERIFY(okNode != nullptr);
        QVERIFY(badNode != nullptr);

        tab->loadFontFaceNode(badNode->id, QStringLiteral("MissingSans"), QStringLiteral("https://cdn.example.com/bad.ttf"));
        bool sawErrorEvent = false;
        for (const auto& ev : customEvs) {
            if (ev.eventName == QLatin1StringView("error")) sawErrorEvent = true;
        }
        QVERIFY(sawErrorEvent);

        if (!realFontBytes.isEmpty()) {
            tab->loadFontFaceNode(
                okNode->id, QStringLiteral("RemoteSans"), QStringLiteral("https://cdn.example.com/ok.ttf"),
                QStringLiteral("700"), QStringLiteral("italic"));
            QVERIFY(engine.fontRegistry().isLoaded(QStringLiteral("RemoteSans")));
            // Disk cache file written
            QVERIFY(QFile::exists(engine.fontRegistry().cachedFilePathForUrl(QStringLiteral("https://cdn.example.com/ok.ttf"))));

            // CSS Fonts Level 4 weight/style matching
            const auto matched = engine.fontRegistry().matchFontFace(QStringLiteral("RemoteSans"), 700, QStringLiteral("italic"));
            QVERIFY(matched.has_value());
            QCOMPARE(matched->weight, 700);
            QCOMPARE(matched->style, QStringLiteral("italic"));

            // Second registry pointing to same disk cache hits disk without invoking remote fetcher!
            FyreFontRegistry second;
            second.setDiskCacheDirectory(cacheDir.path());
            int secondFetches = 0;
            second.setRemoteFetcher([&](const QString&, auto done) {
                ++secondFetches;
                done({}, QStringLiteral("should not hit network"));
            });
            FontFaceDescriptor desc;
            desc.family = QStringLiteral("RemoteSans");
            desc.src = QStringLiteral("https://cdn.example.com/ok.ttf");
            QVERIFY(second.registerFromDescriptor(desc));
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

        // 3rd image evicts LRU (capacity 2)
        loader.requestLoad(QStringLiteral("https://img.example.com/3.png"));
        QCOMPARE(loader.entryCount(), static_cast<std::size_t>(2));

        // Failure phase
        loader.requestLoad(QStringLiteral("https://img.example.com/fail.png"));
        QCOMPARE(loader.phaseForUrl(QStringLiteral("https://img.example.com/fail.png")), QStringLiteral("failure"));

        // AsyncImageProvider serves cached image
        FyreAsyncImageProvider provider(&loader);
        QSize sz;
        const QImage served = provider.requestImage(
            QString::fromUtf8(QUrl::toPercentEncoding(QStringLiteral("https://img.example.com/3.png"))),
            &sz, QSize());
        QVERIFY(!served.isNull());
        QCOMPARE(sz, QSize(16, 16));
    }

    void testCoreCapabilitiesClipboardFilePickerShare() {
        FyreEngine engine;
        QString storedClipboard;
        engine.registerCapability(std::make_shared<QtClipboardCapability>(
            [&]() { return storedClipboard; },
            [&](const QString& t) { storedClipboard = t; }));
        engine.registerCapability(std::make_shared<QtFilePickerCapability>(
            [](const QJsonObject&) { return QStringList{QStringLiteral("/tmp/demo.vml")}; },
            [](const QJsonObject&) { return QStringLiteral("/tmp/saved.vml"); }));
        QString sharedUrl;
        engine.registerCapability(std::make_shared<QtShareCapability>(
            [&](const QString&, const QString&, const QString& url) {
                sharedUrl = url;
                return true;
            }));

        // Invoke through crane-mock v0.2.0 capability hook!
        const auto wRes = engine.host()->invokeCapability(
            QStringLiteral("fyre.clipboard"), QStringLiteral("writeText"),
            QStringLiteral("{\"text\":\"hello-fyre\"}"));
        QVERIFY(wRes.has_value() && wRes->contains(QStringLiteral("\"ok\":true")));
        QCOMPARE(storedClipboard, QStringLiteral("hello-fyre"));

        const auto rRes = engine.host()->invokeCapability(
            QStringLiteral("fyre.clipboard"), QStringLiteral("readText"), QStringLiteral("{}"));
        QVERIFY(rRes.has_value() && rRes->contains(QStringLiteral("hello-fyre")));

        const auto pickRes = engine.host()->invokeCapability(
            QStringLiteral("fyre.filePicker"), QStringLiteral("pickFile"), QStringLiteral("{}"));
        QVERIFY(pickRes.has_value() && pickRes->contains(QStringLiteral("/tmp/demo.vml")));

        const auto shareOk = engine.host()->invokeCapability(
            QStringLiteral("fyre.share"), QStringLiteral("share"),
            QStringLiteral("{\"url\":\"https://fyre.dev\"}"));
        QVERIFY(shareOk.has_value() && shareOk->contains(QStringLiteral("\"shared\":true")));
        QCOMPARE(sharedUrl, QStringLiteral("https://fyre.dev"));

        // Unsafe URL rejected by share capability
        const auto shareBad = engine.host()->invokeCapability(
            QStringLiteral("fyre.share"), QStringLiteral("share"),
            QStringLiteral("{\"url\":\"javascript:alert(1)\"}"));
        QVERIFY(shareBad.has_value() && shareBad->contains(QStringLiteral("UNSAFE_URL")));
    }

    void testEnvironmentMonitorAndDevToolsIntegration() {
        FyreEngine engine;
        FyreTabSession* tab = engine.openTab();

        engine.environmentMonitor()->setReducedMotion(true);
        engine.environmentMonitor()->setHighContrast(true);
        engine.environmentMonitor()->setSafeAreaInsets(12.0, 24.0, 4.0, 4.0, 0.0);
        QVERIFY(tab->reducedMotion());
        QVERIFY(engine.acceptHeader().contains(QStringLiteral("contrast=high")));

        DevToolsOptions opts;
        opts.enabled = true;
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
        engine.localMockHost()->registerStaticRoute(
            QStringLiteral("/parity-all"),
            QStringLiteral(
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
                "</body></vml>"));

        FyreTabSession* tab = engine.openTab(QStringLiteral("/parity-all"));
        QCOMPARE(tab->diagnosticCount(), 0);

        QQmlEngine qmlEngine;
        FyreEngine::registerQmlImageProvider(&qmlEngine);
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
        // 1. Shape fill, Text underline/strikethrough/lineLimit, onTapGestureCount, $binding keys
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

        QVector<Diagnostic> bindDiags;
        const FyreQtStyle bindStyle = FyreQtStyleParser::resolveStyleString(
            u"sheet(isPresented: $openSheet, title: 'Settings'); onTapGesture(count: 2, action: 'dbl');", 3, &bindDiags);
        QVERIFY(bindDiags.isEmpty());
        const QVariantMap bindMap = bindStyle.toVariantMap();
        const QVariantMap evMap = bindMap.value(QStringLiteral("events")).toMap();
        QCOMPARE(evMap.value(QStringLiteral("onTapGestureCount")).toInt(), 2);
        const QVariantMap sheetBind = bindMap.value(QStringLiteral("bindings")).toMap().value(QStringLiteral("sheet")).toMap();
        QCOMPARE(sheetBind.value(QStringLiteral("kind")).toString(), QStringLiteral("sheet"));
        QCOMPARE(sheetBind.value(QStringLiteral("attributeName")).toString(), QStringLiteral("openSheet"));
        QCOMPARE(sheetBind.value(QStringLiteral("eventName")).toString(), QStringLiteral("openSheetChanged"));
        QCOMPARE(sheetBind.value(QStringLiteral("title")).toString(), QStringLiteral("Settings"));

        // 2. Semantic color(primary) adapts to System Light vs Tokyo Night in a real QQuickWindow
        FyreEngine engine;
        engine.localMockHost()->registerStaticRoute(
            QStringLiteral("/contrast"),
            QStringLiteral("<!doctype qt+vml><vml><body><Text id=\"sem-txt\" style=\"color(primary);\">Contrast</Text></body></vml>"));
        engine.setTheme(QStringLiteral("system-light"));
        FyreTabSession* tab = engine.openTab(QStringLiteral("/contrast"));
        const FyreNode* txtNode = tab->store().findByElementId(u"sem-txt");
        QVERIFY(txtNode != nullptr);

        QQuickWindow win;
        win.resize(640, 480);
        QQmlEngine qmlEngine;
        FyreEngine::registerQmlImageProvider(&qmlEngine);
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

        QQuickItem* nv = findNodeViewItem(viewItem, static_cast<qulonglong>(txtNode->id));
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

    void testMountedWindowBindingSheetNavSheetAndGoBackStack() {
        FyreEngine engine;
        QVector<InputEvent> events;
        engine.host()->setInputHandler([&](const InputEvent& ev) {
            events.append(ev);
        });

        engine.localMockHost()->registerStaticRoute(
            QStringLiteral("/page1"),
            QStringLiteral(
                "<!doctype qt+vml><vml><body>"
                "<ColumnLayout>"
                "  <Card id=\"host-card\" openSheet=\"false\" style=\"sheet(isPresented: $openSheet, title: 'Live Sheet');\">"
                "    <Text>Main View</Text>"
                "    <Text template=\"content\">Bound Sheet Body</Text>"
                "  </Card>"
                "</ColumnLayout>"
                "</body></vml>"));
        engine.localMockHost()->registerStaticRoute(
            QStringLiteral("/page2"),
            QStringLiteral("<!doctype qt+vml><vml><body><Text>Page Two</Text></body></vml>"));

        FyreTabSession* tab = engine.openTab(QStringLiteral("/page1"));
        const FyreNode* card = tab->store().findByElementId(u"host-card");
        QVERIFY(card != nullptr);

        QQuickWindow win;
        win.resize(800, 600);
        QQmlEngine qmlEngine;
        FyreEngine::registerQmlImageProvider(&qmlEngine);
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

        // 1. $binding sheet opens when attribute flips to "true", closes via close(), and REOPENS cleanly!
        (void)engine.localMockHost()->emitOps(
            static_cast<TabId>(tab->tabId()),
            {RenderOp::setAttribute(card->id, QStringLiteral("openSheet"), QStringLiteral("true"))});
        QCoreApplication::processEvents();

        QQuickItem* nv = findNodeViewItem(viewItem, static_cast<qulonglong>(card->id));
        QVERIFY(nv != nullptr);
        const QList<QObject*> popups = findObjectsByInherits(nv, "QQuickPopup");
        QVERIFY(!popups.isEmpty());
        QObject* sheetPopup = popups.first();
        QTRY_VERIFY(sheetPopup->property("opened").toBool());

        // Simulate Escape / backdrop dismiss
        QVERIFY(QMetaObject::invokeMethod(sheetPopup, "close"));
        QCoreApplication::processEvents();
        QTRY_VERIFY(!sheetPopup->property("opened").toBool());

        // Verify AttributeMutation(openSheet="false") was dispatched
        bool sawDismissMutation = false;
        for (const auto& ev : events) {
            if (ev.kind == InputEvent::Kind::AttributeMutation
                && ev.attributeName == QLatin1StringView("openSheet")
                && ev.attributeValue == std::optional<QString>(QStringLiteral("false"))) {
                sawDismissMutation = true;
            }
        }
        QVERIFY(sawDismissMutation);

        // Reflect server setting openSheet=false then re-opening openSheet=true
        (void)engine.localMockHost()->emitOps(
            static_cast<TabId>(tab->tabId()),
            {RenderOp::setAttribute(card->id, QStringLiteral("openSheet"), QStringLiteral("false"))});
        QCoreApplication::processEvents();
        (void)engine.localMockHost()->emitOps(
            static_cast<TabId>(tab->tabId()),
            {RenderOp::setAttribute(card->id, QStringLiteral("openSheet"), QStringLiteral("true"))});
        QCoreApplication::processEvents();
        QTRY_VERIFY(sheetPopup->property("opened").toBool());

        // Close sheet cleanly before testing NavigationCoordinator sheet
        (void)engine.localMockHost()->emitOps(
            static_cast<TabId>(tab->tabId()),
            {RenderOp::setAttribute(card->id, QStringLiteral("openSheet"), QStringLiteral("false"))});
        QCoreApplication::processEvents();

        // 2. NavigationCoordinator Sheet renders real snapshot content via "snapshot" key
        NavigationEvent sheetEv;
        sheetEv.tabId = static_cast<TabId>(tab->tabId());
        sheetEv.kind = NavigationEventKind::Committed;
        sheetEv.path = QStringLiteral("/sheet-detail");
        sheetEv.title = QStringLiteral("Nav Sheet");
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
        engine.localMockHost()->registerStaticRoute(
            QStringLiteral("/inc"),
            QStringLiteral(
                "<!doctype qt+vml><vml><body>"
                "<ColumnLayout id=\"box\">"
                "  <Text id=\"t1\">First</Text>"
                "  <Text id=\"t2\">Second</Text>"
                "</ColumnLayout>"
                "</body></vml>"));

        FyreTabSession* tab = engine.openTab(QStringLiteral("/inc"));
        const FyreNode* box = tab->store().findByElementId(u"box");
        const FyreNode* t1 = tab->store().findByElementId(u"t1");
        const FyreNode* t2 = tab->store().findByElementId(u"t2");
        QVERIFY(box != nullptr && t1 != nullptr && t2 != nullptr);

        QQuickWindow win;
        win.resize(640, 480);
        QQmlEngine qmlEngine;
        FyreEngine::registerQmlImageProvider(&qmlEngine);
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

        QQuickItem* t1Before = findNodeViewItem(viewItem, static_cast<qulonglong>(t1->id));
        QVERIFY(t1Before != nullptr);

        // Insert a 3rd sibling and remove t2 — t1's delegate pointer MUST be preserved!
        SubtreeNode t3;
        t3.id = 9001;
        t3.kind = NodeKind::Element;
        t3.tag = QStringLiteral("Text");
        t3.attributes.insert(QStringLiteral("id"), QStringLiteral("t3"));
        t3.attributes.insert(QStringLiteral("text"), QStringLiteral("Third"));

        (void)engine.localMockHost()->emitOps(
            static_cast<TabId>(tab->tabId()),
            {RenderOp::insertChild(box->id, t3)});
        QCoreApplication::processEvents();

        QQuickItem* t1AfterInsert = findNodeViewItem(viewItem, static_cast<qulonglong>(t1->id));
        QCOMPARE(t1AfterInsert, t1Before);
        QVERIFY(findNodeViewItem(viewItem, 9001ULL) != nullptr);

        (void)engine.localMockHost()->emitOps(
            static_cast<TabId>(tab->tabId()),
            {RenderOp::removeNode(t2->id)});
        QCoreApplication::processEvents();

        QQuickItem* t1AfterRemove = findNodeViewItem(viewItem, static_cast<qulonglong>(t1->id));
        QCOMPARE(t1AfterRemove, t1Before);
    }

    void testWindowResizePreservesThemeGeometryResetAndSecurityGuards() {
        FyreEngine engine;
        engine.localMockHost()->registerStaticRoute(
            QStringLiteral("/geo-a"),
            QStringLiteral("<!doctype qt+vml><vml><body><ColumnLayout id=\"gbox\"><Text id=\"g1\">A</Text><Text id=\"g2\">B</Text></ColumnLayout></body></vml>"));
        engine.localMockHost()->registerStaticRoute(
            QStringLiteral("/geo-b"),
            QStringLiteral("<!doctype qt+vml><vml><body><Text id=\"g3\">C</Text></body></vml>"));

        // 1. User theme override must NOT be clobbered on window resize and emits 0 themeChanged signals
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

        // 2. GeometrySnapshot removes unmounted nodes and resets on route ReplaceRoot
        FyreTabSession* tab = engine.openTab(QStringLiteral("/geo-a"));
        const FyreNode* g1 = tab->store().findByElementId(u"g1");
        const FyreNode* g2 = tab->store().findByElementId(u"g2");
        QVERIFY(g1 != nullptr && g2 != nullptr);
        tab->reportNodeGeometry(g1->id, 10, 20, 100, 30, true, 1.0, QStringLiteral("A"));
        tab->reportNodeGeometry(g2->id, 10, 60, 100, 30, true, 1.0, QStringLiteral("B"));
        QVERIFY(tab->nodeGeometry(g1->id).value(QStringLiteral("found")).toBool());

        (void)engine.localMockHost()->emitOps(
            static_cast<TabId>(tab->tabId()),
            {RenderOp::removeNode(g2->id)});
        QVERIFY(!tab->nodeGeometry(g2->id).value(QStringLiteral("found")).toBool());
        QVERIFY(tab->nodeGeometry(g1->id).value(QStringLiteral("found")).toBool());

        tab->navigate(QStringLiteral("/geo-b"));
        QVERIFY(!tab->nodeGeometry(g1->id).value(QStringLiteral("found")).toBool());

        // 3. file:// security parity on ImageLoader & FontRegistry + dangling-free FyreAsyncImageProvider
        std::unique_ptr<FyreAsyncImageProvider> provider;
        {
            FyreImageLoader loader(4, 1024 * 1024);
            loader.requestLoad(QStringLiteral("file:///etc/passwd"));
            QCOMPARE(loader.phaseForUrl(QStringLiteral("file:///etc/passwd")), QStringLiteral("failure"));
            provider = std::make_unique<FyreAsyncImageProvider>(&loader);
        }
        // loader is now destroyed — requesting an image must safely return null QImage (zero UAF!)
        QSize sz;
        const QImage afterDestroy = provider->requestImage(QStringLiteral("https%3A%2F%2Fexample.com%2Fa.png"), &sz, QSize());
        QVERIFY(afterDestroy.isNull());

        FyreFontRegistry fontReg;
        FontFaceDescriptor localFileFont;
        localFileFont.family = QStringLiteral("BlockedFont");
        localFileFont.src = QStringLiteral("file:///System/Library/Fonts/Supplemental/Arial.ttf");
        QVERIFY(!fontReg.registerFromDescriptor(localFileFont));
        localFileFont.src = QStringLiteral("/System/Library/Fonts/Supplemental/Arial.ttf");
        QVERIFY(!fontReg.registerFromDescriptor(localFileFont));
    }
};

QTEST_MAIN(FyreQtTests)
#include "fyre_qt_tests.moc"
