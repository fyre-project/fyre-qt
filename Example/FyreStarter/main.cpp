#include "fyre/qt/fyre_qt.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("FyreStarter"));
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    fyre::qt::FyreEngine engine;

    // Register a simple VML document served through the local Crane mock host
    int clickCount = 0;
    engine.localMockHost()->registerStaticRoute(
        QStringLiteral("/"),
        QStringLiteral(
            "<!doctype qt+vml>"
            "<vml><body>"
            "<ColumnLayout spacing=\"14\">"
            "  <Card>"
            "    <Text style=\"fontSize(22); fontWeight(Bold);\">Hello from Fyre Qt</Text>"
            "    <Text role=\"secondary\">Minimal Fyre Starter powered by VML 2.0, VSS 1.0, and Qt Quick.</Text>"
            "  </Card>"
            "  <Card>"
            "    <RowLayout spacing=\"12\">"
            "      <Button id=\"tap-btn\">Increment Counter</Button>"
            "      <Badge id=\"count-badge\" variant=\"info\">Clicks: 0</Badge>"
            "    </RowLayout>"
            "  </Card>"
            "</ColumnLayout>"
            "</body></vml>"));

    fyre::qt::FyreTabSession* session = engine.openTab(QStringLiteral("/"));

    engine.host()->setInputHandler([&](const fyre::bridge::InputEvent& ev) {
        if (ev.kind != fyre::bridge::InputEvent::Kind::Activate || session == nullptr) {
            return;
        }
        const auto* node = session->store().node(ev.nodeId);
        if (node != nullptr && node->attributes.value(QStringLiteral("id")) == QLatin1StringView("tap-btn")) {
            ++clickCount;
            if (const auto* badge = session->store().findByElementId(u"count-badge")) {
                engine.host()->emitOps(
                    static_cast<fyre::bridge::TabId>(session->tabId()),
                    {fyre::bridge::RenderOp::setAttribute(
                        badge->id, QStringLiteral("text"), QStringLiteral("Clicks: %1").arg(clickCount))});
            }
        }
    });

    QQmlApplicationEngine qml;
    fyre::qt::FyreEngine::registerQmlImageProvider(&qml);
    qml.rootContext()->setContextProperty(QStringLiteral("fyreEngine"), &engine);
    qml.rootContext()->setContextProperty(QStringLiteral("fyreSession"), session);
    qml.load(QUrl(QStringLiteral("qrc:/starter/Main.qml")));
    if (qml.rootObjects().isEmpty()) {
        return 1;
    }

    if (auto* win = qobject_cast<QQuickWindow*>(qml.rootObjects().first())) {
        engine.environmentMonitor()->attachWindow(win);
    }

    return app.exec();
}
