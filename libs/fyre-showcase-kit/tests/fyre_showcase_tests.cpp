#include "fyre/showcase/showcase_kit.h"

#include <QFont>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickStyle>
#include <QTest>

using namespace fyre::bridge;
using namespace fyre::qt;
using namespace fyre::showcase;

class FyreShowcaseTests : public QObject {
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

    void testAllSixteenRoutesLoadWithZeroDiagnostics() {
        ShowcaseController controller;
        const auto& routes = allShowcaseRoutes();
        QCOMPARE(routes.size(), 16);

        for (const auto& route : routes) {
            controller.selectRoute(route.path);
            QCOMPARE(controller.activeRoutePath(), route.path);
            QVERIFY2(controller.session()->nodeCount() > 3, qPrintable(route.path));
            if (controller.session()->diagnosticCount() != 0) {
                QStringList msgs;
                for (const auto& d : controller.session()->store().diagnostics()) {
                    msgs.append(d.code + QStringLiteral(": ") + d.message);
                }
                QFAIL(qPrintable(QStringLiteral("Route %1 had diagnostics:\n%2")
                                     .arg(route.path, msgs.join(u'\n'))));
            }
            QVERIFY2(controller.currentVmlSource().contains(QStringLiteral("<!doctype qt+vml>")),
                     qPrintable(route.path));
        }
    }

    void testCounterAtomicMutations() {
        ShowcaseController controller;
        controller.selectRoute(QStringLiteral("/counter"));

        QVERIFY(controller.activateElementById(u"counter-inc-1"));
        QVERIFY(controller.activateElementById(u"counter-inc-10"));
        QVERIFY(controller.activateElementById(u"counter-dec-1"));

        const FyreNode* valNode = controller.session()->store().findByElementId(u"counter-value-text");
        QVERIFY(valNode != nullptr);
        QCOMPARE(controller.session()->store().serializeNode(valNode->id).value(QStringLiteral("displayText")).toString(),
                 QStringLiteral("Value: 10"));

        QVERIFY(controller.activateElementById(u"counter-reset"));
        QCOMPARE(controller.session()->store().serializeNode(valNode->id).value(QStringLiteral("displayText")).toString(),
                 QStringLiteral("Value: 0"));
        QCOMPARE(controller.session()->diagnosticCount(), 0);
    }

    void testDesktopNativeNegotiationAndOmarchyThemes() {
        ShowcaseController controller;
        controller.selectRoute(QStringLiteral("/desktop-native"));

        QVERIFY(controller.acceptHeader().contains(QStringLiteral("text/qt+vml")));
        QVERIFY(controller.acceptHeader().contains(QStringLiteral("target=omarchy")));
        QVERIFY(controller.acceptHeader().contains(QStringLiteral("theme=tokyo-night")));

        QVERIFY(controller.activateElementById(u"target-kde"));
        QCOMPARE(controller.targetPlatform(), QStringLiteral("kde"));
        QVERIFY(controller.acceptHeader().contains(QStringLiteral("target=kde")));
        QVERIFY(controller.acceptHeader().contains(QStringLiteral("compositor=kwin")));

        controller.setTheme(QStringLiteral("nord"));
        QCOMPARE(controller.themeId(), QStringLiteral("nord"));
        QVERIFY(controller.acceptHeader().contains(QStringLiteral("theme=nord")));

        controller.setTheme(QStringLiteral("system-light"));
        QCOMPARE(controller.themeId(), QStringLiteral("system-light"));
        QVERIFY(controller.acceptHeader().contains(QStringLiteral("color-scheme=light")));
        QCOMPARE(controller.session()->diagnosticCount(), 0);
    }

    void testVssCascadeTogglesAndMediaReeval() {
        ShowcaseController controller;
        controller.selectRoute(QStringLiteral("/vss"));

        const auto targetCardStyle = [&]() {
            const FyreNode* n = controller.session()->store().findByElementId(u"vss-target-card");
            Q_ASSERT(n != nullptr);
            return n->resolvedStyle;
        };

        // Default Tokyo Night surface color + padding 18
        QCOMPARE(targetCardStyle().background, QStringLiteral("#1f2335"));
        QCOMPARE(targetCardStyle().padTop, 18.0);

        // Compact toggle reduces padding to 10 & radius to 8
        QVERIFY(controller.activateElementById(u"vss-toggle-compact"));
        QCOMPARE(targetCardStyle().padTop, 10.0);
        QCOMPARE(targetCardStyle().radius, 8.0);

        // Highlight toggle applies accent-soft background & 2px accent border
        QVERIFY(controller.activateElementById(u"vss-toggle-highlight"));
        QCOMPARE(targetCardStyle().background, QStringLiteral("#222b49"));
        QCOMPARE(targetCardStyle().borderWidth, 2.0);
        QCOMPARE(targetCardStyle().borderColor, QStringLiteral("#7aa2f7"));

        // Switching Omarchy theme updates @media (theme: catppuccin) dynamically!
        controller.setTheme(QStringLiteral("catppuccin"));
        QCOMPARE(targetCardStyle().borderColor, QStringLiteral("#cba6f7"));

        // Toggle reset; wipes background and applies warning 1px border
        QVERIFY(controller.activateElementById(u"vss-toggle-reset"));
        QVERIFY(targetCardStyle().background.isEmpty());
        QCOMPARE(targetCardStyle().borderWidth, 1.0);
        QCOMPARE(targetCardStyle().borderColor, QStringLiteral("#f9e2af"));
        QCOMPARE(controller.session()->diagnosticCount(), 0);
    }

