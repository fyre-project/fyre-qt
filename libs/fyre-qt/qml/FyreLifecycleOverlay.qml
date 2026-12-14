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
    readonly property bool isReplacePresentation: templateData && String(templateData.presentation || "") === "replace"
    readonly property var templateRoot: (templateData && templateData.root) ? templateData.root : null

    function treeHasAction(node, actionName) {
        if (!node) return false
        if (node.attrs && node.attrs.action) {
            var act = String(node.attrs.action).trim().toLowerCase()
            if (act === actionName) return true
        }
        var kids = node.children
        if (kids && kids.length) {
            for (var i = 0; i < kids.length; ++i) {
                if (treeHasAction(kids[i], actionName)) return true
            }
        }
        return false
    }

    readonly property bool templateHasRetry: treeHasAction(templateRoot, "retry") || treeHasAction(templateRoot, "reload")
    readonly property bool templateHasExit: treeHasAction(templateRoot, "back") || treeHasAction(templateRoot, "dismiss")
    readonly property bool showDismissButton: !templateHasExit
    readonly property bool showRetryButton: !templateHasRetry

    visible: isOpen
    z: 90

    Rectangle {
        anchors.fill: parent
        color: lifecycleRoot.isReplacePresentation
               ? theme.windowBg
               : (theme.isDark ? "#cc0c0d14" : "#b3eef2f9")

        MouseArea {
            anchors.fill: parent
        }
    }

    Rectangle {
        anchors.centerIn: parent
        width: lifecycleRoot.isReplacePresentation
               ? Math.min(parent.width - 36, 620)
               : Math.min(parent.width - 48, 500)
        implicitHeight: overlayCol.implicitHeight + 44
        height: implicitHeight
        radius: 14
        color: theme.surfaceElevated
        border.width: 1
        border.color: lifecycleRoot.isReplacePresentation ? theme.danger : theme.warning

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
                        color: lifecycleRoot.isReplacePresentation ? theme.danger : theme.warning
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                    }
                }

                Rectangle {
                    radius: 6
                    color: theme.surfaceBg
                    border.width: 1
                    border.color: theme.border
                    implicitWidth: presBadge.implicitWidth + 12
                    implicitHeight: presBadge.implicitHeight + 6

                    Text {
                        id: presBadge
                        anchors.centerIn: parent
                        text: lifecycleRoot.isReplacePresentation ? "REPLACE (STORE PRESERVED)" : "OVERLAY"
                        color: theme.textMuted
                        font.pixelSize: 9
                        font.weight: Font.DemiBold
                    }
                }

                Item { Layout.fillWidth: true }
            }

            Loader {
                Layout.fillWidth: true
                active: lifecycleRoot.isOpen
                sourceComponent: FyreNodeView {
                    session: lifecycleRoot.session
                    theme: lifecycleRoot.theme
                    nodeId: ""
                    staticNodeData: lifecycleRoot.templateRoot ? lifecycleRoot.templateRoot : ({})
                    parentOrientation: "vertical"
                }
            }

            RowLayout {
                visible: lifecycleRoot.showDismissButton || lifecycleRoot.showRetryButton
                Layout.fillWidth: true
                Layout.topMargin: 4
                spacing: 10

                Item { Layout.fillWidth: true }

                Button {
                    id: dismissBtn
                    visible: lifecycleRoot.showDismissButton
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
                    visible: lifecycleRoot.showRetryButton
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
