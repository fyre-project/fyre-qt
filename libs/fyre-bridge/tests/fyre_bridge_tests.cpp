#include <QtTest/QtTest>

#include "fyre/bridge/bridge.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>

using namespace fyre::bridge;

class FyreBridgeTests : public QObject {
    Q_OBJECT

private slots:
    void testVmlFullDocumentAndHeadMetadata();
    void testVmlFragmentModeAndExactCasing();
    void testVmlDoctypeVariantsAndBom();
    void testVmlSecurityRejectsXxeAndDtdSubsets();
    void testVmlMalformedXmlReturnsDiagnostic();

    void testProfileAcceptHeaderRoundTripOmarchyKdeMacosWindows();
    void testProfileAcceptHeaderLegacyAndQualityNegotiation();

    void testVssCommentStrippingPreservesUrlsAndBom();
    void testVssImportResolutionCycleDepthAndUrlSanitization();
    void testVssLayerCascadeOrdering();
    void testVssMediaQueriesFullMatrix();
    void testVssSupportsQueriesAndMemoization();
    void testVssFontFaceExtractionAndSecurity();
    void testVssCssNestingAndDepthLimit();
    void testVssCaseSensitiveSelectorsCombinatorsAndPseudos();
    void testVssCascadeSpecificityAndSourceOrder();
    void testVssOrderedModifierResetStatement();
    void testVssCustomPropertiesInheritanceAndFallbacks();
    void testVssVarBillionLaughsAndCycleDosGuard();
    void testVssAttrFunctionSubstitution();
    void testVssInlineStyleFolding();
    void testVssDialectMismatchSkipping();
    void testVssStyleTableInterningDeduplication();

    void testLifecycleTemplateStoreFourTierCascade();

    void testMockHostNavigationAndProfileNegotiation();
    void testMockHostOfflinePwaCacheHitAndMiss();
    void testMockHostSimulatedHttp503And404();
    void testMockHostHistoryStackBackForwardReloadPopToRoot();
    void testMockHostAtomicEmitOpsAndRollback();
    void testMockHostFocusHoverActiveIncrementalRestyle();
    void testMockHostSyncClientProfileMediaReeval();
    void testMockHostDialogBridgeAndInputEvents();

    // Phase 3 v0.2.0 bridge & parity tests
    void testExtendedAcceptHeaderParametersRoundTrip();
    void testDialectManifestWireQueryAndJsonWithPascalLink();
    void testDevToolsStartStopAndQueryInfo();
    void testCapabilityAndNativeFunctionHooks();
    void testProgrammaticMockHostFullLifecycleAndAllRenderOps();
    void testGeometrySnapshotLiveBoundsHitTestAndScroll();
    void testTier2DiskLifecycleStorePersistenceCapAndLruEviction();
    void testVssRealSignatureSupportsProbeAndSupportedElements();
};

void FyreBridgeTests::testVmlFullDocumentAndHeadMetadata() {
    const QString vml = QStringLiteral(R"VML(<!doctype qt+vml>
<vml>
  <head>
    <title>Omarchy Control Center</title>
    <link rel="stylesheet" type="text/qt+vss" href="/styles/base.vss" media="(color-scheme: dark)"/>
    <style type="text/qt+vss">
      :root { --accent: #7aa2f7; }
    </style>
    <meta name="theme-color" content="#1a1b26"/>
    <meta name="viewport" content="desktop-tiling"/>
    <FontFace family="JetBrains Mono" src="https://cdn.example.com/jbmono.woff2" weight="400" style="normal" display="swap"/>
    <template name="disconnected" presentation="overlay">
      <ColumnLayout class="offline-banner">
        <Label text="Reconnecting to Fyre..."/>
      </ColumnLayout>
    </template>
    <template name="not-found" presentation="replace">
      <ColumnLayout class="missing-route">
        <Label text="Custom 404"/>
      </ColumnLayout>
    </template>
  </head>
  <body class="workspace-root">
    <ColumnLayout id="main" spacing="12">
      <Label id="heading">Welcome</Label>
      <Button id="cta" class="primary" onClick="launch">Launch</Button>
    </ColumnLayout>
  </body>
</vml>)VML");

    const VmlParseResult res = VmlParser::parse(vml);
    QVERIFY2(res.ok, "Expected full VML document to parse cleanly");
    QVERIFY(res.document.has_value());

    const ParsedVmlDocument& doc = *res.document;
    QCOMPARE(doc.doctype, QStringLiteral("qt+vml"));
    QVERIFY(!doc.isFragment);
    QCOMPARE(doc.head.title, QStringLiteral("Omarchy Control Center"));
    QCOMPARE(doc.head.links.size(), 1);
    QCOMPARE(doc.head.links[0].href, QStringLiteral("/styles/base.vss"));
    QCOMPARE(doc.head.links[0].type, QStringLiteral("text/qt+vss"));
    QCOMPARE(doc.head.links[0].media, QStringLiteral("(color-scheme: dark)"));
    QCOMPARE(doc.head.inlineStyles.size(), 1);
    QCOMPARE(doc.head.styleSources.size(), 2);
    QVERIFY(doc.head.styleSources[0].isLink());
    QVERIFY(doc.head.styleSources[1].isInline());
    QCOMPARE(doc.head.meta.value(QStringLiteral("theme-color")), QStringLiteral("#1a1b26"));
    QCOMPARE(doc.head.meta.value(QStringLiteral("viewport")), QStringLiteral("desktop-tiling"));

    QCOMPARE(doc.head.fontFaces.size(), 1);
    QCOMPARE(doc.head.fontFaces[0].family, QStringLiteral("JetBrains Mono"));
    QCOMPARE(doc.head.fontFaces[0].src, QStringLiteral("https://cdn.example.com/jbmono.woff2"));
    QCOMPARE(doc.head.fontFaces[0].weight, QStringLiteral("400"));
    QCOMPARE(doc.head.fontFaces[0].style, QStringLiteral("normal"));
    QCOMPARE(doc.head.fontFaces[0].display, QStringLiteral("swap"));

    QCOMPARE(doc.head.lifecycleTemplates.size(), 2);
    QCOMPARE(doc.head.lifecycleTemplates[0].kind, LifecycleTemplateKind::Disconnected);
    QCOMPARE(doc.head.lifecycleTemplates[0].presentation, LifecyclePresentation::Overlay);
    QVERIFY(doc.head.lifecycleTemplates[0].parsedRoot.has_value());
    QCOMPARE(doc.head.lifecycleTemplates[0].parsedRoot->tag, QStringLiteral("ColumnLayout"));
    QCOMPARE(doc.head.lifecycleTemplates[1].kind, LifecycleTemplateKind::NotFound);
    QCOMPARE(doc.head.lifecycleTemplates[1].presentation, LifecyclePresentation::Replace);

    QCOMPARE(doc.root.tag, QStringLiteral("body"));
    QVERIFY(doc.root.hasClass(u"workspace-root"));
    QCOMPARE(doc.root.children.size(), 1);
    QCOMPARE(doc.root.children[0].tag, QStringLiteral("ColumnLayout"));
    QCOMPARE(doc.root.children[0].children.size(), 2);
    QCOMPARE(doc.root.children[0].children[0].children[0].kind, NodeKind::Text);
    QCOMPARE(doc.root.children[0].children[0].children[0].text, QStringLiteral("Welcome"));
}

void FyreBridgeTests::testVmlFragmentModeAndExactCasing() {
    const QString fragment = QStringLiteral(R"VML(
<NavigationSplitView Layout.fillWidth="true" data-TestId="splitView">
  <ColumnLayout spacing="8">
    <TextField placeholderText="Search..." onAccepted="runSearch" fontWeight="DemiBold"/>
    <Label xml:space="preserve">  exact spaces  </Label>
  </ColumnLayout>
</NavigationSplitView>)VML");

    const VmlParseResult res = VmlParser::parse(fragment);
    QVERIFY(res.ok);
    QVERIFY(res.document.has_value());
    QVERIFY(res.document->isFragment);
    QCOMPARE(res.document->root.tag, QStringLiteral("NavigationSplitView"));
    QCOMPARE(res.document->root.attribute(u"Layout.fillWidth"), std::optional<QString>(QStringLiteral("true")));
    QCOMPARE(res.document->root.attribute(u"data-TestId"), std::optional<QString>(QStringLiteral("splitView")));
    QCOMPARE(res.document->root.attribute(u"data-testid"), std::nullopt);

    const SubtreeNode& tf = res.document->root.children[0].children[0];
    QCOMPARE(tf.tag, QStringLiteral("TextField"));
    QCOMPARE(tf.attribute(u"placeholderText"), std::optional<QString>(QStringLiteral("Search...")));
    QCOMPARE(tf.attribute(u"onAccepted"), std::optional<QString>(QStringLiteral("runSearch")));
    QCOMPARE(tf.attribute(u"fontWeight"), std::optional<QString>(QStringLiteral("DemiBold")));

    const SubtreeNode& lbl = res.document->root.children[0].children[1];
    QCOMPARE(lbl.children.size(), 1);
    QCOMPARE(lbl.children[0].text, QStringLiteral("  exact spaces  "));
}

void FyreBridgeTests::testVmlDoctypeVariantsAndBom() {
    const QString withBom = QString(QChar(0xFEFF))
        + QStringLiteral("<!-- header comment -->\n<!DOCTYPE QT+VML>\n<vml><body><Label text=\"ok\"/></body></vml>");
    const VmlParseResult r1 = VmlParser::parse(withBom);
    QVERIFY(r1.ok);
    QCOMPARE(r1.document->doctype, QStringLiteral("qt+vml"));

    const QString genericVml = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!doctype vml>\n<vml><body><Label text=\"ok\"/></body></vml>");
    const VmlParseResult r2 = VmlParser::parse(genericVml);
    QVERIFY(r2.ok);
    QCOMPARE(r2.document->doctype, QStringLiteral("vml"));
}