    void testFormsTwoWayControls() {
        ShowcaseController controller;
        controller.selectRoute(QStringLiteral("/forms"));

        QVERIFY(controller.editControlById(u"form-name", QStringLiteral("text"), QStringLiteral("Grace Hopper")));
        QVERIFY(controller.editControlById(u"form-layer-shell", QStringLiteral("bool"), false));
        QVERIFY(controller.editControlById(u"form-radio-cat", QStringLiteral("bool"), true));
        QVERIFY(controller.editControlById(u"form-opacity", QStringLiteral("number"), 80));

        const FyreNode* echo = controller.session()->store().findByElementId(u"form-echo-code");
        QVERIFY(echo != nullptr);
        const QString echoText = controller.session()->store().serializeNode(echo->id)
                                     .value(QStringLiteral("displayText")).toString();
        QVERIFY(echoText.contains(QStringLiteral("Grace Hopper")));
        QVERIFY(echoText.contains(QStringLiteral("layerShell=false")));
        QVERIFY(echoText.contains(QStringLiteral("preset=Catppuccin")));
        QVERIFY(echoText.contains(QStringLiteral("opacity=80%")));

        QVERIFY(controller.activateElementById(u"form-reset"));
        const QString resetText = controller.session()->store().serializeNode(echo->id)
                                      .value(QStringLiteral("displayText")).toString();
        QVERIFY(resetText.contains(QStringLiteral("Ada Lovelace")));
        QVERIFY(resetText.contains(QStringLiteral("opacity=92%")));
    }

    void testControlsDialogsAndCollectionsAndAnimations() {
        ShowcaseController controller;

        // Dialogs on /controls
        controller.selectRoute(QStringLiteral("/controls"));
        QVERIFY(controller.activateElementById(u"controls-open-prompt"));
        QVERIFY(controller.session()->activeDialog().value(QStringLiteral("active")).toBool());
        QCOMPARE(controller.session()->activeDialog().value(QStringLiteral("kind")).toString(),
                 QStringLiteral("prompt"));
        controller.session()->respondDialog(true, QStringLiteral("omarchy-main"));
        QVERIFY(!controller.session()->activeDialog().value(QStringLiteral("active")).toBool());

        const FyreNode* resNode = controller.session()->store().findByElementId(u"controls-dialog-result");
        QVERIFY(resNode != nullptr);
        QVERIFY(controller.session()->store().serializeNode(resNode->id)
                    .value(QStringLiteral("displayText")).toString()
                    .contains(QStringLiteral("omarchy-main")));

        // Collections filtering
        controller.selectRoute(QStringLiteral("/collections"));
        QVERIFY(controller.activateElementById(u"col-tab-media"));
        const FyreNode* colBadge = controller.session()->store().findByElementId(u"col-count-badge");
        QVERIFY(colBadge != nullptr);
        QCOMPARE(controller.session()->store().serializeNode(colBadge->id)
                     .value(QStringLiteral("displayText")).toString(),
                 QStringLiteral("2 ITEMS"));

        // Animations toggles
        controller.selectRoute(QStringLiteral("/animations"));
        QVERIFY(controller.activateElementById(u"anim-race-toggle"));
        QCOMPARE(controller.session()->store().findByElementId(u"anim-box-spring")
                     ->attributes.value(QStringLiteral("offsetX")),
                 QStringLiteral("1.0"));
        QVERIFY(controller.activateElementById(u"anim-drawer-toggle"));
        QCOMPARE(controller.session()->store().findByElementId(u"anim-drawer")
                     ->attributes.value(QStringLiteral("shown")),
                 QStringLiteral("false"));
    }

