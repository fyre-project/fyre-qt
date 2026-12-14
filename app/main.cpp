#include "fyre/qt/fyre_engine.h"
#include "fyre/showcase/showcase_controller.h"

#include <QAction>
#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QIcon>
#include <QKeySequence>
#include <QMenu>
#include <QMenuBar>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>

#include <iostream>
#include <memory>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    if (QApplication::platformName() == QLatin1StringView("offscreen")) {
        QFont::insertSubstitution(QStringLiteral("Sans Serif"), QStringLiteral("Helvetica"));
        QFont::insertSubstitution(QStringLiteral("Monospace"), QStringLiteral("Menlo"));
        app.setFont(QFont(QStringLiteral("Helvetica"), 13));
    }
    app.setApplicationName(QStringLiteral("FyreQtShowcase"));
    app.setApplicationVersion(QStringLiteral("0.1.0"));
    app.setOrganizationName(QStringLiteral("Fyre"));
    app.setWindowIcon(QIcon(QStringLiteral(":/fyre/showcase/resources/fyre-appicon.png")));

    QQuickStyle::setStyle(QStringLiteral("Basic"));
    fyre::qt::initFyreQtResources();

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Fyre Qt 6.12 / Qt Quick Omarchy 4 Showcase"));
    parser.addHelpOption();
    parser.addVersionOption();

    const QCommandLineOption routeOpt(
        QStringLiteral("route"),
        QStringLiteral("Initial showcase route path (e.g. /counter, /vss, /desktop-native)."),
        QStringLiteral("path"),
        QStringLiteral("/counter"));
    const QCommandLineOption themeOpt(
        QStringLiteral("theme"),
        QStringLiteral("Initial Omarchy theme (tokyo-night|catppuccin|nord|gruvbox|everforest|light)."),
        QStringLiteral("theme"),
        QStringLiteral("tokyo-night"));
    const QCommandLineOption targetOpt(
        QStringLiteral("target"),
        QStringLiteral("Target desktop platform (omarchy|kde|gnome|wayland|macos|windows|embedded)."),
        QStringLiteral("target"),
        QStringLiteral("omarchy"));
    const QCommandLineOption screenshotOpt(
        QStringLiteral("screenshot"),
        QStringLiteral("Render window, save screenshot PNG to path, and exit."),
        QStringLiteral("file"));
    const QCommandLineOption widthOpt(
        QStringLiteral("width"),
        QStringLiteral("Initial window width in pixels."),
        QStringLiteral("px"),
        QStringLiteral("1280"));
    const QCommandLineOption heightOpt(
        QStringLiteral("height"),
        QStringLiteral("Initial window height in pixels."),
        QStringLiteral("px"),
        QStringLiteral("820"));
    const QCommandLineOption inspectorOpt(
        QStringLiteral("inspector"),
        QStringLiteral("Open the right-hand Source Inspector drawer on startup."));

    parser.addOption(routeOpt);
    parser.addOption(themeOpt);
    parser.addOption(targetOpt);
    parser.addOption(screenshotOpt);
    parser.addOption(widthOpt);
    parser.addOption(heightOpt);
    parser.addOption(inspectorOpt);
    parser.process(app);

    fyre::showcase::ShowcaseController controller;

    QString themeArg = parser.value(themeOpt).trimmed().toLower();
    if (themeArg == QLatin1StringView("light")) {
        themeArg = QStringLiteral("system-light");
    }
    controller.setTheme(themeArg);
    controller.setTargetPlatform(parser.value(targetOpt));
    controller.selectRoute(parser.value(routeOpt));

    bool okW = false;
    bool okH = false;
    const int winW = std::max(960, parser.value(widthOpt).toInt(&okW));
    const int winH = std::max(620, parser.value(heightOpt).toInt(&okH));

    QQmlApplicationEngine qmlEngine;
    fyre::qt::FyreEngine::registerQmlImageProvider(
        &qmlEngine,
        controller.engine() != nullptr ? &controller.engine()->imageLoader() : nullptr);

    const bool installMacMenuBar =