void FyreBridgeTests::testVmlSecurityRejectsXxeAndDtdSubsets() {
    const QStringList maliciousInputs = {
        QStringLiteral("<!DOCTYPE vml [ <!ENTITY xxe SYSTEM \"file:///etc/passwd\"> ]><vml><body><Label>&xxe;</Label></body></vml>"),
        QStringLiteral("<!DOCTYPE vml SYSTEM \"http://attacker.invalid/evil.dtd\"><vml><body><Label/></body></vml>"),
        QStringLiteral("<!DOCTYPE vml PUBLIC \"-//Evil//DTD//EN\" \"http://attacker.invalid/evil.dtd\"><vml><body><Label/></body></vml>"),
        QStringLiteral("<!ENTITY boom \"lol\"><vml><body><Label/></body></vml>"),
        QStringLiteral("<!ATTLIST Label x CDATA #IMPLIED><vml><body><Label/></body></vml>"),
        QStringLiteral("<!ELEMENT Label (#PCDATA)><vml><body><Label/></body></vml>"),
        QStringLiteral("<!NOTATION gif SYSTEM \"image/gif\"><vml><body><Label/></body></vml>"),
        QStringLiteral("<!doctype html><vml><body><Label/></body></vml>"),
        QStringLiteral("<!doctype swiftui+vml><vml><body><Label/></body></vml>"),
        QStringLiteral("<!doctype qt+vml><!doctype qt+vml><vml><body><Label/></body></vml>"),
    };

    for (const QString& input : maliciousInputs) {
        const VmlParseResult res = VmlParser::parse(input);
        QVERIFY2(!res.ok, qPrintable(QStringLiteral("Expected rejection for: %1").arg(input)));
        QVERIFY(!res.document.has_value());
        bool hasSecurityDiag = false;
        for (const auto& d : res.diagnostics) {
            if (d.code == QLatin1StringView("VML_SECURITY_ERROR")) {
                hasSecurityDiag = true;
            }
        }
        QVERIFY2(hasSecurityDiag, qPrintable(QStringLiteral("Expected VML_SECURITY_ERROR for: %1").arg(input)));
    }
}

void FyreBridgeTests::testVmlMalformedXmlReturnsDiagnostic() {
    QVERIFY(!VmlParser::parse(u"").ok);
    QVERIFY(!VmlParser::parse(u"   \n\t  ").ok);

    const VmlParseResult mismatched = VmlParser::parse(u"<ColumnLayout><Label></ColumnLayout>");
    QVERIFY(!mismatched.ok);
    QVERIFY(!mismatched.diagnostics.isEmpty());
    QCOMPARE(mismatched.diagnostics.first().severity, DiagnosticSeverity::Error);
    QCOMPARE(mismatched.diagnostics.first().code, QStringLiteral("VML_PARSE_ERROR"));
}

void FyreBridgeTests::testProfileAcceptHeaderRoundTripOmarchyKdeMacosWindows() {
    const QVector<ClientProfile> profiles = {
        ClientProfile::omarchyDefault(),
        ClientProfile::kdeDefault(),
        []() {
            ClientProfile p = ClientProfile::macosDefault();
            p.osVersion = QStringLiteral("macOS 15.3 (Sequoia)");
            p.reducedMotion = true;
            p.locale = QStringLiteral("en-GB");
            return p;
        }(),
        []() {
            ClientProfile p = ClientProfile::windowsDefault();
            p.theme = OmarchyTheme::Everforest;
            p.width = 2560;
            p.height = 1440;
            p.scale = 1.75;
            return p;
        }(),
    };

    for (const ClientProfile& original : profiles) {
        const QString header = original.acceptHeader();
        QVERIFY(header.startsWith(QStringLiteral("text/qt+vml; ")));
        const auto parsed = ClientProfile::parseAcceptHeader(header);
        QVERIFY2(parsed.has_value(), qPrintable(QStringLiteral("Failed to parse header: %1").arg(header)));
        QCOMPARE(parsed->dialect, QStringLiteral("qt"));
        QCOMPARE(parsed->target, original.target);
        QCOMPARE(parsed->compositor, original.compositor);
        QCOMPARE(parsed->colorScheme, original.colorScheme);
        QCOMPARE(parsed->theme, original.theme);
        QCOMPARE(parsed->tiling, original.tiling);
        QCOMPARE(parsed->scale, original.scale);
        QCOMPARE(parsed->width, original.width);
        QCOMPARE(parsed->height, original.height);
        QCOMPARE(parsed->reducedMotion, original.reducedMotion);
        QCOMPARE(parsed->locale, original.locale);
        QCOMPARE(parsed->osVersion, original.osVersion);
    }
}

void FyreBridgeTests::testProfileAcceptHeaderLegacyAndQualityNegotiation() {
    const QString legacyHeader = QStringLiteral(
        "application/qt+vml; target=kde; compositor=kwin; color-scheme=dark; theme=catppuccin; tiling=false; scale=1.5; width=1920; height=1080; reduced-motion=false; locale=de-DE; os=\"Plasma 6.3\"");
    const auto parsedLegacy = ClientProfile::parseAcceptHeader(legacyHeader);
    QVERIFY(parsedLegacy.has_value());
    QCOMPARE(parsedLegacy->dialect, QStringLiteral("qt"));
    QCOMPARE(parsedLegacy->target, TargetPlatform::Kde);
    QCOMPARE(parsedLegacy->compositor, QStringLiteral("kwin"));
    QCOMPARE(parsedLegacy->theme, OmarchyTheme::Catppuccin);
    QCOMPARE(parsedLegacy->osVersion, QStringLiteral("Plasma 6.3"));

    // Multi-range Accept header with quality negotiation
    const QString multiHeader = QStringLiteral(
        "text/html; q=0.5, application/qt+vml; target=kde; q=0.8, text/qt+vml; target=omarchy; compositor=hyprland; theme=nord; q=0.95");
    const auto negotiated = ClientProfile::parseAcceptHeader(multiHeader);
    QVERIFY(negotiated.has_value());
    QCOMPARE(negotiated->target, TargetPlatform::Omarchy);
    QCOMPARE(negotiated->theme, OmarchyTheme::Nord);

    // Reject foreign dialects
    QVERIFY(!ClientProfile::parseAcceptHeader(u"text/swiftui+vml; target=macos").has_value());
    QVERIFY(!ClientProfile::parseAcceptHeader(u"text/html, application/json").has_value());
}

void FyreBridgeTests::testVssCommentStrippingPreservesUrlsAndBom() {
    const QString src = QString(QChar(0xFEFF))
        + QStringLiteral("/* top banner */\n"
                         "@font-face { font-family: \"Mono\"; src: url(https://cdn.example.com/font.woff2); /* keep // url */ }\n"
                         "Button/*no-space*/.primary { content: \"/* literal inside string */\"; padding: 4px/*sep*/8px; }");
    const QString stripped = LocalVssParser::stripCommentsAndBom(src);
    QVERIFY(!stripped.startsWith(QChar(0xFEFF)));
    QVERIFY(!stripped.contains(QStringLiteral("top banner")));
    QVERIFY(stripped.contains(QStringLiteral("https://cdn.example.com/font.woff2")));
    QVERIFY(stripped.contains(QStringLiteral("\"/* literal inside string */\"")));
    QVERIFY(stripped.contains(QStringLiteral("Button.primary")));
    QVERIFY(stripped.contains(QStringLiteral("4px 8px")));
}

void FyreBridgeTests::testVssImportResolutionCycleDepthAndUrlSanitization() {
    QHash<QString, VssFetchedStylesheet> sheets;
    sheets.insert(QStringLiteral("/styles/tokens.vss"), {QStringLiteral("text/qt+vss"), QStringLiteral(":root { --accent: #7aa2f7; }")});
    sheets.insert(QStringLiteral("/styles/a.vss"), {QStringLiteral("text/qt+vss"), QStringLiteral("@import url(\"b.vss\");\n.from-a { padding: 8; }")});
    sheets.insert(QStringLiteral("/styles/b.vss"), {QStringLiteral("text/qt+vss"), QStringLiteral("@import url(\"a.vss\");\n.from-b { padding: 4; }")});

    // Build a depth-10 chain to exceed max depth 8
    for (int i = 0; i <= 10; ++i) {
        const QString body = (i < 10)
            ? QStringLiteral("@import url(\"/chain/%1.vss\");\n.depth-%2 { padding: %2; }").arg(i + 1).arg(i)
            : QStringLiteral(".depth-10 { padding: 10; }");
        sheets.insert(QStringLiteral("/chain/%1.vss").arg(i), {QStringLiteral("text/qt+vss"), body});
    }

    const StylesheetFetcher fetcher = [&](const QString& url) -> std::optional<VssFetchedStylesheet> {
        const auto it = sheets.constFind(url);
        return (it == sheets.cend()) ? std::nullopt : std::optional<VssFetchedStylesheet>(it.value());
    };

    const QString entry = QStringLiteral(R"VSS(
        @import url("tokens.vss");
        @import url("a.vss");
        @import url("javascript:alert(1)");
        @import url("vbscript:msgbox(1)");
        @import url("file:///etc/passwd");
        @import url("java	script:evil()");
        @import url("/chain/0.vss");
    )VSS");

    const ParsedVssStylesheet parsed = LocalVssParser::parse(entry, QStringLiteral("/styles/app.vss"), fetcher);

    bool sawCycle = false;
    bool sawDepthLimit = false;
    int unsafeUrlCount = 0;
    for (const auto& d : parsed.diagnostics) {
        if (d.code == QLatin1StringView("VSS_IMPORT_CYCLE")) {
            sawCycle = true;
        } else if (d.code == QLatin1StringView("VSS_IMPORT_DEPTH_LIMIT")) {
            sawDepthLimit = true;
        } else if (d.code == QLatin1StringView("VSS_UNSAFE_URL")) {
            ++unsafeUrlCount;
        }
    }

    QVERIFY2(sawCycle, "Expected cycle detection diagnostic");
    QVERIFY2(sawDepthLimit, "Expected import depth limit diagnostic");
    QCOMPARE(unsafeUrlCount, 4);

    // Verify rules from tokens, a, b, and chain depths 0..7 were parsed, while depth 9/10 were stopped.
    bool hasDepth7 = false;
    bool hasDepth10 = false;
    for (const auto& r : parsed.rules) {
        if (r.selector.rawText == QLatin1StringView(".depth-7")) {
            hasDepth7 = true;
        }
        if (r.selector.rawText == QLatin1StringView(".depth-10")) {
            hasDepth10 = true;
        }
    }
    QVERIFY(hasDepth7);
    QVERIFY(!hasDepth10);
}