    void testNavigationHistoryStackAndPopToRoot() {
        ShowcaseController controller;
        controller.selectRoute(QStringLiteral("/navigation"));
        QCOMPARE(controller.activeRoutePath(), QStringLiteral("/navigation"));

        // Push Detail #1 -> Detail #2 -> Go Back -> Pop to Root
        QVERIFY(controller.activateElementById(u"nav-push-detail-1"));
        QCOMPARE(controller.activeRoutePath(), QStringLiteral("/navigation/detail/1"));
        QVERIFY(controller.session()->canGoBack());

        QVERIFY(controller.activateElementById(u"nav-push-detail-2"));
        QCOMPARE(controller.activeRoutePath(), QStringLiteral("/navigation/detail/2"));

        QVERIFY(controller.activateElementById(u"nav-go-back"));
        QCOMPARE(controller.activeRoutePath(), QStringLiteral("/navigation/detail/1"));

        QVERIFY(controller.activateElementById(u"nav-push-detail-2"));
        QCOMPARE(controller.activeRoutePath(), QStringLiteral("/navigation/detail/2"));

        QVERIFY(controller.activateElementById(u"nav-pop-root"));
        QCOMPARE(controller.activeRoutePath(), QStringLiteral("/navigation"));

        // Modal sheet open/close
        QVERIFY(controller.activateElementById(u"nav-open-modal"));
        QCOMPARE(controller.session()->store().findByElementId(u"nav-modal")
                     ->attributes.value(QStringLiteral("open")),
                 QStringLiteral("true"));
        QVERIFY(controller.activateElementById(u"nav-close-modal"));
        QCOMPARE(controller.session()->store().findByElementId(u"nav-modal")
                     ->attributes.value(QStringLiteral("open")),
                 QStringLiteral("false"));
    }

    void testLifecycleOnlineOfflineCacheAndHttp503Retry() {
        ShowcaseController controller;
        controller.selectRoute(QStringLiteral("/lifecycle"));
        QCOMPARE(controller.session()->connectionState(), QStringLiteral("connected"));

        // Offline Cache Hit: /lifecycle was cached on initial load
        QVERIFY(controller.activateElementById(u"lc-offline-hit"));
        QVERIFY(controller.simulatedOffline());
        QVERIFY(!controller.session()->lifecycleTemplateVariant().value(QStringLiteral("active")).toBool());
        const FyreNode* badge = controller.session()->store().findByElementId(u"lifecycle-status-badge");
        QVERIFY(badge != nullptr);
        QVERIFY(controller.session()->store().serializeNode(badge->id)
                    .value(QStringLiteral("displayText")).toString()
                    .contains(QStringLiteral("CACHE HIT")));

        // Offline Cache Miss -> Disconnected Overlay from LiveHead/PersistedHead template
        QVERIFY(controller.activateElementById(u"lc-offline-miss"));
        QVERIFY(controller.session()->lifecycleTemplateVariant().value(QStringLiteral("active")).toBool());
        QCOMPARE(controller.session()->lifecycleTemplateVariant().value(QStringLiteral("kind")).toString(),
                 QStringLiteral("disconnected"));

        // Local Retry recovers cleanly back online
        controller.session()->triggerLifecycleAction(QStringLiteral("retry"));
        QVERIFY(!controller.simulatedOffline());
        QVERIFY(!controller.session()->lifecycleTemplateVariant().value(QStringLiteral("active")).toBool());
        QCOMPARE(controller.activeRoutePath(), QStringLiteral("/lifecycle"));

        // Simulated HTTP 503 -> Replaces root with <template name="error" presentation="replace">
        QVERIFY(controller.activateElementById(u"lc-http-503"));
        QCOMPARE(controller.session()->connectionState(), QStringLiteral("error"));
        const QString rootSerialized = QString::number(controller.session()->nodeCount());
        QVERIFY(controller.session()->nodeCount() > 3);

        // Retry recovers back to /lifecycle online
        controller.session()->triggerLifecycleAction(QStringLiteral("retry"));
        QCOMPARE(controller.activeRoutePath(), QStringLiteral("/lifecycle"));
        QCOMPARE(controller.session()->connectionState(), QStringLiteral("connected"));
    }

    void testResiliencyFaultIsolation() {
        ShowcaseController controller;
        controller.selectRoute(QStringLiteral("/resiliency"));
        QCOMPARE(controller.session()->diagnosticCount(), 0);

        QVERIFY(controller.activateElementById(u"res-inject-unknown"));
        QVERIFY(controller.session()->diagnosticCount() >= 1);

        QVERIFY(controller.activateElementById(u"res-inject-casing"));
        QVERIFY(controller.session()->diagnosticCount() >= 2);

        QVERIFY(controller.activateElementById(u"res-inject-modifier"));
        QVERIFY(controller.session()->diagnosticCount() >= 4);

        QVERIFY(controller.activateElementById(u"res-clear-faults"));
        QCOMPARE(controller.session()->diagnosticCount(), 0);
    }

