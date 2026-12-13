import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: viewRoot

    property var session: null
    property var theme: ({
        isDark: true,
        windowBg: "#1a1b26",
        sidebarBg: "#14151e",
        surfaceBg: "#1f2335",
        surfaceElevated: "#24283b",
        surfaceInput: "#16161e",
        border: "#2f3549",
        borderFocus: "#7aa2f7",
        textPrimary: "#c0caf5",
        textSecondary: "#9aa5ce",
        textMuted: "#565f89",
        accent: "#7aa2f7",
        accentHover: "#89b4fa",
        accentText: "#131520",
        accentSoft: "#222b49",
        success: "#9ece6a",
        warning: "#e0af68",
        danger: "#f7768e",
        info: "#7dcfff"
    })

    readonly property var currentRootId: session ? session.rootNodeId : 0
    readonly property var currentGeneration: session ? session.rootGeneration : 0

    clip: true

    ScrollView {
        id: pageScroll
        anchors.fill: parent
        contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

        Item {
            width: pageScroll.availableWidth
            implicitHeight: rootHostLoader.item ? rootHostLoader.item.implicitHeight + 44 : 120
            height: Math.max(pageScroll.availableHeight, implicitHeight)

            Loader {
                id: rootHostLoader
                x: 24
                y: 20
                width: Math.max(200, parent.width - 48)
                sourceComponent: (viewRoot.session && viewRoot.currentRootId > 0) ? rootNodeComponent : emptyStateComponent
            }

            Connections {
                target: viewRoot.session
                function onStateChanged() {
                    if (rootHostLoader.item && rootHostLoader.item.trackedGeneration !== undefined
                        && rootHostLoader.item.trackedGeneration !== viewRoot.currentGeneration) {
                        rootHostLoader.active = false
                        rootHostLoader.active = true
                    }
                }
            }
        }
    }

    Component {
        id: rootNodeComponent
        FyreNodeView {
            property var trackedGeneration: viewRoot.currentGeneration
            session: viewRoot.session
            theme: viewRoot.theme
            nodeId: viewRoot.currentRootId
            parentOrientation: "vertical"
        }
    }

    Component {
        id: emptyStateComponent
        ColumnLayout {
            property var trackedGeneration: -1
            spacing: 8
            Text {
                text: "No Fyre VML document loaded."
                color: viewRoot.theme.textMuted
                font.pixelSize: 14
            }
        }
    }

    FyreLifecycleOverlay {
        anchors.fill: parent
        session: viewRoot.session
        theme: viewRoot.theme
    }

    FyreDialogOverlay {
        anchors.fill: parent
        session: viewRoot.session
        theme: viewRoot.theme
    }
}