void FyreBridgeTests::testVssLayerCascadeOrdering() {
    const QString vml = QStringLiteral("<Button id=\"hero\" class=\"btn\"/>");
    const auto doc = VmlParser::parse(vml).document;
    QVERIFY(doc.has_value());

    const QString vss = QStringLiteral(R"VSS(
        @layer base, theme, override;

        @layer override {
            Button { background: override-bg; }
        }
        Button {
            background: unlayered-bg;
        }
        @layer base {
            Button#hero.btn { background: base-high-spec-bg; }
        }
        @layer theme {
            .btn { background: theme-bg; }
        }
    )VSS");

    const LocalVssEngine engine;
    const ParsedVssStylesheet parsed = LocalVssParser::parse(vss);
    const VssEngineResult res = engine.evaluate(doc->root, parsed, ClientProfile::omarchyDefault());
    const QStringList mods = res.resolvedModifiersByNode.value(doc->root.id);

    // Cascade order: base < theme < override < unlayered!
    const QStringList expected = {
        QStringLiteral("background: base-high-spec-bg"),
        QStringLiteral("background: theme-bg"),
        QStringLiteral("background: override-bg"),
        QStringLiteral("background: unlayered-bg"),
    };
    QCOMPARE(mods, expected);
}

void FyreBridgeTests::testVssMediaQueriesFullMatrix() {
    ClientProfile omarchy = ClientProfile::omarchyDefault();
    omarchy.width = 1440;
    omarchy.height = 900;
    omarchy.theme = OmarchyTheme::TokyoNight;
    omarchy.tiling = true;
    omarchy.reducedMotion = false;

    QVERIFY(LocalVssParser::evaluateMediaQuery(u"(target: omarchy) and (compositor: hyprland)", omarchy));
    QVERIFY(LocalVssParser::evaluateMediaQuery(u"(color-scheme: dark) and (theme: tokyo-night)", omarchy));
    QVERIFY(LocalVssParser::evaluateMediaQuery(u"(tiling: true) and (min-width: 1200px) and (max-width: 1600px)", omarchy));
    QVERIFY(LocalVssParser::evaluateMediaQuery(u"(min-height: 800px) and (max-height: 1000px)", omarchy));
    QVERIFY(LocalVssParser::evaluateMediaQuery(u"(prefers-reduced-motion: no-preference)", omarchy));
    QVERIFY(LocalVssParser::evaluateMediaQuery(u"not (color-scheme: light)", omarchy));
    QVERIFY(LocalVssParser::evaluateMediaQuery(u"(target: macos), (target: omarchy)", omarchy));
    QVERIFY(LocalVssParser::evaluateMediaQuery(u"(1000px <= width <= 1600px)", omarchy));

    QVERIFY(!LocalVssParser::evaluateMediaQuery(u"(target: kde)", omarchy));
    QVERIFY(!LocalVssParser::evaluateMediaQuery(u"(prefers-reduced-motion: reduce)", omarchy));
    QVERIFY(!LocalVssParser::evaluateMediaQuery(u"(max-width: 1024px)", omarchy));
    QVERIFY(!LocalVssParser::evaluateMediaQuery(u"not (target: omarchy)", omarchy));

    omarchy.reducedMotion = true;
    QVERIFY(LocalVssParser::evaluateMediaQuery(u"(prefers-reduced-motion: reduce)", omarchy));
    QVERIFY(LocalVssParser::evaluateMediaQuery(u"(prefers-reduced-motion)", omarchy));
}

void FyreBridgeTests::testVssSupportsQueriesAndMemoization() {
    DialectCapabilities caps = DialectCapabilities::qtDefault();
    QCOMPARE(caps.cacheHits(), quint64(0));
    QCOMPARE(caps.cacheMisses(), quint64(0));

    QVERIFY(caps.evaluateSupports(u"(corner-radius: 12px) and (elevation: 4)"));
    QCOMPARE(caps.cacheMisses(), quint64(1));
    QCOMPARE(caps.cacheHits(), quint64(0));

    // Repeating identical query hits memoization cache
    QVERIFY(caps.evaluateSupports(u"(corner-radius: 12px) and (elevation: 4)"));
    QCOMPARE(caps.cacheMisses(), quint64(1));
    QCOMPARE(caps.cacheHits(), quint64(1));

    // Ghost / unimplemented modifiers must honestly report unsupported
    QVERIFY(!caps.evaluateSupports(u"(backdrop-blur: 16px)"));
    QVERIFY(!caps.evaluateSupports(u"(hyprland-blur: true)"));
    QVERIFY(!caps.evaluateSupports(u"feature(hyprland-blur)"));
    QVERIFY(!caps.evaluateSupports(u"modifier(blur)"));

    QVERIFY(caps.evaluateSupports(u"not (nonexistent-prop: 123)"));
    QVERIFY(caps.evaluateSupports(u"selector(Button:focus) or (nonexistent: 1)"));
    QVERIFY(!caps.evaluateSupports(u"selector(Button:bogus-pseudo)"));
    QVERIFY(caps.evaluateSupports(u"feature(wayland-layer-shell) and modifier(padding)"));
    QVERIFY(!caps.evaluateSupports(u"feature(hologram-projection)"));

    // Registering a new capability invalidates the memoization cache
    caps.registerFeature(QStringLiteral("hologram-projection"));
    QCOMPARE(caps.cacheSize(), qsizetype(0));
    QVERIFY(caps.evaluateSupports(u"feature(hologram-projection)"));
}

void FyreBridgeTests::testVssFontFaceExtractionAndSecurity() {
    const QString vss = QStringLiteral(R"VSS(
        @font-face {
            font-family: "Inter";
            src: url("https://fonts.example.com/Inter-Regular.woff2") format("woff2");
            font-weight: 400;
            font-style: normal;
            font-display: swap;
        }
        @media (target: omarchy) {
            @font-face {
                font-family: "JetBrains Mono";
                src: url("/fonts/JetBrainsMono.ttf");
                font-weight: 500;
                font-style: normal;
                font-display: block;
            }
        }
        @font-face {
            font-family: "EvilFont";
            src: url("file:///etc/shadow");
        }
    )VSS");

    const auto doc = VmlParser::parse(u"<ColumnLayout/>").document;
    QVERIFY(doc.has_value());

    const LocalVssEngine engine;
    const ParsedVssStylesheet parsed = LocalVssParser::parse(vss);

    // Omarchy profile sees both Inter and JetBrains Mono, but NOT EvilFont
    const VssEngineResult omarchyRes = engine.evaluate(doc->root, parsed, ClientProfile::omarchyDefault());
    QCOMPARE(omarchyRes.activeFontFaces.size(), 2);
    QCOMPARE(omarchyRes.activeFontFaces[0].family, QStringLiteral("Inter"));
    QCOMPARE(omarchyRes.activeFontFaces[0].src, QStringLiteral("https://fonts.example.com/Inter-Regular.woff2"));
    QCOMPARE(omarchyRes.activeFontFaces[1].family, QStringLiteral("JetBrains Mono"));
    QCOMPARE(omarchyRes.activeFontFaces[1].src, QStringLiteral("/fonts/JetBrainsMono.ttf"));

    // macOS profile sees only Inter
    const VssEngineResult macRes = engine.evaluate(doc->root, parsed, ClientProfile::macosDefault());
    QCOMPARE(macRes.activeFontFaces.size(), 1);
    QCOMPARE(macRes.activeFontFaces[0].family, QStringLiteral("Inter"));

    bool sawUnsafe = false;
    for (const auto& d : parsed.diagnostics) {
        if (d.code == QLatin1StringView("VSS_UNSAFE_URL")) {
            sawUnsafe = true;
        }
    }
    QVERIFY(sawUnsafe);
}

void FyreBridgeTests::testVssCssNestingAndDepthLimit() {
    const QString vml = QStringLiteral(R"VML(
<ColumnLayout class="card">
  <Button id="b1" class="action primary">
    <Label id="l1" text="Go"/>
  </Button>
</ColumnLayout>)VML");
    const auto doc = VmlParser::parse(vml).document;
    QVERIFY(doc.has_value());

    const QString vss = QStringLiteral(R"VSS(
        .card {
            padding: 16;
            .action {
                padding: 8;
                &.primary {
                    background: #7aa2f7;
                }
                &:hover {
                    opacity: 0.9;
                }
                & > Label {
                    foreground: #ffffff;
                }
                @media (tiling: true) {
                    corner-radius: 4;
                }
            }
        }
    )VSS");

    const NodeId btnId = doc->root.children[0].id;
    const NodeId lblId = doc->root.children[0].children[0].id;

    VssEvalState state;
    state.hoveredNodeIds.insert(btnId);

    const LocalVssEngine engine;
    const VssEngineResult res = engine.evaluate(doc->root, LocalVssParser::parse(vss), ClientProfile::omarchyDefault(), state);

    const QStringList btnMods = res.resolvedModifiersByNode.value(btnId);
    QVERIFY(btnMods.contains(QStringLiteral("padding: 8")));
    QVERIFY(btnMods.contains(QStringLiteral("background: #7aa2f7")));
    QVERIFY(btnMods.contains(QStringLiteral("opacity: 0.9")));
    QVERIFY(btnMods.contains(QStringLiteral("corner-radius: 4")));

    const QStringList lblMods = res.resolvedModifiersByNode.value(lblId);
    QCOMPARE(lblMods, QStringList{QStringLiteral("foreground: #ffffff")});

    // Verify nesting depth limit (64)
    QString deepVss;
    for (int i = 0; i < 70; ++i) {
        deepVss.append(QStringLiteral(".n%1 { ").arg(i));
    }
    deepVss.append(QStringLiteral("padding: 1; "));
    for (int i = 0; i < 70; ++i) {
        deepVss.append(QStringLiteral("} "));
    }
    const ParsedVssStylesheet deepParsed = LocalVssParser::parse(deepVss);
    bool sawDepthLimit = false;
    for (const auto& d : deepParsed.diagnostics) {
        if (d.code == QLatin1StringView("VSS_NESTING_DEPTH_LIMIT")) {
            sawDepthLimit = true;
        }
    }
    QVERIFY2(sawDepthLimit, "Expected VSS_NESTING_DEPTH_LIMIT when nesting exceeds 64");
}

