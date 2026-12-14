#include "fyre/showcase/showcase_kit.h"

#include <QFont>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTest>

namespace {

void collectTree(QObject* root, QList<QObject*>& out) {
    if (root == nullptr) {
        return;
    }
    out.append(root);
    for (QObject* child : root->children()) {
        collectTree(child, out);
    }
    if (auto* item = qobject_cast<QQuickItem*>(root)) {
        for (QQuickItem* childItem : item->childItems()) {
            if (!out.contains(childItem)) {
                collectTree(childItem, out);
            }
        }
    }
}

QQuickItem* findNodeViewByNodeId(QObject* root, qulonglong nodeId) {
    const QString expected = QString::number(nodeId);
    QList<QObject*> all;
    collectTree(root, all);
    for (QObject* obj : all) {
        auto* item = qobject_cast<QQuickItem*>(obj);
        if (item == nullptr) {
            continue;
        }
        const QVariant v = item->property("nodeId");
        if (v.isValid() && v.toString() == expected
            && item->property("isFrozenSnapshot").isValid()) {
            return item;
        }
    }
    return nullptr;
}

QObject* findFirstByInherits(QObject* root, const char* className) {
    QList<QObject*> all;
    collectTree(root, all);
    for (QObject* obj : all) {
        if (obj->inherits(className)) {
            return obj;
        }
    }
    return nullptr;
}

QObject* findFirstByClassNameContains(QObject* root, const QString& needle) {
    QList<QObject*> all;
    collectTree(root, all);
    for (QObject* obj : all) {
        if (QString::fromLatin1(obj->metaObject()->className()).contains(needle)) {
            return obj;
        }
    }
    return nullptr;
}

} // namespace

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

        const fyre::qt::FyreNode* valNode = controller.session()->store().findByElementId(u"counter-value-text");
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
            const fyre::qt::FyreNode* n = controller.session()->store().findByElementId(u"vss-target-card");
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

    void testFormsUnidirectionalControls() {
        ShowcaseController controller;
        controller.selectRoute(QStringLiteral("/forms"));

        QVERIFY(controller.editControlById(u"form-name", QStringLiteral("text"), QStringLiteral("Grace Hopper")));
        QVERIFY(controller.editControlById(u"form-layer-shell", QStringLiteral("bool"), false));
        QVERIFY(controller.editControlById(u"form-radio-cat", QStringLiteral("bool"), true));
        QVERIFY(controller.editControlById(u"form-opacity", QStringLiteral("number"), 80));

        const fyre::qt::FyreNode* echo = controller.session()->store().findByElementId(u"form-echo-code");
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

        const fyre::qt::FyreNode* resNode = controller.session()->store().findByElementId(u"controls-dialog-result");
        QVERIFY(resNode != nullptr);
        QVERIFY(controller.session()->store().serializeNode(resNode->id)
                    .value(QStringLiteral("displayText")).toString()
                    .contains(QStringLiteral("omarchy-main")));

        // Collections filtering
        controller.selectRoute(QStringLiteral("/collections"));
        QVERIFY(controller.activateElementById(u"col-tab-media"));
        const fyre::qt::FyreNode* colBadge = controller.session()->store().findByElementId(u"col-count-badge");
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
        const fyre::qt::FyreNode* badge = controller.session()->store().findByElementId(u"lifecycle-status-badge");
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

        // Simulated HTTP 503 -> Replaces root with <ColumnLayout template="error" presentation="replace">
        QVERIFY(controller.activateElementById(u"lc-http-503"));
        QCOMPARE(controller.session()->connectionState(), QStringLiteral("error"));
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
        qInfo("200-op RenderCommit burst: p50=%.3f ms, p95=%.3f ms, total=%.3f ms",
              controller.benchmarkP50Ms(),
              controller.benchmarkP95Ms(),
              controller.benchmarkTotalMs());

        const fyre::qt::FyreNode* lastRow = controller.session()->store().findByElementId(u"bench-row-19");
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
        FyreEngine::registerQmlImageProvider(&qmlEngine, &controller.engine()->imageLoader());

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

    void testVmlVssJsonHighlighterZeroCorruptedSpans() {
        ShowcaseController controller;

        auto verifyCleanHtml = [](const QString& html, const QString& label) {
            QVERIFY2(html.contains(QStringLiteral("<pre")), qPrintable(label));
            QVERIFY2(!html.contains(QStringLiteral("<span <span")),
                     qPrintable(QStringLiteral("Corrupted nested <span <span in %1").arg(label)));
            QVERIFY2(!html.contains(QStringLiteral("style=<span")),
                     qPrintable(QStringLiteral("Corrupted style=<span in %1").arg(label)));
            QVERIFY2(!html.contains(QStringLiteral("style=\"<span")),
                     qPrintable(QStringLiteral("Corrupted style=\"<span in %1").arg(label)));
            QCOMPARE(html.count(QStringLiteral("<span ")), html.count(QStringLiteral("</span>")));
        };

        for (const auto& route : allShowcaseRoutes()) {
            controller.selectRoute(route.path);
            verifyCleanHtml(
                controller.highlightSourceHtml(controller.currentVmlSource(), QStringLiteral("vml")),
                QStringLiteral("vml:%1").arg(route.path));
        }
        verifyCleanHtml(
            controller.highlightSourceHtml(controller.qtVssSource(), QStringLiteral("vss")),
            QStringLiteral("vss:qt.vss"));
        verifyCleanHtml(
            controller.highlightSourceHtml(controller.tokensVssSource(), QStringLiteral("vss")),
            QStringLiteral("vss:tokens.vss"));
        verifyCleanHtml(
            controller.highlightSourceHtml(controller.currentManifestJson(), QStringLiteral("json")),
            QStringLiteral("json:manifest"));
    }

    void testMountedWindowFormsRadioExclusionAndResetWhileFocused() {
        ShowcaseController controller;
        controller.selectRoute(QStringLiteral("/forms"));

        QQuickWindow win;
        win.resize(980, 760);
        QQmlEngine qmlEngine;
        FyreEngine::registerQmlImageProvider(&qmlEngine, &controller.engine()->imageLoader());
        QQmlComponent viewComp(&qmlEngine, QUrl(QStringLiteral("qrc:/qt/qml/Fyre/Qt/FyreView.qml")));
        QVERIFY2(viewComp.isReady(), qPrintable(viewComp.errorString()));
        std::unique_ptr<QObject> viewObj(viewComp.createWithInitialProperties({
            {QStringLiteral("engine"), QVariant::fromValue(controller.engine())},
            {QStringLiteral("session"), QVariant::fromValue(controller.session())},
            {QStringLiteral("theme"), controller.theme()},
            {QStringLiteral("width"), 980},
            {QStringLiteral("height"), 760},
        }));
        auto* viewItem = qobject_cast<QQuickItem*>(viewObj.get());
        QVERIFY(viewItem != nullptr);
        viewItem->setParentItem(win.contentItem());
        win.show();
        QCoreApplication::processEvents();

        auto findControl = [&](QStringView id, const QString& classNeedle) -> QObject* {
            const fyre::qt::FyreNode* n = controller.session()->store().findByElementId(id);
            if (n == nullptr) return nullptr;
            QQuickItem* nv = findNodeViewByNodeId(viewItem, static_cast<qulonglong>(n->id));
            return nv ? findFirstByClassNameContains(nv, classNeedle) : nullptr;
        };

        QObject* radioTokyo = findControl(u"form-radio-tokyo", QStringLiteral("RadioButton"));
        QObject* radioCat = findControl(u"form-radio-cat", QStringLiteral("RadioButton"));
        QObject* radioNord = findControl(u"form-radio-nord", QStringLiteral("RadioButton"));
        QObject* nameField = findControl(u"form-name", QStringLiteral("TextField"));
        QObject* swLayer = findControl(u"form-layer-shell", QStringLiteral("Switch"));
        QObject* cbRecon = findControl(u"form-reconnect", QStringLiteral("CheckBox"));
        QObject* sliderOp = findControl(u"form-opacity", QStringLiteral("Slider"));
        QObject* spinThr = findControl(u"form-threads", QStringLiteral("SpinBox"));
        QVERIFY(radioTokyo && radioCat && radioNord && nameField && swLayer && cbRecon && sliderOp && spinThr);

        // Initial state: Tokyo checked, others unchecked
        QCOMPARE(radioTokyo->property("checked").toBool(), true);
        QCOMPARE(radioCat->property("checked").toBool(), false);
        QCOMPARE(radioNord->property("checked").toBool(), false);

        auto clickQuickControl = [&](QObject* ctrlObj) {
            auto* item = qobject_cast<QQuickItem*>(ctrlObj);
            QVERIFY(item != nullptr);
            const QPointF pt = item->mapToScene(QPointF(std::max(4.0, item->width() * 0.5),
                                                        std::max(4.0, item->height() * 0.5)));
            QTest::mouseClick(&win, Qt::LeftButton, Qt::NoModifier, pt.toPoint());
            QCoreApplication::processEvents();
        };

        // Click Catppuccin via real mouseClick -> ONLY Catppuccin checked
        clickQuickControl(radioCat);
        QCOMPARE(radioTokyo->property("checked").toBool(), false);
        QCOMPARE(radioCat->property("checked").toBool(), true);
        QCOMPARE(radioNord->property("checked").toBool(), false);

        // Click Nord via real mouseClick -> ONLY Nord checked
        clickQuickControl(radioNord);
        QCOMPARE(radioTokyo->property("checked").toBool(), false);
        QCOMPARE(radioCat->property("checked").toBool(), false);
        QCOMPARE(radioNord->property("checked").toBool(), true);

        // Click Tokyo again -> verifies previous clicks did NOT permanently sever QML binding!
        clickQuickControl(radioTokyo);
        QCOMPARE(radioTokyo->property("checked").toBool(), true);
        QCOMPARE(radioCat->property("checked").toBool(), false);
        QCOMPARE(radioNord->property("checked").toBool(), false);

        // Mutate every control including focused TextField, then trigger Reset Form
        clickQuickControl(radioCat);
        clickQuickControl(swLayer);
        clickQuickControl(cbRecon);
        QCOMPARE(swLayer->property("checked").toBool(), false);
        QCOMPARE(cbRecon->property("checked").toBool(), false);
        QVERIFY(controller.editControlById(u"form-opacity", QStringLiteral("number"), 75));
        QVERIFY(controller.editControlById(u"form-threads", QStringLiteral("number"), 12));

        auto* nameItem = qobject_cast<QQuickItem*>(nameField);
        QVERIFY(nameItem != nullptr);
        nameItem->forceActiveFocus();
        nameField->setProperty("text", QStringLiteral("Custom Name"));
        QMetaObject::invokeMethod(nameField, "textEdited");
        QCoreApplication::processEvents();
        QCOMPARE(nameField->property("text").toString(), QStringLiteral("Custom Name"));

        // Reset Form while TextField is STILL focused!
        QVERIFY(controller.activateElementById(u"form-reset"));
        QCoreApplication::processEvents();

        QCOMPARE(nameField->property("text").toString(), QStringLiteral("Ada Lovelace"));
        QCOMPARE(swLayer->property("checked").toBool(), true);
        QCOMPARE(cbRecon->property("checked").toBool(), true);
        QCOMPARE(radioTokyo->property("checked").toBool(), true);
        QCOMPARE(radioCat->property("checked").toBool(), false);
        QCOMPARE(radioNord->property("checked").toBool(), false);
        QCOMPARE(qRound(sliderOp->property("value").toDouble()), 92);
        QCOMPARE(spinThr->property("value").toInt(), 4);
    }

    void testMountedWindowNavigationModalDismissAndReopen() {
        ShowcaseController controller;
        controller.selectRoute(QStringLiteral("/navigation"));

        QQuickWindow win;
        win.resize(980, 760);
        QQmlEngine qmlEngine;
        FyreEngine::registerQmlImageProvider(&qmlEngine, &controller.engine()->imageLoader());
        QQmlComponent viewComp(&qmlEngine, QUrl(QStringLiteral("qrc:/qt/qml/Fyre/Qt/FyreView.qml")));
        QVERIFY2(viewComp.isReady(), qPrintable(viewComp.errorString()));
        std::unique_ptr<QObject> viewObj(viewComp.createWithInitialProperties({
            {QStringLiteral("engine"), QVariant::fromValue(controller.engine())},
            {QStringLiteral("session"), QVariant::fromValue(controller.session())},
            {QStringLiteral("theme"), controller.theme()},
            {QStringLiteral("width"), 980},
            {QStringLiteral("height"), 760},
        }));
        auto* viewItem = qobject_cast<QQuickItem*>(viewObj.get());
        QVERIFY(viewItem != nullptr);
        viewItem->setParentItem(win.contentItem());
        win.show();
        QCoreApplication::processEvents();

        const fyre::qt::FyreNode* modalNode = controller.session()->store().findByElementId(u"nav-modal");
        QVERIFY(modalNode != nullptr);
        QQuickItem* modalNv = findNodeViewByNodeId(viewItem, static_cast<qulonglong>(modalNode->id));
        QVERIFY(modalNv != nullptr);
        QObject* popup = findFirstByInherits(modalNv, "QQuickPopup");
        QVERIFY(popup != nullptr);

        // Open -> Escape/close -> Reopen MUST succeed!
        QVERIFY(controller.activateElementById(u"nav-open-modal"));
        QCoreApplication::processEvents();
        QTRY_VERIFY(popup->property("opened").toBool());

        QVERIFY(QMetaObject::invokeMethod(popup, "close"));
        QCoreApplication::processEvents();
        QTRY_VERIFY(!popup->property("opened").toBool());
        QCOMPARE(controller.session()->store().findByElementId(u"nav-modal")
                     ->attributes.value(QStringLiteral("open")),
                 QStringLiteral("false"));

        QVERIFY(controller.activateElementById(u"nav-open-modal"));
        QCoreApplication::processEvents();
        QTRY_VERIFY(popup->property("opened").toBool());
    }

    void testMountedWindowLifecycle503DismissAndNoDuplicateButtons() {
        ShowcaseController controller;
        controller.selectRoute(QStringLiteral("/lifecycle"));

        QQuickWindow win;
        win.resize(980, 760);
        QQmlEngine qmlEngine;
        FyreEngine::registerQmlImageProvider(&qmlEngine, &controller.engine()->imageLoader());
        QQmlComponent viewComp(&qmlEngine, QUrl(QStringLiteral("qrc:/qt/qml/Fyre/Qt/FyreView.qml")));
        QVERIFY2(viewComp.isReady(), qPrintable(viewComp.errorString()));
        std::unique_ptr<QObject> viewObj(viewComp.createWithInitialProperties({
            {QStringLiteral("engine"), QVariant::fromValue(controller.engine())},
            {QStringLiteral("session"), QVariant::fromValue(controller.session())},
            {QStringLiteral("theme"), controller.theme()},
            {QStringLiteral("width"), 980},
            {QStringLiteral("height"), 760},
        }));
        auto* viewItem = qobject_cast<QQuickItem*>(viewObj.get());
        QVERIFY(viewItem != nullptr);
        viewItem->setParentItem(win.contentItem());
        win.show();
        QCoreApplication::processEvents();

        // Trigger HTTP 503 -> overlay active, red error banner suppressed, no duplicate action buttons
        QVERIFY(controller.activateElementById(u"lc-http-503"));
        QCoreApplication::processEvents();
        QVERIFY(controller.session()->lifecycleTemplateVariant().value(QStringLiteral("active")).toBool());
        QVERIFY(!controller.session()->navigation()->errorBanner().value(QStringLiteral("active")).toBool());

        QObject* overlayObj = findFirstByClassNameContains(viewItem, QStringLiteral("FyreLifecycleOverlay"));
        QVERIFY(overlayObj != nullptr);
        QCOMPARE(overlayObj->property("templateHasRetry").toBool(), true);
        QCOMPARE(overlayObj->property("templateHasExit").toBool(), true);
        QCOMPARE(overlayObj->property("showRetryButton").toBool(), false);
        QCOMPARE(overlayObj->property("showDismissButton").toBool(), false);

        // Dismiss exits 503 cleanly without looping back into 503!
        controller.session()->triggerLifecycleAction(QStringLiteral("dismiss"));
        QCoreApplication::processEvents();
        QCOMPARE(controller.activeRoutePath(), QStringLiteral("/lifecycle"));
        QCOMPARE(controller.session()->connectionState(), QStringLiteral("connected"));
        QVERIFY(!controller.session()->lifecycleTemplateVariant().value(QStringLiteral("active")).toBool());
    }

    void testMountedWindowGraphicsShapesFillPickerStabilityAndControlsButtons() {
        ShowcaseController controller;
        controller.selectRoute(QStringLiteral("/graphics"));

        // Verify all 4 filled shapes resolved hasFillColor=true and exact hex colors in QML style map!
        QStringList resolvedFills;
        for (const auto& pair : controller.session()->store().nodesById().asKeyValueRange()) {
            const QVariantMap stMap = pair.second.resolvedStyle.toVariantMap();
            if (stMap.value(QStringLiteral("hasFillColor")).toBool()) {
                resolvedFills.append(stMap.value(QStringLiteral("fillColor")).toString());
            }
        }
        QVERIFY(resolvedFills.contains(QStringLiteral("#7aa2f7")));
        QVERIFY(resolvedFills.contains(QStringLiteral("#bb9af7")));
        QVERIFY(resolvedFills.contains(QStringLiteral("#7dcfff")));
        QVERIFY(resolvedFills.contains(QStringLiteral("#222b49")));

        QQuickWindow win;
        win.resize(1024, 760);
        QQmlEngine qmlEngine;
        FyreEngine::registerQmlImageProvider(&qmlEngine, &controller.engine()->imageLoader());
        QQmlComponent viewComp(&qmlEngine, QUrl(QStringLiteral("qrc:/qt/qml/Fyre/Qt/FyreView.qml")));
        QVERIFY2(viewComp.isReady(), qPrintable(viewComp.errorString()));
        std::unique_ptr<QObject> viewObj(viewComp.createWithInitialProperties({
            {QStringLiteral("engine"), QVariant::fromValue(controller.engine())},
            {QStringLiteral("session"), QVariant::fromValue(controller.session())},
            {QStringLiteral("theme"), controller.theme()},
            {QStringLiteral("width"), 1024},
            {QStringLiteral("height"), 760},
        }));
        auto* viewItem = qobject_cast<QQuickItem*>(viewObj.get());
        QVERIFY(viewItem != nullptr);
        viewItem->setParentItem(win.contentItem());
        win.show();
        QCoreApplication::processEvents();

        // Exercise Picker, DatePicker, ColorPicker, Stepper on /graphics
        const fyre::qt::FyreNode* pickerNode = controller.session()->store().findByElementId(u"gfx-picker");
        QVERIFY(pickerNode != nullptr);
        QQuickItem* pickerNv = findNodeViewByNodeId(viewItem, static_cast<qulonglong>(pickerNode->id));
        QVERIFY(pickerNv != nullptr);
        QObject* combo = findFirstByClassNameContains(pickerNv, QStringLiteral("ComboBox"));
        QVERIFY(combo != nullptr);
        QCOMPARE(combo->property("currentText").toString(), QStringLiteral("Metal"));

        QVERIFY(controller.editControlById(u"gfx-picker", QStringLiteral("text"), QStringLiteral("Vulkan")));
        QCoreApplication::processEvents();
        QCOMPARE(combo->property("currentText").toString(), QStringLiteral("Vulkan"));

        // Unrelated dataVersion bump (Stepper/Date/Color) MUST NOT reset Picker back to index 0!
        QVERIFY(controller.editControlById(u"gfx-stepper", QStringLiteral("number"), 8));
        QVERIFY(controller.editControlById(u"gfx-date", QStringLiteral("text"), QStringLiteral("2027-01-15")));
        QVERIFY(controller.editControlById(u"gfx-color", QStringLiteral("text"), QStringLiteral("#9ece6a")));
        QCoreApplication::processEvents();
        QCOMPARE(combo->property("currentText").toString(), QStringLiteral("Vulkan"));

        const fyre::qt::FyreNode* gfxEcho = controller.session()->store().findByElementId(u"gfx-controls-echo");
        QVERIFY(gfxEcho != nullptr);
        const QString gfxEchoText = controller.session()->store().serializeNode(gfxEcho->id)
                                        .value(QStringLiteral("displayText")).toString();
        QVERIFY(gfxEchoText.contains(QStringLiteral("renderer=Vulkan")));
        QVERIFY(gfxEchoText.contains(QStringLiteral("date=2027-01-15")));
        QVERIFY(gfxEchoText.contains(QStringLiteral("swatch=#9ece6a")));
        QVERIFY(gfxEchoText.contains(QStringLiteral("workers=8")));

        // Verify all 5 Button Variants on /controls dispatch Activate cleanly!
        controller.selectRoute(QStringLiteral("/controls"));
        QCoreApplication::processEvents();
        QVERIFY(controller.activateElementById(u"ctrl-btn-primary"));
        QVERIFY(controller.activateElementById(u"ctrl-btn-tonal"));
        QVERIFY(controller.activateElementById(u"ctrl-btn-outlined"));
        QVERIFY(controller.activateElementById(u"ctrl-btn-text"));
        QVERIFY(controller.activateElementById(u"ctrl-btn-icon"));

        const fyre::qt::FyreNode* ctrlBadge = controller.session()->store().findByElementId(u"ctrl-btn-badge");
        const fyre::qt::FyreNode* ctrlStatus = controller.session()->store().findByElementId(u"ctrl-btn-status");
        QVERIFY(ctrlBadge != nullptr && ctrlStatus != nullptr);
        QCOMPARE(controller.session()->store().serializeNode(ctrlBadge->id)
                     .value(QStringLiteral("displayText")).toString(),
                 QStringLiteral("5 CLICKS"));
        QVERIFY(controller.session()->store().serializeNode(ctrlStatus->id)
                    .value(QStringLiteral("displayText")).toString()
                    .contains(QStringLiteral("Icon Button")));
    }
};

QTEST_MAIN(FyreShowcaseTests)
#include "fyre_showcase_tests.moc"
