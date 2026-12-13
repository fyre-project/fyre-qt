#include "fyre/qt/fyre_qt.h"

#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QTest>

using namespace fyre::bridge;
using namespace fyre::qt;

class FyreQtTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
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
            if (d.code == QLatin1StringView("QT_TAG_CASING_TYPO")) {
                sawCasing = true;
            }
            if (d.code == QLatin1StringView("QT_UNKNOWN_TAG")) {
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
        engine.host()->registerStylesheet(
            QStringLiteral("/styles/test.vss"),
            QStringLiteral("text/qt+vss"),
            QStringLiteral(
                ".accent-box { background(\"#7aa2f7\"); }\n"
                "@media (theme: catppuccin) { .accent-box { background(\"#cba6f7\"); } }\n"
                "@media (color-scheme: light) { .accent-box { background(\"#3b6cf5\"); } }\n"));

        engine.host()->registerStaticRoute(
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
        static QStringList capturedWarnings;
        capturedWarnings.clear();

        QtMessageHandler prev = qInstallMessageHandler([](QtMsgType type, const QMessageLogContext&, const QString& msg) {
            if (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg) {
                capturedWarnings.append(msg);
            }
        });

        FyreEngine engine;
        engine.host()->registerStaticRoute(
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
};

QTEST_MAIN(FyreQtTests)
#include "fyre_qt_tests.moc"
