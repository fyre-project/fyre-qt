import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Fyre.Qt

ApplicationWindow {
    id: appWindow

    property bool inspectorOpen: initialInspectorOpen
    property int sourceTabIndex: 0
    property bool lifecycleBarOpen: false
    property bool copiedFeedback: false
    property bool nativeMenuBarActive: typeof hasNativeMenuBar !== "undefined" ? Boolean(hasNativeMenuBar) : false

    Shortcut {
        enabled: !appWindow.nativeMenuBarActive
        sequences: [StandardKey.Refresh, "Ctrl+R"]
        onActivated: showcase.reloadCurrent()
    }
    Shortcut {
        enabled: !appWindow.nativeMenuBarActive
        sequences: [StandardKey.Back, "Ctrl+["]
        onActivated: {
            if (activeSession && activeSession.canGoBack) {
                activeSession.goBack()
            }
        }
    }
    Shortcut {
        enabled: !appWindow.nativeMenuBarActive
        sequence: "Ctrl+I"
        onActivated: appWindow.inspectorOpen = !appWindow.inspectorOpen
    }
    Shortcut {
        enabled: !appWindow.nativeMenuBarActive
        sequences: [StandardKey.Quit, "Ctrl+Q"]
        onActivated: Qt.quit()
    }

    readonly property var theme: showcase.theme
    readonly property var activeSession: showcase.session
    readonly property string activeSourceText: {
        if (sourceTabIndex === 0) return showcase.currentVmlSource
        if (sourceTabIndex === 1) return showcase.qtVssSource
        if (sourceTabIndex === 2) return showcase.tokensVssSource
        return showcase.currentManifestJson
    }
    readonly property string activeSourceKind: {
        if (sourceTabIndex === 0) return "vml"
        if (sourceTabIndex === 3) return "json"
        return "vss"
    }

    Timer {
        id: copyResetTimer
        interval: 1400
        onTriggered: appWindow.copiedFeedback = false
    }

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
        case "shapes": return "\u25C6"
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
                                sourceSize: Qt.size(Math.round(width * Screen.devicePixelRatio), Math.round(height * Screen.devicePixelRatio))
                                asynchronous: true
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
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    spacing: 8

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

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 120
                        spacing: 8

                        Text {
                            id: routeTitleTxt
                            Layout.fillWidth: true
                            Layout.minimumWidth: 64
                            Layout.maximumWidth: implicitWidth
                            text: showcase.activeRouteTitle
                            color: theme.textPrimary
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                            maximumLineCount: 1
                        }

                        Rectangle {
                            radius: 6
                            color: theme.surfaceInput
                            border.width: 1
                            border.color: theme.border
                            Layout.maximumWidth: 132
                            implicitWidth: Math.min(132, pathTxt.implicitWidth + 14)
                            implicitHeight: 24

                            Text {
                                id: pathTxt
                                anchors.fill: parent
                                anchors.leftMargin: 7
                                anchors.rightMargin: 7
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                text: showcase.activeRoutePath
                                color: theme.accent
                                font.family: "Menlo"
                                font.pixelSize: 11
                                elide: Text.ElideMiddle
                                maximumLineCount: 1
                            }
                        }

                        Item { Layout.fillWidth: true }
                    }

                    // Telemetry pills
                    Rectangle {
                        radius: 6
                        color: theme.surfaceBg
                        border.width: 1
                        border.color: theme.border
                        implicitWidth: nodeMetric.implicitWidth + 12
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
                        implicitWidth: latMetric.implicitWidth + 12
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
                        implicitWidth: diagMetric.implicitWidth + 12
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
                        id: simBtn
                        text: "Lifecycle"
                        onClicked: appWindow.lifecycleBarOpen = !appWindow.lifecycleBarOpen
                        leftPadding: 9
                        rightPadding: 9
                        topPadding: 6
                        bottomPadding: 6
                        contentItem: Text {
                            text: simBtn.text
                            color: appWindow.lifecycleBarOpen ? theme.accentText : theme.textPrimary
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle {
                            implicitHeight: 30
                            radius: 7
                            color: appWindow.lifecycleBarOpen
                                   ? theme.warning
                                   : (simBtn.hovered ? theme.surfaceElevated : theme.surfaceBg)
                            border.width: 1
                            border.color: appWindow.lifecycleBarOpen ? theme.warning : theme.border
                        }
                    }

                    Button {
                        id: sourceBtn
                        text: "Source"
                        onClicked: appWindow.inspectorOpen = !appWindow.inspectorOpen
                        leftPadding: 10
                        rightPadding: 10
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
                        leftPadding: 10
                        rightPadding: 10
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

            // Collapsible Lifecycle & Pressure Simulator Bar
            Rectangle {
                visible: appWindow.lifecycleBarOpen
                Layout.fillWidth: true
                Layout.preferredHeight: 42
                color: theme.surfaceBg

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 6

                    Text {
                        text: "LIFECYCLE"
                        color: theme.textMuted
                        font.pixelSize: 10
                        font.weight: Font.Bold
                        font.family: "Menlo"
                    }

                    Repeater {
                        model: [
                            { label: "Online", action: "online" },
                            { label: "Offline", action: "offline" },
                            { label: "Connecting", action: "connecting" },
                            { label: "503 Error", action: "error-503" },
                            { label: "Launch", action: "launch" },
                            { label: "Mem Warn", action: "pressure-warning" },
                            { label: "Mem Crit", action: "pressure-critical" }
                        ]
                        delegate: Button {
                            text: modelData.label
                            onClicked: showcase.simulateLifecycleState(modelData.action)
                            leftPadding: 7
                            rightPadding: 7
                            topPadding: 4
                            bottomPadding: 4
                            contentItem: Text {
                                text: parent.text
                                color: theme.textPrimary
                                font.pixelSize: 11
                                font.weight: Font.Medium
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                radius: 6
                                color: parent.hovered ? theme.surfaceElevated : theme.surfaceInput
                                border.width: 1
                                border.color: theme.border
                            }
                        }
                    }

                    Item { Layout.fillWidth: true }

                    CheckBox {
                        id: reducedMotionCheck
                        readonly property bool incomingReduced: showcase.reducedMotion
                        text: "Reduced Motion"
                        Component.onCompleted: checked = incomingReduced
                        onIncomingReducedChanged: {
                            if (checked !== incomingReduced) {
                                checked = incomingReduced
                            }
                        }
                        onToggled: showcase.setReducedMotion(checked)
                        indicator: Rectangle {
                            implicitWidth: 16
                            implicitHeight: 16
                            x: reducedMotionCheck.leftPadding
                            y: (reducedMotionCheck.height - height) / 2
                            radius: 4
                            color: reducedMotionCheck.checked ? theme.accent : theme.surfaceInput
                            border.width: 1.5
                            border.color: reducedMotionCheck.checked ? theme.accent : theme.border

                            Text {
                                anchors.centerIn: parent
                                visible: reducedMotionCheck.checked
                                text: "\u2713"
                                color: theme.accentText
                                font.pixelSize: 11
                                font.weight: Font.Bold
                            }
                        }
                        contentItem: Text {
                            leftPadding: reducedMotionCheck.indicator.width + 6
                            text: reducedMotionCheck.text
                            color: theme.textSecondary
                            font.pixelSize: 11
                            verticalAlignment: Text.AlignVCenter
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
                    engine: showcase.engine
                    session: appWindow.activeSession
                    theme: appWindow.theme
                }

                // Collapsible Right-Hand Source Inspector Drawer
                Rectangle {
                    visible: appWindow.inspectorOpen
                    Layout.preferredWidth: 440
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
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 5

                                Repeater {
                                    model: [
                                        { label: "VML", mime: "text/qt+vml" },
                                        { label: "qt.vss", mime: "text/qt+vss" },
                                        { label: "tokens.vss", mime: "text/qt+vss" },
                                        { label: "Manifest", mime: "application/json" }
                                    ]
                                    delegate: Rectangle {
                                        readonly property bool tabActive: appWindow.sourceTabIndex === index
                                        implicitWidth: tabLbl.implicitWidth + 14
                                        height: 26
                                        radius: 6
                                        color: tabActive ? theme.accent : "transparent"

                                        Text {
                                            id: tabLbl
                                            anchors.centerIn: parent
                                            text: modelData.label
                                            color: parent.tabActive ? theme.accentText : theme.textSecondary
                                            font.pixelSize: 11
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

                                Button {
                                    id: copySrcBtn
                                    text: appWindow.copiedFeedback ? "Copied!" : "Copy"
                                    onClicked: {
                                        if (showcase.copySourceToClipboard(appWindow.activeSourceText)) {
                                            appWindow.copiedFeedback = true
                                            copyResetTimer.restart()
                                        }
                                    }
                                    leftPadding: 10
                                    rightPadding: 10
                                    topPadding: 4
                                    bottomPadding: 4
                                    contentItem: Text {
                                        text: copySrcBtn.text
                                        color: appWindow.copiedFeedback ? theme.success : theme.textPrimary
                                        font.pixelSize: 11
                                        font.weight: Font.DemiBold
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    background: Rectangle {
                                        radius: 6
                                        color: copySrcBtn.hovered ? theme.surfaceElevated : theme.surfaceInput
                                        border.width: 1
                                        border.color: appWindow.copiedFeedback ? theme.success : theme.border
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

                        ScrollView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true

                            RowLayout {
                                spacing: 0

                                Rectangle {
                                    Layout.fillHeight: true
                                    Layout.preferredWidth: 42
                                    color: theme.sidebarBg

                                    Text {
                                        anchors.top: parent.top
                                        anchors.right: parent.right
                                        anchors.topMargin: 12
                                        anchors.rightMargin: 8
                                        text: showcase.lineNumbersText(appWindow.activeSourceText)
                                        color: theme.textMuted
                                        font.family: "Menlo"
                                        font.pixelSize: 11
                                        horizontalAlignment: Text.AlignRight
                                    }

                                    Rectangle {
                                        anchors.top: parent.top
                                        anchors.bottom: parent.bottom
                                        anchors.right: parent.right
                                        width: 1
                                        color: theme.border
                                    }
                                }

                                TextArea {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    readOnly: true
                                    selectByMouse: true
                                    wrapMode: TextEdit.NoWrap
                                    textFormat: TextEdit.RichText
                                    color: theme.textPrimary
                                    font.family: "Menlo"
                                    font.pixelSize: 11
                                    topPadding: 12
                                    bottomPadding: 12
                                    leftPadding: 12
                                    rightPadding: 12
                                    background: Rectangle { color: theme.surfaceInput }
                                    text: showcase.highlightSourceHtml(appWindow.activeSourceText, appWindow.activeSourceKind)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
