import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: hudRoot

    property var engine: null
    property var session: null
    property var theme: ({})
    property int refreshTick: 0

    readonly property bool isVisible: Boolean(engine && engine.debugDxEnabled && engine.diagnosticsHudVisible)
    readonly property var snapshot: {
        var _t = refreshTick
        var _v = session ? session.dataVersion : 0
        return (isVisible && engine && engine.diagnosticsOverlaySnapshot)
               ? engine.diagnosticsOverlaySnapshot()
               : ({})
    }

    visible: isVisible
    z: 140

    Connections {
        target: hudRoot.session
        ignoreUnknownSignals: true
        function onStateChanged() { hudRoot.refreshTick++ }
        function onNavigationStateChanged() { hudRoot.refreshTick++ }
    }

    Connections {
        target: hudRoot.engine
        ignoreUnknownSignals: true
        function onDiagnosticsOverlayChanged() { hudRoot.refreshTick++ }
        function onTabsChanged() { hudRoot.refreshTick++ }
        function onActiveSessionChanged() { hudRoot.refreshTick++ }
    }

    Timer {
        interval: 500
        repeat: true
        running: hudRoot.isVisible
        onTriggered: hudRoot.refreshTick++
    }

    Rectangle {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 14
        width: 320
        implicitHeight: hudCol.implicitHeight + 20
        height: implicitHeight
        radius: 10
        color: theme.isDark ? "#ee14151e" : "#eef6f8fc"
        border.width: 1
        border.color: theme.accent

        ColumnLayout {
            id: hudCol
            anchors.fill: parent
            anchors.margins: 10
            spacing: 6

            RowLayout {
                Layout.fillWidth: true
                Text {
                    Layout.fillWidth: true
                    text: "FYRE DEBUG DIAGNOSTICS HUD"
                    color: theme.accent
                    font.pixelSize: 10
                    font.weight: Font.Bold
                    font.family: "Menlo"
                }
                Button {
                    text: "\u2715"
                    onClicked: if (hudRoot.engine) hudRoot.engine.diagnosticsHudVisible = false
                    implicitWidth: 22
                    implicitHeight: 22
                    background: Rectangle { color: "transparent" }
                    contentItem: Text {
                        text: parent.text
                        color: theme.textMuted
                        font.pixelSize: 11
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }

            Text {
                Layout.fillWidth: true
                text: "Tabs: " + (hudRoot.snapshot.tabCount || 0)
                      + " | Nodes: " + (hudRoot.snapshot.activeNodeCount || 0)
                      + " | Rev: " + (hudRoot.snapshot.activeRevision || 0)
                color: theme.textPrimary
                font.pixelSize: 11
                font.family: "Menlo"
            }

            Text {
                Layout.fillWidth: true
                text: "Commit: " + Number(hudRoot.snapshot.activeLastCommitMs || 0).toFixed(2) + " ms"
                      + " | Style LRU: " + (hudRoot.snapshot.styleCacheEntries || 0)
                      + " (H:" + (hudRoot.snapshot.styleCacheHits || 0)
                      + "/M:" + (hudRoot.snapshot.styleCacheMisses || 0) + ")"
                color: theme.textSecondary
                font.pixelSize: 10
                font.family: "Menlo"
            }

            Text {
                Layout.fillWidth: true
                text: "Diagnostics: " + (hudRoot.snapshot.diagnosticsEmitted || 0)
                      + " emitted (" + (hudRoot.snapshot.diagnosticsSuppressed || 0) + " deduped)"
                      + " | Img Cache: " + (hudRoot.snapshot.imageCacheEntries || 0)
                color: theme.textMuted
                font.pixelSize: 10
                font.family: "Menlo"
            }
        }
    }
}
