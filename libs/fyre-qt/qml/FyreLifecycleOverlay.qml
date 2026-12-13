import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: lifecycleRoot

    required property var session
    required property var theme

    readonly property var templateData: session && session.lifecycleTemplateVariant
                                        ? session.lifecycleTemplateVariant
                                        : ({ active: false })
    readonly property bool isOpen: Boolean(templateData && templateData.active)

    visible: isOpen
    z: 90

    Rectangle {
        anchors.fill: parent
        color: theme.isDark ? "#cc0c0d14" : "#b3eef2f9"

        MouseArea {
            anchors.fill: parent
        }
    }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width - 48, 500)
        implicitHeight: overlayCol.implicitHeight + 44
        height: implicitHeight
        radius: 14
        color: theme.surfaceElevated
        border.width: 1
        border.color: theme.warning

        ColumnLayout {
            id: overlayCol
            anchors.fill: parent
            anchors.margins: 22
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Rectangle {
                    radius: 6
                    color: theme.accentSoft
                    implicitWidth: tierBadge.implicitWidth + 14
                    implicitHeight: tierBadge.implicitHeight + 6

                    Text {
                        id: tierBadge
                        anchors.centerIn: parent
                        text: "LIFECYCLE • " + (lifecycleRoot.templateData.tier
                                                ? String(lifecycleRoot.templateData.tier).toUpperCase()
                                                : "BUILT-IN")
                        color: theme.accent
                        font.pixelSize: 10
                        font.weight: Font.Bold
                    }
                }

                Rectangle {
                    radius: 6
                    color: theme.surfaceBg
                    border.width: 1
                    border.color: theme.border
                    implicitWidth: kindBadge.implicitWidth + 14
                    implicitHeight: kindBadge.implicitHeight + 6

                    Text {
                        id: kindBadge
                        anchors.centerIn: parent
                        text: lifecycleRoot.templateData.kind
                              ? String(lifecycleRoot.templateData.kind).toUpperCase()
                              : "DISCONNECTED"
                        color: theme.warning
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                    }
                }

                Item { Layout.fillWidth: true }
            }

            FyreNodeView {
                Layout.fillWidth: true
                session: lifecycleRoot.session
                theme: lifecycleRoot.theme
                nodeId: 0
                staticNodeData: lifecycleRoot.templateData && lifecycleRoot.templateData.root
                                ? lifecycleRoot.templateData.root
                                : ({})
                parentOrientation: "vertical"
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 4
                spacing: 10

                Item { Layout.fillWidth: true }

                Button {
                    id: dismissBtn
                    text: "Dismiss"
                    onClicked: lifecycleRoot.session.triggerLifecycleAction("dismiss")
                    leftPadding: 14
                    rightPadding: 14
                    topPadding: 8
                    bottomPadding: 8
                    contentItem: Text {
                        text: dismissBtn.text
                        color: theme.textSecondary
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        radius: 8
                        color: dismissBtn.hovered ? theme.surfaceBg : "transparent"
                        border.width: 1
                        border.color: theme.border
                    }
                }

                Button {
                    id: retryBtn
                    text: "Retry Connection"
                    onClicked: lifecycleRoot.session.triggerLifecycleAction("retry")
                    leftPadding: 16
                    rightPadding: 16
                    topPadding: 8
                    bottomPadding: 8
                    contentItem: Text {
                        text: retryBtn.text
                        color: theme.accentText
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        radius: 8
                        color: retryBtn.hovered ? theme.accentHover : theme.accent
                    }
                }
            }
        }
    }
}