    void testBenchmark200OpBurst() {
        ShowcaseController controller;
        controller.selectRoute(QStringLiteral("/benchmark"));

        QVERIFY(controller.activateElementById(u"bench-run-btn"));
        QVERIFY(controller.benchmarkTotalMs() > 0.0);
        QVERIFY(controller.benchmarkP50Ms() > 0.0);
        QVERIFY(controller.benchmarkP95Ms() >= controller.benchmarkP50Ms());

        const FyreNode* lastRow = controller.session()->store().findByElementId(u"bench-row-19");
        QVERIFY(lastRow != nullptr);
        QVERIFY(controller.session()->store().serializeNode(lastRow->id)
                    .value(QStringLiteral("displayText")).toString()
                    .contains(QStringLiteral("wave 10/10")));
        QCOMPARE(controller.session()->diagnosticCount(), 0);
    }

    void testGraphicsRouteInspectorAndLifecycleSimulator() {
        ShowcaseController controller;
        controller.selectRoute(QStringLiteral("/graphics"));
        QCOMPARE(controller.activeRoutePath(), QStringLiteral("/graphics"));
        QCOMPARE(controller.session()->diagnosticCount(), 0);
        QVERIFY(controller.currentVmlSource().contains(QStringLiteral("<RoundedRectangle")));
        QVERIFY(controller.currentVmlSource().contains(QStringLiteral("<AsyncImage")));
        QVERIFY(controller.currentVmlSource().contains(QStringLiteral("<Gauge")));
        QVERIFY(controller.currentVmlSource().contains(QStringLiteral("<ZStack")));

        // Syntax highlighter & line-number gutter
        const QString vmlHtml = controller.highlightSourceHtml(controller.currentVmlSource(), QStringLiteral("vml"));
        QVERIFY(vmlHtml.contains(QStringLiteral("<pre")));
        QVERIFY(vmlHtml.contains(QStringLiteral("<span")));
        const QString vssHtml = controller.highlightSourceHtml(controller.qtVssSource(), QStringLiteral("vss"));
        QVERIFY(vssHtml.contains(QStringLiteral("<span")));
        const QString jsonHtml = controller.highlightSourceHtml(controller.currentManifestJson(), QStringLiteral("json"));
        QVERIFY(jsonHtml.contains(QStringLiteral("<span")));
        QVERIFY(controller.currentManifestJson().contains(QStringLiteral("\"dialect\"")));
        QVERIFY(controller.lineNumbersText(QStringLiteral("a\nb\nc")) == QStringLiteral("1\n2\n3"));

        // Lifecycle simulator & reduced motion
        controller.setReducedMotion(true);
        QVERIFY(controller.reducedMotion());
        controller.setReducedMotion(false);
        QVERIFY(!controller.reducedMotion());

        controller.simulateLifecycleState(QStringLiteral("connecting"));
        QCOMPARE(controller.session()->connectionState(), QStringLiteral("connecting"));
        controller.simulateLifecycleState(QStringLiteral("launch"));
        QCOMPARE(controller.session()->connectionState(), QStringLiteral("launch"));
        controller.simulateLifecycleState(QStringLiteral("pressure-warning"));
        controller.simulateLifecycleState(QStringLiteral("pressure-critical"));
        controller.simulateLifecycleState(QStringLiteral("online"));
        QCOMPARE(controller.session()->connectionState(), QStringLiteral("connected"));
    }

    void testAllSixteenRoutesRenderInQmlZeroWarnings() {
        static QStringList warnings;
        warnings.clear();

        QtMessageHandler prev = qInstallMessageHandler([](QtMsgType type, const QMessageLogContext&, const QString& msg) {
            if (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg) {
                warnings.append(msg);
            }
        });

        ShowcaseController controller;
        QQmlEngine qmlEngine;
        FyreEngine::registerQmlImageProvider(&qmlEngine);

        QQmlComponent viewComp(&qmlEngine, QUrl(QStringLiteral("qrc:/qt/qml/Fyre/Qt/FyreView.qml")));
        QVERIFY2(viewComp.isReady(), qPrintable(viewComp.errorString()));

        std::unique_ptr<QObject> instance(viewComp.createWithInitialProperties({
            {QStringLiteral("session"), QVariant::fromValue(controller.session())},
            {QStringLiteral("theme"), controller.theme()},
            {QStringLiteral("width"), 980},
            {QStringLiteral("height"), 740},
        }));
        QVERIFY2(instance != nullptr, qPrintable(viewComp.errorString()));

        for (const auto& route : allShowcaseRoutes()) {
            controller.selectRoute(route.path);
            QCoreApplication::processEvents();
        }

        qInstallMessageHandler(prev);

        QVERIFY2(warnings.isEmpty(),
                 qPrintable(QStringLiteral("QML runtime warnings across 16 routes:\n") + warnings.join(u'\n')));
    }
};

QTEST_MAIN(FyreShowcaseTests)
#include "fyre_showcase_tests.moc"
