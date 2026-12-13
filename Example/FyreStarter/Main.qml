import QtQuick
import QtQuick.Controls
import Fyre.Qt

ApplicationWindow {
    width: 760
    height: 520
    visible: true
    color: fyreEngine.theme.windowBg
    title: "Fyre Qt Starter"

    FyreView {
        anchors.fill: parent
        engine: fyreEngine
        session: fyreSession
        theme: fyreEngine.theme
    }
}
