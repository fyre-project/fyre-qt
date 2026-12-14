#include "fyre/qt/fyre_qt.h"

#include <QApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>

#include <vector>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("FyreStarter"));
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    fyre::qt::FyreEngine engine;

    // Register a simple VML 2.1 document served through the local Crane mock host
    int clickCount = 0;
    engine.localMockHost()->registerRoute(
        "/",
        "<!doctype qt+vml>"
        "<vml><body>"
        "<ColumnLayout spacing=\"14\">"
        "  <Card>"
        "    <Text style=\"fontSize(22); fontWeight(Bold);\">Hello from Fyre Qt</Text>"
        "    <Text role=\"secondary\">Minimal Fyre Starter powered by VML 2.1, VSS 1.1, and Qt Quick.</Text>"
        "  </Card>"
        "  <Card>"
        "    <RowLayout spacing=\"12\">"
        "      <Button id=\"tap-btn\">Increment Counter</Button>"
        "      <Badge id=\"count-badge\" variant=\"info\">Clicks: 0</Badge>"
        "    </RowLayout>"
        "  </Card>"
        "</ColumnLayout>"
        "</body></vml>",
        true);

    fyre::qt::FyreTabSession* session = engine.openTab(QStringLiteral("/"));

    engine.localMockHost()->setInputHook([&](fyre::bridge::TabId, const fyre::bridge::InputEvent& ev) {
        if (ev.tag != fyre::bridge::InputEventTag::Activate || session == nullptr) {
            return;
        }
        const auto* node = session->store().node(ev.nodeId);
        if (node != nullptr && node->attributes.value(QStringLiteral("id")) == QLatin1StringView("tap-btn")) {
            ++clickCount;
            if (const auto* badge = session->store().findByElementId(u"count-badge")) {
                std::vector<fyre::bridge::RenderOp> ops;
                ops.push_back(fyre::bridge::RenderOp::setAttribute(
                    badge->id, "text", "Clicks: " + std::to_string(clickCount)));
                (void)engine.localMockHost()->emitOps(session->rawTabId(), ops);
            }
        }
    });

    QQmlApplicationEngine qml;
    fyre::qt::FyreEngine::registerQmlImageProvider(&qml, &engine.imageLoader());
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