void FyreBridgeTests::testVssCaseSensitiveSelectorsCombinatorsAndPseudos() {
    const QString vml = QStringLiteral(R"VML(
<ColumnLayout id="root" data-role="container-main">
  <Button id="b1" class="Item" data-url="https://fyre.dev/docs" disabled="true"/>
  <button id="b2" class="item"/>
  <CheckBox id="c1" class="Item" checked="true"/>
  <Label id="l1" data-tag="alpha-beta-gamma"/>
</ColumnLayout>)VML");

    const auto doc = VmlParser::parse(vml).document;
    QVERIFY(doc.has_value());

    const QString vss = QStringLiteral(R"VSS(
        :root { padding: root-pad; }
        Button { kind: upper-button; }
        button { kind: lower-button; }
        .Item { cls: upper-item; }
        [data-url^="https://"] { proto: https; }
        [data-url$="/docs"] { route: docs; }
        [data-tag*="beta"] { tag: has-beta; }
        Button:disabled { state: is-disabled; }
        CheckBox:checked { state: is-checked; }
        ColumnLayout > Button:first-child { pos: first; }
        ColumnLayout > Label:last-child { pos: last; }
        ColumnLayout > *:nth-child(2n+1) { stripe: odd; }
        Button + button { sib: adjacent; }
        Button ~ Label { sib: general; }
    )VSS");

    const LocalVssEngine engine;
    const VssEngineResult res = engine.evaluate(doc->root, LocalVssParser::parse(vss), ClientProfile::omarchyDefault());

    const NodeId rootId = doc->root.id;
    const NodeId b1Id = doc->root.children[0].id;
    const NodeId b2Id = doc->root.children[1].id;
    const NodeId c1Id = doc->root.children[2].id;
    const NodeId l1Id = doc->root.children[3].id;

    QVERIFY(res.resolvedModifiersByNode.value(rootId).contains(QStringLiteral("padding: root-pad")));

    const QStringList b1 = res.resolvedModifiersByNode.value(b1Id);
    QVERIFY(b1.contains(QStringLiteral("kind: upper-button")));
    QVERIFY(!b1.contains(QStringLiteral("kind: lower-button")));
    QVERIFY(b1.contains(QStringLiteral("cls: upper-item")));
    QVERIFY(b1.contains(QStringLiteral("proto: https")));
    QVERIFY(b1.contains(QStringLiteral("route: docs")));
    QVERIFY(b1.contains(QStringLiteral("state: is-disabled")));
    QVERIFY(b1.contains(QStringLiteral("pos: first")));
    QVERIFY(b1.contains(QStringLiteral("stripe: odd")));

    const QStringList b2 = res.resolvedModifiersByNode.value(b2Id);
    QVERIFY(b2.contains(QStringLiteral("kind: lower-button")));
    QVERIFY(!b2.contains(QStringLiteral("kind: upper-button")));
    QVERIFY(!b2.contains(QStringLiteral("cls: upper-item")));
    QVERIFY(b2.contains(QStringLiteral("sib: adjacent")));
    QVERIFY(!b2.contains(QStringLiteral("stripe: odd")));

    const QStringList c1 = res.resolvedModifiersByNode.value(c1Id);
    QVERIFY(c1.contains(QStringLiteral("state: is-checked")));
    QVERIFY(c1.contains(QStringLiteral("stripe: odd")));

    const QStringList l1 = res.resolvedModifiersByNode.value(l1Id);
    QVERIFY(l1.contains(QStringLiteral("tag: has-beta")));
    QVERIFY(l1.contains(QStringLiteral("pos: last")));
    QVERIFY(l1.contains(QStringLiteral("sib: general")));
}

void FyreBridgeTests::testVssCascadeSpecificityAndSourceOrder() {
    const auto doc = VmlParser::parse(u"<Button id=\"go\" class=\"primary\"/>").document;
    QVERIFY(doc.has_value());

    const QString vss = QStringLiteral(R"VSS(
        #go { step: id-rule; }
        .primary { step: class-rule; }
        Button { step: type-rule-1; }
        * { step: univ-rule; }
        Button { step: type-rule-2; }
    )VSS");

    const LocalVssEngine engine;
    const VssEngineResult res = engine.evaluate(doc->root, LocalVssParser::parse(vss), ClientProfile::omarchyDefault());
    const QStringList expected = {
        QStringLiteral("step: univ-rule"),
        QStringLiteral("step: type-rule-1"),
        QStringLiteral("step: type-rule-2"),
        QStringLiteral("step: class-rule"),
        QStringLiteral("step: id-rule"),
    };
    QCOMPARE(res.resolvedModifiersByNode.value(doc->root.id), expected);
}

