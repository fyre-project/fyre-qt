import QtQuick

Item {
    id: highlightRoot

    property var engine: null
    property var session: null
    property var theme: ({})

    readonly property var targetNodeId: (engine && engine.debugDxEnabled && engine.highlightedNodeId)
                                        ? Number(engine.highlightedNodeId)
                                        : 0
    readonly property var nodeInfo: (targetNodeId > 0 && session)
                                    ? session.nodeVariant(targetNodeId)
                                    : ({})

    visible: targetNodeId > 0
    z: 135

    Rectangle {
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: 14
        implicitWidth: labelTxt.implicitWidth + 20
        implicitHeight: labelTxt.implicitHeight + 12
        radius: 8
        color: theme.isDark ? "#ee1f2335" : "#eef0f4fc"
        border.width: 2
        border.color: theme.warning

        Text {
            id: labelTxt
            anchors.centerIn: parent
            text: "Inspecting #" + highlightRoot.targetNodeId
                  + " <" + (highlightRoot.nodeInfo && highlightRoot.nodeInfo.canonicalTag
                            ? highlightRoot.nodeInfo.canonicalTag : "Node") + ">"
            color: theme.warning
            font.pixelSize: 11
            font.weight: Font.DemiBold
            font.family: "Menlo"
        }
    }
}
