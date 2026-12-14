import QtQuick

Item {
    id: highlightRoot

    property var engine: null
    property var session: null
    property var theme: ({})
    property int geomRevision: 0

    readonly property var targetNodeId: (engine && engine.debugDxEnabled && engine.highlightedNodeId)
                                        ? Number(engine.highlightedNodeId)
                                        : 0
    readonly property var nodeInfo: {
        var _r = geomRevision
        var _v = session ? session.dataVersion : 0
        return (targetNodeId > 0 && session) ? session.nodeVariant(targetNodeId) : ({})
    }
    readonly property var nodeGeom: {
        var _r = geomRevision
        var _v = session ? session.dataVersion : 0
        return (targetNodeId > 0 && session && session.nodeGeometry)
               ? session.nodeGeometry(targetNodeId)
               : ({ found: false })
    }
    readonly property bool hasBox: Boolean(nodeGeom && nodeGeom.found
                                           && Number(nodeGeom.width || 0) > 0
                                           && Number(nodeGeom.height || 0) > 0)
    readonly property point mappedOrigin: hasBox
                                          ? highlightRoot.mapFromItem(null, Number(nodeGeom.x || 0), Number(nodeGeom.y || 0))
                                          : Qt.point(0, 0)
    readonly property color highlightColor: theme && theme.warning ? theme.warning : "#e0af68"

    visible: targetNodeId > 0
    z: 135

    Connections {
        target: highlightRoot.session
        ignoreUnknownSignals: true
        function onGeometryUpdated() { highlightRoot.geomRevision++ }
        function onStateChanged() { highlightRoot.geomRevision++ }
    }

    // Real bounding box drawn directly over the highlighted node
    Rectangle {
        id: highlightBox
        visible: highlightRoot.hasBox
        x: highlightRoot.mappedOrigin.x
        y: highlightRoot.mappedOrigin.y
        width: highlightRoot.hasBox ? Number(highlightRoot.nodeGeom.width) : 0
        height: highlightRoot.hasBox ? Number(highlightRoot.nodeGeom.height) : 0
        radius: 4
        color: Qt.rgba(highlightRoot.highlightColor.r, highlightRoot.highlightColor.g, highlightRoot.highlightColor.b, 0.16)
        border.width: 2
        border.color: highlightRoot.highlightColor
    }

    // Floating tag anchored near the bounding box (or bottom-left fallback when unmeasured)
    Rectangle {
        id: labelPill
        x: highlightRoot.hasBox
           ? Math.max(8, Math.min(highlightRoot.width - width - 8, highlightBox.x))
           : 14
        y: highlightRoot.hasBox
           ? (highlightBox.y >= height + 6 ? highlightBox.y - height - 4 : Math.min(highlightRoot.height - height - 8, highlightBox.y + highlightBox.height + 4))
           : (highlightRoot.height - height - 14)
        implicitWidth: labelTxt.implicitWidth + 20
        implicitHeight: labelTxt.implicitHeight + 10
        width: implicitWidth
        height: implicitHeight
        radius: 7
        color: (theme && theme.isDark) ? "#ee1f2335" : "#eef0f4fc"
        border.width: 1.5
        border.color: highlightRoot.highlightColor

        Text {
            id: labelTxt
            anchors.centerIn: parent
            text: "Inspecting #" + highlightRoot.targetNodeId
                  + " <" + (highlightRoot.nodeInfo && highlightRoot.nodeInfo.canonicalTag
                            ? highlightRoot.nodeInfo.canonicalTag : "Node") + ">"
                  + (highlightRoot.hasBox
                     ? (" " + Math.round(Number(highlightRoot.nodeGeom.width)) + "x" + Math.round(Number(highlightRoot.nodeGeom.height)))
                     : "")
            color: highlightRoot.highlightColor
            font.pixelSize: 11
            font.weight: Font.DemiBold
            font.family: "Menlo"
        }
    }
}