void FyreBridgeTests::testVssOrderedModifierResetStatement() {
    const auto doc = VmlParser::parse(u"<ColumnLayout><Button class=\"ghost\"/></ColumnLayout>").document;
    QVERIFY(doc.has_value());

    const QString vss = QStringLiteral(R"VSS(
        :root { --ghost-fg: #c0caf5; }
        Button {
            padding: 12;
            background: #24283b;
            shadow: md;
        }
        Button.ghost {
            reset;
            padding: 6;
            foreground: var(--ghost-fg);
        }
    )VSS");

    const NodeId btnId = doc->root.children[0].id;
    const LocalVssEngine engine;
    const VssEngineResult res = engine.evaluate(doc->root, LocalVssParser::parse(vss), ClientProfile::omarchyDefault());

    const QStringList expected = {
        QStringLiteral("padding: 6"),
        QStringLiteral("foreground: #c0caf5"),
    };
    QCOMPARE(res.resolvedModifiersByNode.value(btnId), expected);
}

void FyreBridgeTests::testVssCustomPropertiesInheritanceAndFallbacks() {
    const auto doc = VmlParser::parse(u"<ColumnLayout><RowLayout class=\"panel\"><Label/></RowLayout></ColumnLayout>").document;
    QVERIFY(doc.has_value());

    const QString vss = QStringLiteral(R"VSS(
        :root {
            --surface: #1a1b26;
            --accent: #7aa2f7;
        }
        .panel {
            --accent: #bb9af7;
        }
        Label {
            background: var(--surface);
            foreground: var(--accent);
            border: var(--undefined-token, var(--also-missing, 1px solid #414868));
        }
    )VSS");

    const NodeId lblId = doc->root.children[0].children[0].id;
    const LocalVssEngine engine;
    const VssEngineResult res = engine.evaluate(doc->root, LocalVssParser::parse(vss), ClientProfile::omarchyDefault());
    const QStringList expected = {
        QStringLiteral("background: #1a1b26"),
        QStringLiteral("foreground: #bb9af7"),
        QStringLiteral("border: 1px solid #414868"),
    };
    QCOMPARE(res.resolvedModifiersByNode.value(lblId), expected);
}

void FyreBridgeTests::testVssVarBillionLaughsAndCycleDosGuard() {
    const auto doc = VmlParser::parse(u"<ColumnLayout><Label class=\"boom\"/><Label class=\"cycle\"/></ColumnLayout>").document;
    QVERIFY(doc.has_value());

    const QString vss = QStringLiteral(R"VSS(
        :root {
            --v0: AAAAAAAAAAAAAAAA;
            --v1: var(--v0) var(--v0) var(--v0) var(--v0) var(--v0) var(--v0) var(--v0) var(--v0);
            --v2: var(--v1) var(--v1) var(--v1) var(--v1) var(--v1) var(--v1) var(--v1) var(--v1);
            --v3: var(--v2) var(--v2) var(--v2) var(--v2) var(--v2) var(--v2) var(--v2) var(--v2);
            --v4: var(--v3) var(--v3) var(--v3) var(--v3) var(--v3) var(--v3) var(--v3) var(--v3);
            --v5: var(--v4) var(--v4) var(--v4) var(--v4) var(--v4) var(--v4) var(--v4) var(--v4);
            --a: var(--b);
            --b: var(--a);
        }
        .boom {
            content: var(--v5);
        }
        .cycle {
            foreground: var(--a, #ff5555);
        }
    )VSS");

    const LocalVssEngine engine;
    const VssEngineResult res = engine.evaluate(doc->root, LocalVssParser::parse(vss), ClientProfile::omarchyDefault());

    const NodeId boomId = doc->root.children[0].id;
    const NodeId cycleId = doc->root.children[1].id;

    // Must remain strictly bounded under kMaxVarExpansionBytes
    for (const QString& mod : res.resolvedModifiersByNode.value(boomId)) {
        QVERIFY(mod.size() <= LocalVssEngine::kMaxVarExpansionBytes);
    }

    // Cycle should emit diagnostic and safely fall back
    bool sawSizeLimit = false;
    bool sawCycle = false;
    for (const auto& d : res.diagnostics) {
        if (d.code == QLatin1StringView("VSS_VAR_SIZE_LIMIT")) {
            sawSizeLimit = true;
        } else if (d.code == QLatin1StringView("VSS_VAR_CYCLE")) {
            sawCycle = true;
        }
    }
    QVERIFY2(sawSizeLimit, "Expected VSS_VAR_SIZE_LIMIT diagnostic for billion-laughs payload");
    QVERIFY2(sawCycle, "Expected VSS_VAR_CYCLE diagnostic for cyclic custom properties");
    QCOMPARE(res.resolvedModifiersByNode.value(cycleId), QStringList{QStringLiteral("foreground: #ff5555")});
}

void FyreBridgeTests::testVssAttrFunctionSubstitution() {
    const auto doc = VmlParser::parse(u"<ColumnLayout><Button data-bg=\"#2ac3de\" data-radius=\"10\"/></ColumnLayout>").document;
    QVERIFY(doc.has_value());

    const QString vss = QStringLiteral(R"VSS(
        :root { --default-fg: #c0caf5; }
        Button {
            background: attr(data-bg, #000000);
            corner-radius: attr(data-radius, 4);
            foreground: attr(data-missing-fg, var(--default-fg));
        }
    )VSS");

    const NodeId btnId = doc->root.children[0].id;
    const LocalVssEngine engine;
    const VssEngineResult res = engine.evaluate(doc->root, LocalVssParser::parse(vss), ClientProfile::omarchyDefault());

    const QStringList expected = {
        QStringLiteral("background: #2ac3de"),
        QStringLiteral("corner-radius: 10"),
        QStringLiteral("foreground: #c0caf5"),
    };
    QCOMPARE(res.resolvedModifiersByNode.value(btnId), expected);
}

void FyreBridgeTests::testVssInlineStyleFolding() {
    const QString vml = QStringLiteral(R"VML(
<ColumnLayout>
  <Button id="dot" style=".padding(14).background(#1a1b26).opacity(0.75)"/>
  <Button id="semi" style="--local-fg: #9ece6a; reset; foreground: var(--local-fg); padding: 4;"/>
</ColumnLayout>)VML");

    const auto doc = VmlParser::parse(vml).document;
    QVERIFY(doc.has_value());

    const QString vss = QStringLiteral(R"VSS(
        #dot, #semi {
            padding: 99;
            background: #ff0000;
        }
    )VSS");

    const NodeId dotId = doc->root.children[0].id;
    const NodeId semiId = doc->root.children[1].id;

    const LocalVssEngine engine;
    const VssEngineResult res = engine.evaluate(doc->root, LocalVssParser::parse(vss), ClientProfile::omarchyDefault());

    const QStringList dotMods = res.resolvedModifiersByNode.value(dotId);
    QCOMPARE(dotMods, QStringList({
        QStringLiteral("padding: 99"),
        QStringLiteral("background: #ff0000"),
        QStringLiteral("padding(14)"),
        QStringLiteral("background(#1a1b26)"),
        QStringLiteral("opacity(0.75)"),
    }));

    // Inline reset clears stylesheet rules and applies inline custom prop
    const QStringList semiMods = res.resolvedModifiersByNode.value(semiId);
    QCOMPARE(semiMods, QStringList({
        QStringLiteral("foreground: #9ece6a"),
        QStringLiteral("padding: 4"),
    }));
}

void FyreBridgeTests::testVssDialectMismatchSkipping() {
    const auto doc = VmlParser::parse(u"<Button/>").document;
    QVERIFY(doc.has_value());

    const QVector<VssStylesheetInput> inputs = {
        {QStringLiteral("/swiftui.vss"), QStringLiteral("text/swiftui+vss"), {}, QStringLiteral("Button { from: swiftui; }")},
        {QStringLiteral("/compose.vss"), QStringLiteral("application/compose+vss"), {}, QStringLiteral("Button { from: compose; }")},
        {QStringLiteral("/generic.vss"), QStringLiteral("text/vss"), {}, QStringLiteral("Button { from: generic; }")},
        {QStringLiteral("/qt-legacy.vss"), QStringLiteral("application/qt+vss"), {}, QStringLiteral("Button { from: qt-legacy; }")},
        {QStringLiteral("/qt-modern.vss"), QStringLiteral("text/qt+vss; charset=utf-8"), {}, QStringLiteral("Button { from: qt-modern; }")},
    };

    const LocalVssEngine engine;
    const VssEngineResult res = engine.evaluateSources(doc->root, inputs, ClientProfile::omarchyDefault());

    const QStringList mods = res.resolvedModifiersByNode.value(doc->root.id);
    QCOMPARE(mods, QStringList({
        QStringLiteral("from: generic"),
        QStringLiteral("from: qt-legacy"),
        QStringLiteral("from: qt-modern"),
    }));

    int mismatchInfos = 0;
    for (const auto& d : res.diagnostics) {
        if (d.code == QLatin1StringView("VSS_DIALECT_MISMATCH") && d.severity == DiagnosticSeverity::Info) {
            ++mismatchInfos;
        }
    }
    QCOMPARE(mismatchInfos, 2);
}

void FyreBridgeTests::testVssStyleTableInterningDeduplication() {
    const auto doc = VmlParser::parse(u"<ColumnLayout><Button id=\"a\"/><Button id=\"b\"/><Button id=\"c\"/></ColumnLayout>").document;
    QVERIFY(doc.has_value());

    const QString vss = QStringLiteral("Button { padding: 10; corner-radius: 6; }");
    const LocalVssEngine engine;
    const VssEngineResult res = engine.evaluate(doc->root, LocalVssParser::parse(vss), ClientProfile::omarchyDefault());

    // 3 identical buttons must intern only 2 unique style strings total!
    QCOMPARE(res.styleTable.size(), 2);
    QCOMPARE(res.styleOps.size(), 3);
    for (const RenderOp& op : res.styleOps) {
        QVERIFY(op.is<SetInternedStylesOp>());
        QCOMPARE(op.as<SetInternedStylesOp>().styleIds, QVector<quint32>({0, 1}));
    }
}

void FyreBridgeTests::testLifecycleTemplateStoreFourTierCascade() {
    LifecycleTemplateStore store;

    // Tier 4: Built-in default
    const LifecycleTemplate builtIn = store.resolve(LifecycleTemplateKind::Disconnected);
    QCOMPARE(builtIn.sourceTier, LifecycleTemplateTier::BuiltIn);
    QCOMPARE(builtIn.effectivePresentation(), LifecyclePresentation::Overlay);
    QVERIFY(!builtIn.vmlMarkup.isEmpty());

    // Tier 3: App-bundled overrides Built-in
    LifecycleTemplate appTmpl;
    appTmpl.kind = LifecycleTemplateKind::Disconnected;
    appTmpl.presentation = LifecyclePresentation::Replace;
    appTmpl.vmlMarkup = QStringLiteral("<Label text=\"App Offline\"/>");
    store.setAppBundledTemplate(appTmpl);
    QCOMPARE(store.resolve(LifecycleTemplateKind::Disconnected).sourceTier, LifecycleTemplateTier::AppBundled);
    QCOMPARE(store.resolve(LifecycleTemplateKind::Disconnected).vmlMarkup, QStringLiteral("<Label text=\"App Offline\"/>"));

    // Tier 1 + 2: Live <head> overrides App-bundled and persists
    LifecycleTemplate liveTmpl;
    liveTmpl.kind = LifecycleTemplateKind::Disconnected;
    liveTmpl.presentation = LifecyclePresentation::Overlay;
    liveTmpl.vmlMarkup = QStringLiteral("<Label text=\"Live Offline\"/>");
    store.updateFromHead({liveTmpl}, true);
    QCOMPARE(store.resolve(LifecycleTemplateKind::Disconnected).sourceTier, LifecycleTemplateTier::LiveHead);

    // Clearing Live <head> falls back to Tier 2: Persisted <head>
    store.clearLiveTemplates();
    const LifecycleTemplate persisted = store.resolve(LifecycleTemplateKind::Disconnected);
    QCOMPARE(persisted.sourceTier, LifecycleTemplateTier::PersistedHead);
    QCOMPARE(persisted.vmlMarkup, QStringLiteral("<Label text=\"Live Offline\"/>"));

    // Clearing Persisted falls back to Tier 3: App-Bundled
    store.clearPersistedTemplates();
    QCOMPARE(store.resolve(LifecycleTemplateKind::Disconnected).sourceTier, LifecycleTemplateTier::AppBundled);

    // Clearing App-Bundled falls back to Tier 4: Built-in
    store.clearAppBundledTemplates();
    QCOMPARE(store.resolve(LifecycleTemplateKind::Disconnected).sourceTier, LifecycleTemplateTier::BuiltIn);

    // Built-in Error and NotFound default to Replace presentation
    QCOMPARE(store.resolve(LifecycleTemplateKind::Error).effectivePresentation(), LifecyclePresentation::Replace);
    QCOMPARE(store.resolve(LifecycleTemplateKind::NotFound).effectivePresentation(), LifecyclePresentation::Replace);
}

void FyreBridgeTests::testMockHostNavigationAndProfileNegotiation() {
    LocalVmlMockHost host(ClientProfile::omarchyDefault());
    host.registerStylesheet(
        QStringLiteral("/styles/tokens.vss"),
        QStringLiteral("text/qt+vss"),
        QStringLiteral(":root { --bg: #1a1b26; }"));
    host.registerStylesheet(
        QStringLiteral("/styles/app.vss"),
        QStringLiteral("text/qt+vss"),
        QStringLiteral("@import url(\"/styles/tokens.vss\");\nButton { background: var(--bg); }"));
    host.registerStylesheet(
        QStringLiteral("/styles/swift.vss"),
        QStringLiteral("text/swiftui+vss"),
        QStringLiteral("Button { background: #ff00ff; }"));

    QString seenTarget;
    host.registerRoute(QStringLiteral("/"), [&](const ClientProfile& profile) {
        seenTarget = toWireString(profile.target);
        return MockRouteResponse::ok(QStringLiteral(R"VML(<!doctype qt+vml>
<vml>
  <head>
    <title>Home</title>
    <link rel="stylesheet" type="text/qt+vss" href="/styles/app.vss"/>
    <link rel="stylesheet" type="text/swiftui+vss" href="/styles/swift.vss"/>
  </head>
  <body>
    <ColumnLayout id="home">
      <Button id="btn" text="Go"/>
    </ColumnLayout>
  </body>
</vml>)VML"));
    });

    QVector<NavigationEvent> navEvents;
    host.addNavigationListener([&](const NavigationEvent& ev) { navEvents.append(ev); });
    QSignalSpy commitSpy(&host, &LocalVmlMockHost::commitReady);

    const TabId tab = host.createTab(QStringLiteral("/"));
    QCOMPARE(seenTarget, QStringLiteral("omarchy"));
    QCOMPARE(commitSpy.count(), 1);
    QCOMPARE(navEvents.size(), 2);
    QCOMPARE(navEvents[0].kind, NavigationEventKind::Started);
    QCOMPARE(navEvents[1].kind, NavigationEventKind::Committed);
    QCOMPARE(navEvents[1].statusCode, 200);
    QVERIFY(!navEvents[1].fromCache);

    const auto commit = host.lastCommit(tab);
    QVERIFY(commit.has_value());
    QCOMPARE(commit->title, QStringLiteral("Home"));
    QCOMPARE(commit->styleTable, QStringList{QStringLiteral("background: #1a1b26")});
}

void FyreBridgeTests::testMockHostOfflinePwaCacheHitAndMiss() {
    LocalVmlMockHost host(ClientProfile::omarchyDefault());
    host.registerStaticRoute(
        QStringLiteral("/dashboard"),
        QStringLiteral(R"VML(<!doctype qt+vml>
<vml>
  <head>
    <template name="disconnected" presentation="replace">
      <Label text="Persisted Offline Screen"/>
    </template>
  </head>
  <body><Label text="Dashboard Live"/></body>
</vml>)VML"));
    host.registerStaticRoute(
        QStringLiteral("/settings"),
        QStringLiteral("<!doctype qt+vml><vml><body><Label text=\"Settings Live\"/></body></vml>"));

    // Visit /dashboard online -> auto-cached and persists <template name="disconnected">
    const TabId tab = host.createTab(QStringLiteral("/dashboard"));
    QVERIFY(host.isRouteCached(QStringLiteral("/dashboard")));

    // Explicitly pre-cache /manual
    host.markCachedRoute(
        QStringLiteral("/manual"),
        QStringLiteral("<!doctype qt+vml><vml><body><Label text=\"Manual Cached\"/></body></vml>"));

    // Visit /settings online (no disconnected template in head -> clears live tier, keeps persisted tier!)
    QVERIFY(host.navigate(tab, QStringLiteral("/settings")));

    // Go offline
    host.setSimulatedOffline(true);
    QCOMPARE(host.connectionState(), ConnectionState::Disconnected);

    QVector<NavigationEvent> navs;
    host.addNavigationListener([&](const NavigationEvent& ev) { navs.append(ev); });

    // Cache hit on /manual
    QVERIFY(host.navigate(tab, QStringLiteral("/manual")));
    QCOMPARE(navs.last().kind, NavigationEventKind::Committed);
    QVERIFY(navs.last().fromCache);
    QCOMPARE(host.nodeSnapshot(tab)->children[0].attribute(u"text"), std::optional<QString>(QStringLiteral("Manual Cached")));

    // Cache miss on /uncached -> resolves PersistedHead Disconnected template!
    QVERIFY(!host.navigate(tab, QStringLiteral("/uncached")));
    QCOMPARE(navs.last().kind, NavigationEventKind::Failed);
    const auto tmpl = host.lastLifecycleTemplate(tab);
    QVERIFY(tmpl.has_value());
    QCOMPARE(tmpl->kind, LifecycleTemplateKind::Disconnected);
    QCOMPARE(tmpl->sourceTier, LifecycleTemplateTier::PersistedHead);
    QCOMPARE(host.nodeSnapshot(tab)->attribute(u"text"), std::optional<QString>(QStringLiteral("Persisted Offline Screen")));
}

void FyreBridgeTests::testMockHostSimulatedHttp503And404() {
    LocalVmlMockHost host(ClientProfile::omarchyDefault());
    host.registerStaticRoute(QStringLiteral("/ok"), QStringLiteral("<Label text=\"OK\"/>"));
    host.setSimulatedStatusOverride(QStringLiteral("/ok"), 503);

    const TabId tab = host.createTab();

    // 503 Service Unavailable -> Error lifecycle template
    QVERIFY(!host.navigate(tab, QStringLiteral("/ok")));
    QCOMPARE(host.connectionState(), ConnectionState::Error);
    QVERIFY(host.lastLifecycleTemplate(tab).has_value());
    QCOMPARE(host.lastLifecycleTemplate(tab)->kind, LifecycleTemplateKind::Error);

    // 404 unregistered route -> NotFound lifecycle template
    QVERIFY(!host.navigate(tab, QStringLiteral("/does-not-exist")));
    QVERIFY(host.lastLifecycleTemplate(tab).has_value());
    QCOMPARE(host.lastLifecycleTemplate(tab)->kind, LifecycleTemplateKind::NotFound);

    // Clear override -> 200 OK recovers
    host.clearSimulatedStatusOverride(QStringLiteral("/ok"));
    QVERIFY(host.navigate(tab, QStringLiteral("/ok")));
    QCOMPARE(host.connectionState(), ConnectionState::Connected);
}

void FyreBridgeTests::testMockHostHistoryStackBackForwardReloadPopToRoot() {
    LocalVmlMockHost host(ClientProfile::omarchyDefault());
    host.registerStaticRoute(QStringLiteral("/a"), QStringLiteral("<Label text=\"A\"/>"));
    host.registerStaticRoute(QStringLiteral("/b"), QStringLiteral("<Label text=\"B\"/>"));
    host.registerStaticRoute(QStringLiteral("/c"), QStringLiteral("<Label text=\"C\"/>"));
    host.registerStaticRoute(QStringLiteral("/d"), QStringLiteral("<Label text=\"D\"/>"));

    const TabId tab = host.createTab(QStringLiteral("/a"));
    QVERIFY(host.navigate(tab, QStringLiteral("/b")));
    QVERIFY(host.navigate(tab, QStringLiteral("/c")));
    QCOMPARE(host.historyEntries(tab), QStringList({QStringLiteral("/a"), QStringLiteral("/b"), QStringLiteral("/c")}));
    QCOMPARE(host.historyIndex(tab), 2);
    QVERIFY(host.canGoBack(tab));
    QVERIFY(!host.canGoForward(tab));

    QVERIFY(host.goBack(tab));
    QCOMPARE(host.currentPath(tab), QStringLiteral("/b"));
    QVERIFY(host.canGoForward(tab));

    QVERIFY(host.goForward(tab));
    QCOMPARE(host.currentPath(tab), QStringLiteral("/c"));

    // Branching navigation truncates forward stack
    QVERIFY(host.goBack(tab));
    QVERIFY(host.navigate(tab, QStringLiteral("/d")));
    QCOMPARE(host.historyEntries(tab), QStringList({QStringLiteral("/a"), QStringLiteral("/b"), QStringLiteral("/d")}));
    QVERIFY(!host.canGoForward(tab));

    const quint64 revBeforeReload = host.lastCommit(tab)->revision;
    QVERIFY(host.reload(tab));
    QVERIFY(host.lastCommit(tab)->revision > revBeforeReload);
    QCOMPARE(host.currentPath(tab), QStringLiteral("/d"));

    // popToRoot returns to /a and clears stack
    QVERIFY(host.popToRoot(tab));
    QCOMPARE(host.currentPath(tab), QStringLiteral("/a"));
    QCOMPARE(host.historyEntries(tab), QStringList{QStringLiteral("/a")});
    QVERIFY(!host.canGoBack(tab));
    QVERIFY(!host.canGoForward(tab));
}

void FyreBridgeTests::testMockHostAtomicEmitOpsAndRollback() {
    LocalVmlMockHost host(ClientProfile::omarchyDefault());
    host.registerStaticRoute(
        QStringLiteral("/"),
        QStringLiteral(R"VML(<!doctype qt+vml>
<vml>
  <head>
    <style>
      .active { background: #7aa2f7; }
      .chip { padding: 4; }
    </style>
  </head>
  <body>
    <ColumnLayout id="container">
      <Button id="btn" class="idle"/>
    </ColumnLayout>
  </body>
</vml>)VML"));

    const TabId tab = host.createTab(QStringLiteral("/"));
    const SubtreeNode initial = *host.nodeSnapshot(tab);
    const NodeId containerId = initial.children[0].id;
    const NodeId btnId = initial.children[0].children[0].id;
    const quint64 initialRev = host.lastCommit(tab)->revision;

    int listenerCalls = 0;
    host.addCommitListener([&](const RenderCommit&) { ++listenerCalls; });

    // 1. Atomic rollback test: first op is valid, second op targets nonexistent node 9999
    const auto failed = host.emitOps(tab, {
        RenderOp::setAttribute(btnId, QStringLiteral("class"), QStringLiteral("active")),
        RenderOp::removeNode(9999),
    });
    QVERIFY(!failed.has_value());
    QCOMPARE(listenerCalls, 0);
    QCOMPARE(host.lastCommit(tab)->revision, initialRev);
    QCOMPARE(host.nodeSnapshot(tab)->findById(btnId)->attribute(u"class"), std::optional<QString>(QStringLiteral("idle")));

    // 2. Atomic multi-op batch succeeds & triggers incremental VSS styling
    SubtreeNode newChip;
    newChip.id = 500;
    newChip.kind = NodeKind::Element;
    newChip.tag = QStringLiteral("Label");
    newChip.attributes.insert(QStringLiteral("class"), QStringLiteral("chip"));

    const auto committed = host.emitOps(tab, {
        RenderOp::setAttribute(btnId, QStringLiteral("class"), QStringLiteral("active")),
        RenderOp::createNode(newChip),
        RenderOp::insertChild(containerId, newChip.id, -1),
    });
    QVERIFY(committed.has_value());
    QCOMPARE(listenerCalls, 1);
    QCOMPARE(committed->revision, initialRev + 1);
    QVERIFY(committed->styleTable.contains(QStringLiteral("background: #7aa2f7")));
    QVERIFY(committed->styleTable.contains(QStringLiteral("padding: 4")));
    QVERIFY(host.nodeSnapshot(tab)->findById(500) != nullptr);

    // 3. Removing .active class emits ClearStylesOp for btnId
    const auto cleared = host.emitOps(tab, {
        RenderOp::removeAttribute(btnId, QStringLiteral("class")),
    });
    QVERIFY(cleared.has_value());
    bool sawClearForBtn = false;
    for (const RenderOp& op : cleared->ops) {
        if (op.is<ClearStylesOp>() && op.as<ClearStylesOp>().nodeId == btnId) {
            sawClearForBtn = true;
        }
    }
    QVERIFY(sawClearForBtn);
}

void FyreBridgeTests::testMockHostFocusHoverActiveIncrementalRestyle() {
    LocalVmlMockHost host(ClientProfile::omarchyDefault());
    host.registerStaticRoute(
        QStringLiteral("/"),
        QStringLiteral(R"VML(<!doctype qt+vml>
<vml>
  <head>
    <style>
      TextField:focus { border-color: #7aa2f7; }
      TextField:hover { background: #24283b; }
    </style>
  </head>
  <body><TextField id="input"/></body>
</vml>)VML"));

    const TabId tab = host.createTab(QStringLiteral("/"));
    const NodeId inputId = host.nodeSnapshot(tab)->children[0].id;

    QVector<RenderCommit> commits;
    host.addCommitListener([&](const RenderCommit& c) { commits.append(c); });

    // Focus via InputEvent::focusChanged
    host.dispatchInputEvent(InputEvent::focusChanged(tab, inputId, true));
    QCOMPARE(commits.size(), 1);
    QCOMPARE(commits.last().styleTable, QStringList{QStringLiteral("border-color: #7aa2f7")});

    // Hover adds second modifier
    const auto hoverCommit = host.setHoveredNode(tab, inputId, true);
    QVERIFY(hoverCommit.has_value());
    QVERIFY(hoverCommit->styleTable.contains(QStringLiteral("border-color: #7aa2f7")));
    QVERIFY(hoverCommit->styleTable.contains(QStringLiteral("background: #24283b")));

    // Blur removes :focus modifier cleanly
    host.dispatchInputEvent(InputEvent::focusChanged(tab, inputId, false));
    QCOMPARE(commits.last().styleTable, QStringList{QStringLiteral("background: #24283b")});
}

void FyreBridgeTests::testMockHostSyncClientProfileMediaReeval() {
    LocalVmlMockHost host(ClientProfile::omarchyDefault());
    host.registerStaticRoute(
        QStringLiteral("/"),
        QStringLiteral(R"VML(<!doctype qt+vml>
<vml>
  <head>
    <style>
      @media (theme: tokyo-night) {
        ColumnLayout { background: #1a1b26; }
      }
      @media (theme: nord) {
        ColumnLayout { background: #2e3440; }
      }
      @media (max-width: 720px) {
        ColumnLayout { spacing: 4; }
      }
      @media (min-width: 1000px) {
        ColumnLayout { spacing: 16; }
      }
    </style>
  </head>
  <body><ColumnLayout id="shell"/></body>
</vml>)VML"));

    const TabId tab = host.createTab(QStringLiteral("/"));
    QCOMPARE(host.lastCommit(tab)->styleTable, QStringList({
        QStringLiteral("background: #1a1b26"),
        QStringLiteral("spacing: 16"),
    }));

    // Switch Omarchy theme to Nord and shrink window to 640px wide
    ClientProfile updated = host.clientProfile();
    updated.theme = OmarchyTheme::Nord;
    updated.width = 640;

    const QVector<RenderCommit> commits = host.syncClientProfile(updated);
    QCOMPARE(commits.size(), 1);
    QCOMPARE(commits[0].styleTable, QStringList({
        QStringLiteral("background: #2e3440"),
        QStringLiteral("spacing: 4"),
    }));

    // Syncing identical profile emits zero redundant commits
    QVERIFY(host.syncClientProfile(updated).isEmpty());
}

void FyreBridgeTests::testMockHostDialogBridgeAndInputEvents() {
    LocalVmlMockHost host(ClientProfile::omarchyDefault());
    const TabId tab = host.createTab();

    QVector<InputEvent> receivedInputs;
    host.setInputHandler([&](const InputEvent& ev) { receivedInputs.append(ev); });

    host.dispatchInputEvent(InputEvent::activate(tab, 10, QStringLiteral("clicked")));
    host.dispatchInputEvent(InputEvent::editControl(tab, 11, ControlState::fromText(QStringLiteral("hello"))));
    host.dispatchInputEvent(InputEvent::editControl(tab, 12, ControlState::fromBool(true)));
    host.dispatchInputEvent(InputEvent::editControl(tab, 13, ControlState::fromNumber(42.5)));
    host.dispatchInputEvent(InputEvent::editControl(tab, 14, ControlState::fromSelection({QStringLiteral("nord")}, 2)));
    host.dispatchInputEvent(InputEvent::customEvent(tab, 15, QStringLiteral("themeChanged"), {{QStringLiteral("theme"), QStringLiteral("nord")}}));

    QCOMPARE(receivedInputs.size(), 6);
    QCOMPARE(receivedInputs[1].controlState->textValue(), std::optional<QString>(QStringLiteral("hello")));
    QCOMPARE(receivedInputs[2].controlState->boolValue(), std::optional<bool>(true));
    QCOMPARE(receivedInputs[3].controlState->numberValue(), std::optional<double>(42.5));
    QCOMPARE(receivedInputs[4].controlState->selectionValue()->selectedIndex, 2);

    // Dialog bridge
    DialogRequest seenRequest;
    host.addDialogListener([&](const DialogRequest& req) { seenRequest = req; });

    bool perRequestCalled = false;
    bool globalResponseCalled = false;
    host.addDialogResponseListener([&](const DialogResponse& resp) {
        globalResponseCalled = resp.accepted && resp.inputText == QStringLiteral("My Workspace");
    });

    const quint64 reqId = host.requestDialog(
        tab,
        DialogKind::Prompt,
        QStringLiteral("Rename Workspace"),
        QStringLiteral("Enter workspace name:"),
        QStringLiteral("Main"),
        QStringLiteral("Save"),
        QStringLiteral("Cancel"),
        [&](const DialogResponse& resp) {
            perRequestCalled = resp.accepted && resp.inputText == QStringLiteral("My Workspace");
        });

    QCOMPARE(seenRequest.requestId, reqId);
    QCOMPARE(seenRequest.kind, DialogKind::Prompt);
    QCOMPARE(host.pendingDialogs(tab).size(), 1);

    DialogResponse response;
    response.requestId = reqId;
    response.accepted = true;
    response.inputText = QStringLiteral("My Workspace");
    QVERIFY(host.respondDialog(response));
    QVERIFY(perRequestCalled);
    QVERIFY(globalResponseCalled);
    QVERIFY(host.pendingDialogs(tab).isEmpty());

    // Duplicate response for already-resolved dialog returns false
    QVERIFY(!host.respondDialog(response));
}

void FyreBridgeTests::testExtendedAcceptHeaderParametersRoundTrip() {
    ClientProfile p = ClientProfile::omarchyDefault();
    p.input = QStringLiteral("mouse");
    p.orientation = QStringLiteral("landscape");
    p.contrast = QStringLiteral("high");
    p.dir = QStringLiteral("rtl");
    p.tz = QStringLiteral("America/New_York");
    p.calendar = QStringLiteral("gregory");
    p.measure = QStringLiteral("us");
    p.hourCycle = QStringLiteral("h12");

    const QString header = p.acceptHeader();
    QVERIFY(header.contains(QStringLiteral("text/qt+vml")));
    QVERIFY(header.contains(QStringLiteral("input=mouse")));
    QVERIFY(header.contains(QStringLiteral("orientation=landscape")));
    QVERIFY(header.contains(QStringLiteral("contrast=high")));
    QVERIFY(header.contains(QStringLiteral("dir=rtl")));
    QVERIFY(header.contains(QStringLiteral("tz=\"America/New_York\""))
            || header.contains(QStringLiteral("tz=America/New_York")));
    QVERIFY(header.contains(QStringLiteral("calendar=gregory")));
    QVERIFY(header.contains(QStringLiteral("measure=us")));
    QVERIFY(header.contains(QStringLiteral("hour-cycle=h12")));

    const auto parsed = ClientProfile::parseAcceptHeader(header);
    QVERIFY(parsed.has_value());
    QCOMPARE(parsed->input, QStringLiteral("mouse"));
    QCOMPARE(parsed->orientation, QStringLiteral("landscape"));
    QCOMPARE(parsed->contrast, QStringLiteral("high"));
    QCOMPARE(parsed->dir, QStringLiteral("rtl"));
    QCOMPARE(parsed->tz, QStringLiteral("America/New_York"));
    QCOMPARE(parsed->calendar, QStringLiteral("gregory"));
    QCOMPARE(parsed->measure, QStringLiteral("us"));
    QCOMPARE(parsed->hourCycle, QStringLiteral("h12"));
}

void FyreBridgeTests::testDialectManifestWireQueryAndJsonWithPascalLink() {
    LocalVmlMockHost host(ClientProfile::omarchyDefault());
    QVERIFY(host.start());

    DialectManifest manifest;
    manifest.dialect = QStringLiteral("qt");
    manifest.contentType = QStringLiteral("text/qt+vml");
    manifest.vssMediaType = QStringLiteral("text/qt+vss");

    ElementDefinitionSpec linkSpec;
    linkSpec.tagName = QStringLiteral("Link"); // PascalCase Link must be accepted (crane-mock 1179c88)!
    linkSpec.observedAttributes = {QStringLiteral("href"), QStringLiteral("text")};
    linkSpec.defaultAriaRole = QStringLiteral("link");
    linkSpec.dispatchedEvents = {QStringLiteral("click")};
    manifest.elements.append(linkSpec);

    ElementDefinitionSpec sliderSpec;
    sliderSpec.tagName = QStringLiteral("Slider");
    sliderSpec.observedAttributes = {QStringLiteral("value"), QStringLiteral("min"), QStringLiteral("max")};
    sliderSpec.formAssociated = true;
    sliderSpec.controlStateSchema = ControlStateSchema::Numeric;
    sliderSpec.defaultAriaRole = QStringLiteral("slider");
    manifest.elements.append(sliderSpec);

    manifest.modifiers = {QStringLiteral("padding"), QStringLiteral("background"), QStringLiteral("fill")};
    manifest.nativeFunctions = {QStringLiteral("qt.ping")};
    manifest.capabilityIds = {QStringLiteral("fyre.clipboard"), QStringLiteral("fyre.share")};

    QVERIFY(host.registerDialectManifest(manifest));

    const auto queried = host.queryDialectManifest();
    QVERIFY(queried.has_value());
    QCOMPARE(queried->dialect, QStringLiteral("qt"));
    QCOMPARE(queried->contentType, QStringLiteral("text/qt+vml"));
    QCOMPARE(queried->vssMediaType, QStringLiteral("text/qt+vss"));
    QCOMPARE(queried->elements.size(), 2);
    QCOMPARE(queried->elements[0].tagName, QStringLiteral("Link"));
    QCOMPARE(queried->elements[1].controlStateSchema, ControlStateSchema::Numeric);
    QVERIFY(queried->capabilityIds.contains(QStringLiteral("fyre.clipboard")));

    const QString json = host.dialectManifestToJson(*queried);
    QVERIFY(!json.isEmpty());
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
    QVERIFY(doc.isObject());
    QCOMPARE(doc.object().value(QStringLiteral("dialect")).toString(), QStringLiteral("qt"));
}

void FyreBridgeTests::testDevToolsStartStopAndQueryInfo() {
    LocalVmlMockHost host(ClientProfile::omarchyDefault());
    QVERIFY(host.start());

    DevToolsOptions opts;
    opts.enabled = true;
    opts.host = QStringLiteral("127.0.0.1");
    opts.port = 9229;
    opts.enableMcp = true;
    opts.mcpPort = 9230;

    const auto started = host.startDevTools(opts);
    QVERIFY(started.has_value());
    QVERIFY(started->active);
    QCOMPARE(started->port, static_cast<quint16>(9229));
    QVERIFY(!started->inspectorUrl.isEmpty());

    const auto queried = host.queryDevToolsInfo();
    QVERIFY(queried.has_value());
    QVERIFY(queried->active);
    QCOMPARE(queried->port, static_cast<quint16>(9229));

    host.stopDevTools();
    const auto afterStop = host.queryDevToolsInfo();
    QVERIFY(!afterStop.has_value() || !afterStop->active);
}

void FyreBridgeTests::testCapabilityAndNativeFunctionHooks() {
    LocalVmlMockHost host(ClientProfile::omarchyDefault());
    QVERIFY(host.start());

    host.registerCapabilityId(QStringLiteral("fyre.testCap"));
    QVERIFY(host.registeredCapabilityIds().contains(QStringLiteral("fyre.testCap")));

    host.setCapabilityHook([](const QString& capId, const QString& method, const QString& payload) {
        return QStringLiteral("{\"ok\":true,\"cap\":\"%1\",\"method\":\"%2\",\"echo\":%3}")
            .arg(capId, method, payload.isEmpty() ? QStringLiteral("{}") : payload);
    });

    const auto capRes = host.invokeCapability(
        QStringLiteral("fyre.testCap"),
        QStringLiteral("ping"),
        QStringLiteral("{\"v\":7}"));
    QVERIFY(capRes.has_value());
    QVERIFY(capRes->contains(QStringLiteral("\"cap\":\"fyre.testCap\"")));
    QVERIFY(capRes->contains(QStringLiteral("\"v\":7")));

    host.setNativeFunctionHook([](TabId tab, NodeId node, const QString& fn, const QString& arg) {
        return QStringLiteral("{\"tab\":%1,\"node\":%2,\"fn\":\"%3\",\"arg\":%4}")
            .arg(tab)
            .arg(node)
            .arg(fn, arg.isEmpty() ? QStringLiteral("null") : arg);
    });

    const TabId tab = host.createTab();
    const auto fnRes = host.invokeNativeFunction(tab, 42, QStringLiteral("qt.measure"), QStringLiteral("{\"unit\":\"px\"}"));
    QVERIFY(fnRes.has_value());
    QVERIFY(fnRes->contains(QStringLiteral("\"node\":42")));
    QVERIFY(fnRes->contains(QStringLiteral("\"fn\":\"qt.measure\"")));
}

void FyreBridgeTests::testProgrammaticMockHostFullLifecycleAndAllRenderOps() {
    ProgrammaticMockHost host(ClientProfile::omarchyDefault());
    QVERIFY(host.start());
    QVERIFY(host.isStarted());
    QVERIFY(!host.isShutdown());

    const TabId tab = host.createTab(QStringLiteral("/home"));
    QVERIFY(host.hasTab(tab));

    QVector<RenderCommit> commits;
    host.addCommitListener([&](const RenderCommit& c) { commits.append(c); });

    SubtreeNode root;
    root.id = 1;
    root.kind = NodeKind::Element;
    root.tag = QStringLiteral("ColumnLayout");

    SubtreeNode input;
    input.id = 2;
    input.kind = NodeKind::Element;
    input.tag = QStringLiteral("TextField");
    root.children.append(input);

    const auto c1 = host.emitOps(tab, {
        RenderOp::replaceRoot(root),
        RenderOp::setControlState(2, ControlState::fromText(QStringLiteral("initial"))),
        RenderOp::setFocus(2),
        RenderOp::setInteractionStates(2, InteractionStateBits::kHover | InteractionStateBits::kFocus),
        RenderOp::scrollTo(1, 0.0, 120.0, true),
        RenderOp::scrollIntoView(2, ScrollAnchor::Center, false),
        RenderOp::setResolvedStyles(2, QStringList{QStringLiteral("padding(8)")}),
    });
    QVERIFY(c1.has_value());
    QCOMPARE(c1->ops.size(), 7);

    // Multi-step goHistory(delta)
    QVERIFY(host.navigate(tab, QStringLiteral("/step1")));
    QVERIFY(host.navigate(tab, QStringLiteral("/step2")));
    QCOMPARE(host.currentPath(tab), QStringLiteral("/step2"));
    QVERIFY(host.goHistory(tab, -2));
    QCOMPARE(host.currentPath(tab), QStringLiteral("/home"));
    QVERIFY(host.goHistory(tab, 2));
    QCOMPARE(host.currentPath(tab), QStringLiteral("/step2"));
    QVERIFY(!host.goHistory(tab, 5));

    // Request resync
    QVERIFY(host.requestResync(tab));
    QVERIFY(host.resyncRequestCount() >= 1);

    host.shutdown();
    QVERIFY(host.isShutdown());
}

void FyreBridgeTests::testGeometrySnapshotLiveBoundsHitTestAndScroll() {
    GeometrySnapshot geom;
    geom.updateViewport(ViewportMetrics{1280.0, 720.0, 2.0, 120.0});
    QCOMPARE(geom.viewport().width, 1280.0);
    QCOMPARE(geom.viewport().scaleFactor, 2.0);

    geom.updateNode(10, Rect{10.0, 10.0, 200.0, 100.0}, true, 1, std::nullopt, QStringLiteral("Background"));
    geom.updateNode(11, Rect{40.0, 30.0, 80.0, 40.0}, true, 5, std::nullopt, QStringLiteral("Top Button"));
    geom.updateScroll(10, ScrollMetrics{0.0, 45.0, 200.0, 600.0, 200.0, 100.0});

    QCOMPARE(geom.trackedCount(), static_cast<std::size_t>(2));
    QVERIFY(geom.isRendered(11));
    QCOMPARE(geom.hitTest(50.0, 40.0), std::optional<NodeId>(11)); // higher z-order wins
    QCOMPARE(geom.hitTest(15.0, 15.0), std::optional<NodeId>(10));
    QCOMPARE(geom.renderedText(11), std::optional<QString>(QStringLiteral("Top Button")));
    const auto sm = geom.scrollMetrics(10);
    QVERIFY(sm.has_value());
    QCOMPARE(sm->offsetY, 45.0);

    geom.removeNode(11);
    QCOMPARE(geom.hitTest(50.0, 40.0), std::optional<NodeId>(10));
    geom.reset();
    QCOMPARE(geom.trackedCount(), static_cast<std::size_t>(0));
}

void FyreBridgeTests::testTier2DiskLifecycleStorePersistenceCapAndLruEviction() {
    QTemporaryDir tmpDir;
    QVERIFY(tmpDir.isValid());

    {
        LifecycleTemplateStore store1;
        store1.enableDiskPersistence(QStringLiteral("https://alpha.example.com"), tmpDir.path());

        LifecycleTemplate tmpl;
        tmpl.kind = LifecycleTemplateKind::Disconnected;
        tmpl.presentation = LifecyclePresentation::Overlay;
        tmpl.vmlMarkup = QStringLiteral("<ColumnLayout><Text>Persisted Disk Offline</Text></ColumnLayout>");
        store1.setLiveTemplates({tmpl});
        store1.persistLiveTemplates();
        QVERIFY(store1.flushToDisk());
    }

    // Reload in a fresh store instance from disk (Tier 2 PersistedHead!)
    {
        LifecycleTemplateStore store2;
        store2.enableDiskPersistence(QStringLiteral("https://alpha.example.com"), tmpDir.path());
        const LifecycleTemplate resolved = store2.resolve(LifecycleTemplateKind::Disconnected);
        QCOMPARE(resolved.sourceTier, LifecycleTemplateTier::PersistedHead);
        QVERIFY(resolved.vmlMarkup.contains(QStringLiteral("Persisted Disk Offline")));
    }

    // Verify 128 KB per-origin budget cap rejects oversized payloads safely
    {
        LifecycleTemplateStore storeBig;
        storeBig.enableDiskPersistence(QStringLiteral("https://big.example.com"), tmpDir.path());
        LifecycleTemplate huge;
        huge.kind = LifecycleTemplateKind::Error;
        huge.vmlMarkup = QStringLiteral("<Text>") + QString(140 * 1024, u'X') + QStringLiteral("</Text>");
        storeBig.setLiveTemplates({huge});
        storeBig.persistLiveTemplates();
        QVERIFY(!storeBig.flushToDisk());
    }

    // Verify 32-origin LRU eviction
    {
        LifecycleTemplateStore lruStore;
        for (int i = 0; i < 36; ++i) {
            const QString origin = QStringLiteral("https://origin-%1.example.com").arg(i);
            lruStore.enableDiskPersistence(origin, tmpDir.path());
            LifecycleTemplate t;
            t.kind = LifecycleTemplateKind::Launch;
            t.vmlMarkup = QStringLiteral("<Text>Origin %1</Text>").arg(i);
            lruStore.setLiveTemplates({t});
            lruStore.persistLiveTemplates();
            QVERIFY(lruStore.flushToDisk());
        }
        const QStringList jsonFiles = QDir(tmpDir.path()).entryList({QStringLiteral("*.json")}, QDir::Files);
        QVERIFY2(jsonFiles.size() <= LifecycleTemplateStore::kMaxCachedOrigins,
                 qPrintable(QStringLiteral("Expected <= 32 origin cache files, got %1").arg(jsonFiles.size())));
    }
}

void FyreBridgeTests::testVssRealSignatureSupportsProbeAndSupportedElements() {
    DialectCapabilities caps = DialectCapabilities::qtDefault();
    caps.registerElement(QStringLiteral("CustomMeter"));
    QVERIFY(caps.hasElement(u"CustomMeter"));
    QVERIFY(!caps.hasElement(u"NonExistentElement"));
    QVERIFY(caps.supportedElements().contains(QStringLiteral("CustomMeter")));

    caps.setSignatureProbe([](QStringView stmt) {
        const QString s = stmt.trimmed().toString();
        if (s.startsWith(QLatin1StringView("padding(")) && s.endsWith(u')')) {
            const QString inner = s.mid(8, s.size() - 9).trimmed();
            bool ok = false;
            const double val = inner.toDouble(&ok);
            return inner.isEmpty() || (ok && val >= 0.0);
        }
        return false;
    });

    QVERIFY(caps.probeSignature(u"padding(12)"));
    QVERIFY(!caps.probeSignature(u"padding(-5)"));
    QVERIFY(caps.evaluateSupports(u"(padding(12))"));
    QVERIFY(!caps.evaluateSupports(u"(padding(-5))"));
    QVERIFY(caps.evaluateSupports(u"modifier(padding(12))"));
    QVERIFY(!caps.evaluateSupports(u"modifier(padding(-5))"));
}

QTEST_MAIN(FyreBridgeTests)
#include "fyre_bridge_tests.moc"
