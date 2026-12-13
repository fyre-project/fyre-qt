import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Fyre.Qt

ApplicationWindow {
    id: appWindow

    property bool inspectorOpen: initialInspectorOpen
    property int sourceTabIndex: 0

    readonly property var theme: showcase.theme
    readonly property var activeSession: showcase.session

    width: initialWindowWidth
    height: initialWindowHeight
    minimumWidth: 960
    minimumHeight: 620
    visible: true
    color: theme.windowBg
    title: "Fyre Qt — " + showcase.activeRouteTitle + " (" + showcase.theme.name + ")"

    function iconForRoute(name) {
        switch (String(name || "")) {
        case "bolt": return "\u26A1"
        case "desktop": return "\u25A2"
        case "palette": return "\u25C8"
        case "font": return "Aa"
        case "sliders": return "\u2699"
        case "terminal": return ">_"
        case "gauge": return "\u25CE"
        case "layers": return "\u2630"
        case "folder": return "\u25E7"
        case "play": return "\u25B6"
        case "image": return "\u25A3"
        case "compass": return "\u2726"
        case "offline": return "\u29B8"
        case "shield": return "\u26E8"
        case "sparkle": return "\u2605"
        default: return "\u25CF"
        }
    }

    function shortThemeLabel(id, fullName) {
        if (id === "system-light") return "Light"
        return fullName
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // =====================================================================
        // LEFT NAVIGATION RAIL (Omarchy 4 / Hyprland Sidebar)
        // =====================================================================
        Rectangle {
            id: sidebar
            Layout.preferredWidth: 256
            Layout.fillHeight: true
            color: theme.sidebarBg

            ColumnLayout {
                anchors.fill: parent
                spacing: 0

                // Brand header
                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 58

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 16
                        anchors.rightMargin: 16
                        spacing: 12

                        Rectangle {
                            implicitWidth: 36
                            implicitHeight: 36
                            radius: 9
                            color: "#0B0C12"
                            border.width: 1
                            border.color: theme.isDark ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(11, 12, 18, 0.18)

                            Image {
                                anchors.centerIn: parent
                                width: 28
                                height: 28
                                source: "qrc:/fyre/showcase/resources/fyre-mark.png"
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                                mipmap: true
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1

                            Text {
                                text: "Fyre Qt"
                                color: theme.textPrimary
                                font.pixelSize: 15
                                font.weight: Font.Bold
                            }
                            Text {
                                text: "Omarchy 4 • Qt 6.12"
                                color: theme.textMuted
                                font.pixelSize: 11
                            }
                        }

                        Rectangle {
                            width: 8
                            height: 8
                            radius: 4
                            color: activeSession && activeSession.connectionState === "connected"
                                   ? theme.success
                                   : (activeSession && activeSession.connectionState === "error"
                                      ? theme.danger
                                      : theme.warning)
                        }
                    }

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        height: 1
                        color: theme.border
                    }
                }

                // Route list
                ListView {
                    id: routeList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    topMargin: 8
                    bottomMargin: 8
                    leftMargin: 10
                    rightMargin: 10
                    spacing: 2
                    model: showcase.routes

                    section.property: "section"
                    section.delegate: Item {
                        width: routeList.width - 20
                        height: 22

                        Text {
                            anchors.left: parent.left
                            anchors.leftMargin: 8
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: 3
                            text: section
                            color: theme.textMuted
                            font.pixelSize: 10
                            font.weight: Font.Bold
                            font.letterSpacing: 1.0
                        }
                    }

                    delegate: Item {
                        id: routeRow
                        readonly property var itemData: modelData
                        readonly property bool isActive: showcase.activeRoutePath === itemData.path
                                                         || showcase.activeRoutePath.indexOf(itemData.path + "/") === 0
                        width: routeList.width - 20
                        height: 29

                        Rectangle {
                            id: pillBg
                            anchors.fill: parent
                            radius: 8
                            color: routeRow.isActive
                                   ? theme.accentSoft
                                   : (rowArea.containsMouse ? theme.surfaceBg : "transparent")
                            border.width: routeRow.isActive ? 1 : 0
                            border.color: routeRow.isActive ? theme.borderFocus : "transparent"

                            Rectangle {
                                visible: routeRow.isActive
                                width: 3
                                height: 18
                                radius: 1.5
                                anchors.left: parent.left
                                anchors.leftMargin: 4
                                anchors.verticalCenter: parent.verticalCenter
                                color: theme.accent
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 10
                                spacing: 9

                                Text {
                                    Layout.preferredWidth: 18
                                    horizontalAlignment: Text.AlignHCenter
                                    text: appWindow.iconForRoute(routeRow.itemData.icon)
                                    color: routeRow.isActive ? theme.accent : theme.textMuted
                                    font.pixelSize: 11
                                    font.weight: Font.Bold
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: routeRow.itemData.title
                                    color: routeRow.isActive ? theme.textPrimary : theme.textSecondary
                                    font.pixelSize: 13
                                    font.weight: routeRow.isActive ? Font.DemiBold : Font.Normal
                                    elide: Text.ElideRight
                                }
                            }

                            MouseArea {
                                id: rowArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: showcase.selectRoute(routeRow.itemData.path)
                            }
                        }
                    }
                }

                // Bottom Omarchy Theme Switcher
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: themeBox.implicitHeight + 24
                    color: theme.sidebarBg

                    Rectangle {
                        anchors.top: parent.top
                        anchors.left: parent.left
                        anchors.right: parent.right
                        height: 1
                        color: theme.border
                    }

                    ColumnLayout {
                        id: themeBox
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                Layout.fillWidth: true
                                text: "OMARCHY THEME"
                                color: theme.textMuted
                                font.pixelSize: 10
                                font.weight: Font.Bold
                                font.letterSpacing: 1.0
                            }
                            Text {
                                text: theme.isDark ? "DARK" : "LIGHT"
                                color: theme.accent
                                font.pixelSize: 10
                                font.weight: Font.Bold
                            }
                        }

                        GridLayout {
                            Layout.fillWidth: true
                            columns: 2
                            columnSpacing: 6
                            rowSpacing: 6

                            Repeater {
                                model: showcase.availableThemes
                                delegate: Rectangle {
                                    id: themePill
                                    readonly property var pal: modelData
                                    readonly property bool selected: showcase.themeId === pal.id
                                    Layout.fillWidth: true
                                    height: 28
                                    radius: 7
                                    color: selected
                                           ? theme.accentSoft
                                           : (tMouse.containsMouse ? theme.surfaceBg : theme.surfaceInput)
                                    border.width: 1
                                    border.color: selected ? theme.accent : theme.border

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 8
                                        anchors.rightMargin: 8
                                        spacing: 6

                                        Rectangle {
                                            width: 8
                                            height: 8
                                            radius: 4
                                            color: themePill.pal.accent
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            text: appWindow.shortThemeLabel(themePill.pal.id, themePill.pal.name)
                                            color: themePill.selected ? theme.textPrimary : theme.textSecondary
                                            font.pixelSize: 11
                                            font.weight: themePill.selected ? Font.DemiBold : Font.Normal
                                            elide: Text.ElideRight
                                        }
                                    }

                                    MouseArea {
                                        id: tMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: showcase.setTheme(themePill.pal.id)
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // Right rail divider
            Rectangle {
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.right: parent.right
                width: 1
                color: theme.border
            }
        }

        // =====================================================================
        // MAIN WORKSPACE (Top Bar + Live FyreView + Collapsible Source Inspector)
        // =====================================================================
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // Top Header Bar
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 60
                color: theme.sidebarBg

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 18
                    anchors.rightMargin: 18
                    spacing: 10

                    Button {
                        id: backBtn
                        enabled: activeSession ? activeSession.canGoBack : false
                        text: "\u2190"
                        onClicked: {
                            if (activeSession) activeSession.goBack()
                        }
                        contentItem: Text {
                            text: backBtn.text
                            color: backBtn.enabled ? theme.textPrimary : theme.textMuted
                            font.pixelSize: 14
                            font.weight: Font.Bold
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle {
                            implicitWidth: 32
                            implicitHeight: 32
                            radius: 7
                            color: backBtn.hovered && backBtn.enabled ? theme.surfaceElevated : theme.surfaceBg
                            border.width: 1
                            border.color: theme.border
                        }
                    }

                    Text {
                        text: showcase.activeRouteTitle
                        color: theme.textPrimary
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }

                    Rectangle {
                        radius: 6
                        color: theme.surfaceInput
                        border.width: 1
                        border.color: theme.border
                        implicitWidth: pathTxt.implicitWidth + 16
                        implicitHeight: 24

                        Text {
                            id: pathTxt
                            anchors.centerIn: parent
                            text: showcase.activeRoutePath
                            color: theme.accent
                            font.family: "Menlo"
                            font.pixelSize: 11
                        }
                    }

                    Item { Layout.fillWidth: true }

                    // Telemetry pills
                    Rectangle {
                        radius: 6
                        color: theme.surfaceBg
                        border.width: 1
                        border.color: theme.border
                        implicitWidth: nodeMetric.implicitWidth + 14
                        implicitHeight: 26

                        Text {
                            id: nodeMetric
                            anchors.centerIn: parent
                            text: "nodes " + (activeSession ? activeSession.nodeCount : 0)
                            color: theme.textSecondary
                            font.family: "Menlo"
                            font.pixelSize: 11
                        }
                    }

                    Rectangle {
                        radius: 6
                        color: theme.surfaceBg
                        border.width: 1
                        border.color: theme.border
                        implicitWidth: latMetric.implicitWidth + 14
                        implicitHeight: 26

                        Text {
                            id: latMetric
                            anchors.centerIn: parent
                            text: showcase.lastCommitMs.toFixed(2) + " ms"
                            color: theme.info
                            font.family: "Menlo"
                            font.pixelSize: 11
                        }
                    }

                    Rectangle {
                        readonly property int diagCnt: activeSession ? activeSession.diagnosticCount : 0
                        radius: 6
                        color: theme.surfaceBg
                        border.width: 1
                        border.color: diagCnt === 0 ? theme.border : theme.warning
                        implicitWidth: diagMetric.implicitWidth + 14
                        implicitHeight: 26

                        Text {
                            id: diagMetric
                            anchors.centerIn: parent
                            text: "diag " + parent.diagCnt
                            color: parent.diagCnt === 0 ? theme.success : theme.warning
                            font.family: "Menlo"
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                        }
                    }

                    Button {
                        id: sourceBtn
                        text: "Source"
                        onClicked: appWindow.inspectorOpen = !appWindow.inspectorOpen
                        leftPadding: 12
                        rightPadding: 12
                        topPadding: 6
                        bottomPadding: 6
                        contentItem: Text {
                            text: sourceBtn.text
                            color: appWindow.inspectorOpen ? theme.accentText : theme.textPrimary
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle {
                            implicitHeight: 30
                            radius: 7
                            color: appWindow.inspectorOpen
                                   ? theme.accent
                                   : (sourceBtn.hovered ? theme.surfaceElevated : theme.surfaceBg)
                            border.width: 1
                            border.color: appWindow.inspectorOpen ? theme.accent : theme.border
                        }
                    }

                    Button {
                        id: reloadBtn
                        text: "\u21BB Reload"
                        onClicked: showcase.reloadCurrent()
                        leftPadding: 12
                        rightPadding: 12
                        topPadding: 6
                        bottomPadding: 6
                        contentItem: Text {
                            text: reloadBtn.text
                            color: theme.textPrimary
                            font.pixelSize: 12
                            font.weight: Font.Medium
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle {
                            implicitHeight: 30
                            radius: 7
                            color: reloadBtn.hovered ? theme.surfaceElevated : theme.surfaceBg
                            border.width: 1
                            border.color: theme.border
                        }
                    }
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: theme.border
                }
            }

            // Stage + Collapsible Source Inspector
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                FyreView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    session: appWindow.activeSession
                    theme: appWindow.theme
                }

                // Collapsible Right-Hand Source Inspector Drawer
                Rectangle {
                    visible: appWindow.inspectorOpen
                    Layout.preferredWidth: 400
                    Layout.fillHeight: true
                    color: theme.sidebarBg

                    Rectangle {
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        anchors.left: parent.left
                        width: 1
                        color: theme.border
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 1
                        spacing: 0

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 46
                            color: theme.surfaceBg

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                spacing: 6

                                Repeater {
                                    model: [
                                        { label: "VML", mime: "text/qt+vml" },
                                        { label: "qt.vss", mime: "text/qt+vss" },
                                        { label: "tokens.vss", mime: "text/qt+vss" }
                                    ]
                                    delegate: Rectangle {
                                        readonly property bool tabActive: appWindow.sourceTabIndex === index
                                        implicitWidth: tabLbl.implicitWidth + 18
                                        height: 28
                                        radius: 6
                                        color: tabActive ? theme.accent : "transparent"

                                        Text {
                                            id: tabLbl
                                            anchors.centerIn: parent
                                            text: modelData.label
                                            color: parent.tabActive ? theme.accentText : theme.textSecondary
                                            font.pixelSize: 12
                                            font.weight: parent.tabActive ? Font.DemiBold : Font.Normal
                                        }

                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: appWindow.sourceTabIndex = index
                                        }
                                    }
                                }

                                Item { Layout.fillWidth: true }

                                Text {
                                    text: appWindow.sourceTabIndex === 0 ? "text/qt+vml" : "text/qt+vss"
                                    color: theme.textMuted
                                    font.family: "Menlo"
                                    font.pixelSize: 10
                                }
                            }

                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                height: 1
                                color: theme.border
                            }
                        }

                        ScrollView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true

                            TextArea {
                                readOnly: true
                                selectByMouse: true
                                wrapMode: TextEdit.NoWrap
                                color: theme.textPrimary
                                font.family: "Menlo"
                                font.pixelSize: 11
                                padding: 14
                                background: Rectangle { color: theme.surfaceInput }
                                text: {
                                    if (appWindow.sourceTabIndex === 0) return showcase.currentVmlSource
                                    if (appWindow.sourceTabIndex === 1) return showcase.qtVssSource
                                    return showcase.tokensVssSource
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
