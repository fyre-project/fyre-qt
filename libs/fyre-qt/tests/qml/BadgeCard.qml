import QtQuick

Rectangle {
    property var fyreSession: null
    property string fyreNodeId: ""
    property var fyreNode: ({})
    property var fyreStyle: ({})
    property var fyreAttributes: ({})
    property var fyreTheme: ({})
    property string badgeLabel: fyreAttributes.label || "badge"

    implicitWidth: 120
    implicitHeight: 36
    color: "#334455"
    radius: 6

    Text {
        anchors.centerIn: parent
        text: parent.badgeLabel
        color: "#ffffff"
    }
}