#ifdef Q_OS_MACOS
        (QApplication::platformName() != QLatin1StringView("offscreen"));
#else
        false;
#endif

    qmlEngine.rootContext()->setContextProperty(QStringLiteral("showcase"), &controller);
    qmlEngine.rootContext()->setContextProperty(QStringLiteral("initialWindowWidth"), okW ? winW : 1280);
    qmlEngine.rootContext()->setContextProperty(QStringLiteral("initialWindowHeight"), okH ? winH : 820);
    qmlEngine.rootContext()->setContextProperty(QStringLiteral("initialInspectorOpen"), parser.isSet(inspectorOpt));
    qmlEngine.rootContext()->setContextProperty(QStringLiteral("hasNativeMenuBar"), installMacMenuBar);

    QObject::connect(
        &qmlEngine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(1); },
        Qt::QueuedConnection);

    qmlEngine.load(QUrl(QStringLiteral("qrc:/fyre/showcase/Main.qml")));
    if (qmlEngine.rootObjects().isEmpty()) {
        return 1;
    }

    std::unique_ptr<QMenuBar> nativeMenuBar;
    if (auto* mainWin = qobject_cast<QQuickWindow*>(qmlEngine.rootObjects().first())) {
        if (controller.engine() != nullptr && controller.engine()->environmentMonitor() != nullptr) {
            controller.engine()->environmentMonitor()->attachWindow(mainWin);
        }

        if (installMacMenuBar) {
            nativeMenuBar = std::make_unique<QMenuBar>(nullptr);

            QMenu* fileMenu = nativeMenuBar->addMenu(QStringLiteral("File"));
            QAction* quitAct = fileMenu->addAction(QStringLiteral("Quit Fyre Qt"));
            quitAct->setMenuRole(QAction::QuitRole);
            quitAct->setShortcut(QKeySequence::Quit);
            QObject::connect(quitAct, &QAction::triggered, &app, &QCoreApplication::quit);

            QMenu* viewMenu = nativeMenuBar->addMenu(QStringLiteral("View"));
            QAction* reloadAct = viewMenu->addAction(QStringLiteral("Reload Route"));
            reloadAct->setShortcut(QKeySequence::Refresh);
            QObject::connect(reloadAct, &QAction::triggered, &controller, &fyre::showcase::ShowcaseController::reloadCurrent);

            QAction* inspectorAct = viewMenu->addAction(QStringLiteral("Toggle Source Inspector"));
            inspectorAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+I")));
            QObject::connect(inspectorAct, &QAction::triggered, mainWin, [mainWin]() {
                const bool open = mainWin->property("inspectorOpen").toBool();
                mainWin->setProperty("inspectorOpen", !open);
            });

            QMenu* navMenu = nativeMenuBar->addMenu(QStringLiteral("Navigate"));
            QAction* backAct = navMenu->addAction(QStringLiteral("Back"));
            backAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+[")));
            QObject::connect(backAct, &QAction::triggered, &controller, [&controller]() {
                if (controller.session() != nullptr && controller.session()->canGoBack()) {
                    controller.session()->goBack();
                }
            });
        }
    }

    const QString screenshotPath = parser.value(screenshotOpt).trimmed();
    if (!screenshotPath.isEmpty()) {
        auto* window = qobject_cast<QQuickWindow*>(qmlEngine.rootObjects().first());
        if (window == nullptr) {
            std::cerr << "Error: root QML object is not a QQuickWindow.\n";
            return 2;
        }
        window->requestUpdate();

        QTimer::singleShot(450, window, [window, screenshotPath]() {
            const QFileInfo fi(screenshotPath);
            if (!fi.dir().exists()) {
                QDir().mkpath(fi.dir().absolutePath());
            }
            const QImage frame = window->grabWindow();
            if (frame.isNull() || !frame.save(screenshotPath)) {
                std::cerr << "Error: failed to save screenshot to "
                          << screenshotPath.toStdString() << "\n";
                QCoreApplication::exit(3);
                return;
            }
            std::cout << "Saved screenshot: " << screenshotPath.toStdString()
                      << " (" << frame.width() << "x" << frame.height() << ")\n";
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
