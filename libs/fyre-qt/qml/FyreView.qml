import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: viewRoot

    property var engine: null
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
        textSecondary: "#a9b4db",
        textMuted: "#8c97be",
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
    readonly property var navCoord: session ? session.navigation : null
    readonly property bool reducedMotion: Boolean(session && session.reducedMotion)
    readonly property var navErrorBanner: (navCoord && navCoord.errorBanner) ? navCoord.errorBanner : ({ active: false })
    readonly property var navSheet: (navCoord && navCoord.activeSheet) ? navCoord.activeSheet : ({ active: false })
    readonly property var navCover: (navCoord && navCoord.activeFullScreenCover) ? navCoord.activeFullScreenCover : ({ active: false })
    readonly property bool lifecycleOverlayActive: Boolean(session && session.lifecycleTemplateVariant
                                                           && session.lifecycleTemplateVariant.active)
    readonly property bool showOfflineBanner: Boolean(session && session.isOffline && !lifecycleOverlayActive)
    readonly property bool showNavErrorBanner: Boolean(navErrorBanner && navErrorBanner.active && !lifecycleOverlayActive)

    clip: true

    onWidthChanged: Qt.callLater(reportViewport)
    onHeightChanged: Qt.callLater(reportViewport)
    Component.onCompleted: Qt.callLater(reportViewport)

    function reportViewport() {
        if (session && width > 0 && height > 0) {
            var dpr = Screen.devicePixelRatio > 0 ? Screen.devicePixelRatio : 1.0
            session.updateViewportMetrics(width, height, dpr, 60.0)
        }
    }

    function findNodeViewById(item, targetId) {
        if (!item || targetId <= 0) return null
        if (item.hasNodePayload !== undefined && Number(item.nodeId) === targetId) {
            return item
        }
        var kids = item.children
        if (kids && kids.length) {
            for (var i = 0; i < kids.length; ++i) {
                var found = findNodeViewById(kids[i], targetId)
                if (found) return found
            }
        }
        return null
    }

    Column {
        id: topBanners
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        spacing: 0

        // Non-blocking offline status banner
        Rectangle {
            width: parent.width
            visible: viewRoot.showOfflineBanner
            height: visible ? offlineRow.implicitHeight + 14 : 0
            color: viewRoot.theme.isDark ? "#2d2417" : "#fff6e5"
            border.width: 1
            border.color: viewRoot.theme.warning

            RowLayout {
                id: offlineRow
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                spacing: 10

                Text {
                    text: "\u29B8"
                    color: viewRoot.theme.warning
                    font.pixelSize: 13
                }
                Text {
                    Layout.fillWidth: true
                    text: "Offline — showing cached view. Will reload automatically when connection returns."
                    color: viewRoot.theme.textPrimary
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }
                Button {
                    text: "Retry"
                    onClicked: if (viewRoot.session) viewRoot.session.reload()
                    leftPadding: 10
                    rightPadding: 10
                    topPadding: 4
                    bottomPadding: 4
                    contentItem: Text {
                        text: parent.text
                        color: viewRoot.theme.accentText
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        radius: 6
                        color: viewRoot.theme.warning
                    }
                }
            }
        }

        // Non-blocking navigation error banner (FYRE-NAV-001..003), suppressed during full lifecycle overlays
        Rectangle {
            width: parent.width
            visible: viewRoot.showNavErrorBanner
            height: visible ? errRow.implicitHeight + 14 : 0
            color: viewRoot.theme.isDark ? "#2d1820" : "#ffecef"
            border.width: 1
            border.color: viewRoot.theme.danger

            RowLayout {
                id: errRow
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                spacing: 10

                Rectangle {
                    radius: 5
                    color: viewRoot.theme.danger
                    implicitWidth: errCodeTxt.implicitWidth + 10
                    implicitHeight: errCodeTxt.implicitHeight + 4

                    Text {
                        id: errCodeTxt
                        anchors.centerIn: parent
                        text: viewRoot.navErrorBanner.code ? String(viewRoot.navErrorBanner.code) : "FYRE-NAV-003"
                        color: viewRoot.theme.accentText
                        font.pixelSize: 10
                        font.weight: Font.Bold
                        font.family: "Menlo"
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: viewRoot.navErrorBanner.message ? String(viewRoot.navErrorBanner.message) : "Navigation failed."
                    color: viewRoot.theme.textPrimary
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }

                Button {
                    text: "Retry"
                    onClicked: {
                        if (viewRoot.navCoord) viewRoot.navCoord.dismissErrorBanner()
                        if (viewRoot.session) viewRoot.session.reload()
                    }
                    leftPadding: 10
                    rightPadding: 10
                    topPadding: 4
                    bottomPadding: 4
                    contentItem: Text {
                        text: parent.text
                        color: viewRoot.theme.textPrimary
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        radius: 6
                        color: viewRoot.theme.surfaceElevated
                        border.width: 1
                        border.color: viewRoot.theme.border
                    }
                }

                Button {
                    text: "\u2715"
                    onClicked: if (viewRoot.navCoord) viewRoot.navCoord.dismissErrorBanner()
                    leftPadding: 8
                    rightPadding: 8
                    topPadding: 4
                    bottomPadding: 4
                    contentItem: Text {
                        text: parent.text
                        color: viewRoot.theme.textSecondary
                        font.pixelSize: 11
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle { color: "transparent" }
                }
            }
        }
    }

    // StackView driving push/replace/popToRoot transitions without live-DOM ghost-fade
    StackView {
        id: navStack
        anchors.top: topBanners.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        clip: true
        initialItem: livePageComponent

        pushEnter: Transition {
            NumberAnimation {
                property: "opacity"
                from: viewRoot.reducedMotion ? 1.0 : 0.0
                to: 1.0
                duration: viewRoot.reducedMotion ? 0 : 120
            }
        }
        pushExit: Transition {
            PropertyAction { property: "visible"; value: false }
        }
        popEnter: Transition {
            NumberAnimation {
                property: "opacity"
                from: viewRoot.reducedMotion ? 1.0 : 0.0
                to: 1.0
                duration: viewRoot.reducedMotion ? 0 : 120
            }
        }
        popExit: Transition {
            PropertyAction { property: "visible"; value: false }
        }
        replaceEnter: Transition {
            NumberAnimation {
                property: "opacity"
                from: viewRoot.reducedMotion ? 1.0 : 0.0
                to: 1.0
                duration: viewRoot.reducedMotion ? 0 : 100
            }
        }
        replaceExit: Transition {
            PropertyAction { property: "visible"; value: false }
        }
    }

    Connections {
        target: viewRoot.navCoord
        function onNavigationChanged() {
            if (!viewRoot.navCoord || !navStack) return
            var hint = String(viewRoot.navCoord.lastTransitionHint || "none")
            if (hint === "push" || hint === "popToRoot") {
                var op = (!viewRoot.Window.window || viewRoot.reducedMotion || navStack.busy)
                         ? StackView.Immediate
                         : (hint === "push" ? StackView.PushTransition : StackView.PopTransition)
                navStack.replace(livePageComponent, {}, op)
            }
        }
    }

    Component {
        id: livePageComponent

        ScrollView {
            id: pageScroll
            contentWidth: availableWidth
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            StackView.onDeactivated: rootHostLoader.active = false
            StackView.onRemoved: rootHostLoader.active = false

            function reportPageScroll() {
                if (!viewRoot.session || Number(viewRoot.currentRootId) <= 0 || !pageScroll.contentItem) return
                var flick = pageScroll.contentItem
                if (flick.contentY === undefined) return
                viewRoot.session.reportScrollMetrics(
                    viewRoot.currentRootId,
                    flick.contentWidth,
                    flick.contentHeight,
                    flick.contentX,
                    flick.contentY,
                    pageScroll.availableWidth,
                    pageScroll.availableHeight)
            }

            function applyScrollCommand(cmd) {
                if (!cmd || !pageScroll.contentItem) return
                var flick = pageScroll.contentItem
                if (flick.contentY === undefined) return
                var maxY = Math.max(0, flick.contentHeight - pageScroll.availableHeight)
                var targetId = Number(cmd.nodeId || 0)

                if (cmd.kind === "scrollTo") {
                    if (targetId === 0 || targetId === Number(viewRoot.currentRootId)) {
                        flick.contentY = Math.max(0, Math.min(maxY, Number(cmd.y || 0)))
                    }
                } else if (cmd.kind === "scrollIntoView") {
                    var anchor = String(cmd.anchor || "nearest").toLowerCase()
                    var vpH = Math.max(1, pageScroll.availableHeight)
                    var targetY = -1
                    var targetH = 0

                    var foundItem = rootHostLoader.item ? viewRoot.findNodeViewById(rootHostLoader.item, targetId) : null
                    if (foundItem) {
                        var pt = foundItem.mapToItem(pageContent, 0, 0)
                        targetY = pt.y
                        targetH = foundItem.height
                    } else if (viewRoot.session && targetId > 0) {
                        var geom = viewRoot.session.nodeGeometry(targetId)
                        if (geom && geom.found) {
                            var mapped = pageContent.mapFromItem(null, Number(geom.x), Number(geom.y))
                            targetY = mapped.y
                            targetH = Number(geom.height || 0)
                        }
                    }

                    if (targetY >= 0) {
                        var desiredY = flick.contentY
                        if (anchor === "top" || anchor === "leading") {
                            desiredY = targetY
                        } else if (anchor === "bottom" || anchor === "trailing") {
                            desiredY = targetY + targetH - vpH
                        } else if (anchor === "center") {
                            desiredY = targetY + (targetH - vpH) * 0.5
                        } else {
                            // nearest
                            if (targetY < flick.contentY) {
                                desiredY = targetY
                            } else if (targetY + targetH > flick.contentY + vpH) {
                                desiredY = targetY + targetH - vpH
                            }
                        }
                        flick.contentY = Math.max(0, Math.min(maxY, desiredY))
                    } else {
                        if (anchor === "top" || anchor === "leading") {
                            flick.contentY = 0
                        } else if (anchor === "bottom" || anchor === "trailing") {
                            flick.contentY = maxY
                        } else if (anchor === "center") {
                            flick.contentY = maxY * 0.5
                        }
                    }
                }
                reportPageScroll()
            }

            Connections {
                target: pageScroll.contentItem
                enabled: navStack.currentItem === pageScroll
                ignoreUnknownSignals: true
                function onContentYChanged() { Qt.callLater(pageScroll.reportPageScroll) }
                function onContentXChanged() { Qt.callLater(pageScroll.reportPageScroll) }
                function onContentHeightChanged() { Qt.callLater(pageScroll.reportPageScroll) }
            }

            Connections {
                target: viewRoot.session
                enabled: navStack.currentItem === pageScroll
                function onScrollCommandChanged() {
                    if (viewRoot.session && navStack.currentItem === pageScroll) {
                        pageScroll.applyScrollCommand(viewRoot.session.latestScrollCommand)
                    }
                }
            }

            function syncGenerationIfCurrent() {
                if (navStack.currentItem !== pageScroll) return
                if (rootHostLoader.loadedGeneration >= 0
                    && rootHostLoader.loadedGeneration !== Number(viewRoot.currentGeneration)) {
                    rootHostLoader.active = false
                    rootHostLoader.active = true
                    if (pageScroll.contentItem && pageScroll.contentItem.contentY !== undefined) {
                        pageScroll.contentItem.contentY = 0
                    }
                }
            }

            Item {
                id: pageContent
                width: pageScroll.availableWidth
                implicitHeight: rootHostLoader.item ? rootHostLoader.item.implicitHeight + 44 : 120
                height: Math.max(pageScroll.availableHeight, implicitHeight)

                Loader {
                    id: rootHostLoader
                    property int loadedGeneration: -1
                    x: 24
                    y: 20
                    width: Math.max(200, parent.width - 48)
                    sourceComponent: (viewRoot.session && viewRoot.currentRootId > 0)
                                     ? rootNodeComponent
                                     : emptyStateComponent
                    onLoaded: loadedGeneration = Number(viewRoot.currentGeneration)
                }

                Connections {
                    target: viewRoot
                    enabled: navStack.currentItem === pageScroll
                    function onCurrentGenerationChanged() {
                        Qt.callLater(pageScroll.syncGenerationIfCurrent)
                    }
                }
            }
        }
    }

    Component {
        id: rootNodeComponent
        FyreNodeView {
            session: viewRoot.session
            theme: viewRoot.theme
            nodeId: viewRoot.currentRootId
            parentOrientation: "vertical"
        }
    }

    Component {
        id: emptyStateComponent
        ColumnLayout {
            spacing: 8
            Text {
                text: "No Fyre VML document loaded."
                color: viewRoot.theme.textMuted
                font.pixelSize: 14
            }
        }
    }

    // NavigationCoordinator sheet presentation (imperative open/close prevents Esc/backdrop bricking)
    Popup {
        id: navSheetPopup
        readonly property bool shouldOpen: Boolean(viewRoot.navSheet && viewRoot.navSheet.active)
        anchors.centerIn: parent
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        width: Math.min(540, Math.max(280, viewRoot.width - 48))
        height: Math.min(560, Math.max(220, viewRoot.height - 64))
        padding: 18

        function syncOpenState() {
            if (shouldOpen) {
                if (!opened) open()
            } else {
                if (opened || visible) close()
            }
        }
        onShouldOpenChanged: syncOpenState()
        Component.onCompleted: if (shouldOpen) syncOpenState()

        onClosed: {
            if (viewRoot.navCoord && shouldOpen) {
                viewRoot.navCoord.dismissSheet()
            }
        }
        background: Rectangle {
            radius: 14
            color: viewRoot.theme.surfaceElevated
            border.width: 1
            border.color: viewRoot.theme.borderFocus
        }
        contentItem: ColumnLayout {
            spacing: 12
            RowLayout {
                Layout.fillWidth: true
                Text {
                    Layout.fillWidth: true
                    text: viewRoot.navSheet.title ? String(viewRoot.navSheet.title) : "Sheet"
                    color: viewRoot.theme.textPrimary
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                }
                Button {
                    text: "\u2715"
                    onClicked: if (viewRoot.navCoord) viewRoot.navCoord.dismissSheet()
                    background: Rectangle { color: "transparent" }
                    contentItem: Text { text: parent.text; color: viewRoot.theme.textSecondary }
                }
            }
            Loader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                active: navSheetPopup.opened || navSheetPopup.visible
                sourceComponent: ScrollView {
                    clip: true
                    contentWidth: availableWidth
                    FyreNodeView {
                        width: parent.width
                        session: viewRoot.session
                        theme: viewRoot.theme
                        nodeId: 0
                        staticNodeData: viewRoot.navSheet.snapshot ? viewRoot.navSheet.snapshot : ({})
                        isFrozenSnapshot: true
                        parentOrientation: "vertical"
                    }
                }
            }
        }
    }

    // NavigationCoordinator fullScreenCover presentation (imperative open/close prevents Esc/backdrop bricking)
    Popup {
        id: navCoverPopup
        readonly property bool shouldOpen: Boolean(viewRoot.navCover && viewRoot.navCover.active)
        anchors.centerIn: parent
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        width: Math.max(280, viewRoot.width)
        height: Math.max(220, viewRoot.height)
        padding: 20

        function syncOpenState() {
            if (shouldOpen) {
                if (!opened) open()
            } else {
                if (opened || visible) close()
            }
        }
        onShouldOpenChanged: syncOpenState()
        Component.onCompleted: if (shouldOpen) syncOpenState()

        onClosed: {
            if (viewRoot.navCoord && shouldOpen) {
                viewRoot.navCoord.dismissFullScreenCover()
            }
        }
        background: Rectangle {
            color: viewRoot.theme.windowBg
        }
        contentItem: ColumnLayout {
            spacing: 12
            RowLayout {
                Layout.fillWidth: true
                Text {
                    Layout.fillWidth: true
                    text: viewRoot.navCover.title ? String(viewRoot.navCover.title) : "Full Screen Cover"
                    color: viewRoot.theme.textPrimary
                    font.pixelSize: 16
                    font.weight: Font.Bold
                }
                Button {
                    text: "Close"
                    onClicked: if (viewRoot.navCoord) viewRoot.navCoord.dismissFullScreenCover()
                    leftPadding: 12
                    rightPadding: 12
                    topPadding: 6
                    bottomPadding: 6
                    contentItem: Text { text: parent.text; color: viewRoot.theme.textPrimary; font.pixelSize: 12 }
                    background: Rectangle {
                        radius: 6
                        color: viewRoot.theme.surfaceElevated
                        border.width: 1
                        border.color: viewRoot.theme.border
                    }
                }
            }
            Loader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                active: navCoverPopup.opened || navCoverPopup.visible
                sourceComponent: ScrollView {
                    clip: true
                    contentWidth: availableWidth
                    FyreNodeView {
                        width: parent.width
                        session: viewRoot.session
                        theme: viewRoot.theme
                        nodeId: 0
                        staticNodeData: viewRoot.navCover.snapshot ? viewRoot.navCover.snapshot : ({})
                        isFrozenSnapshot: true
                        parentOrientation: "vertical"
                    }
                }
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

    // Debug-only DX overlays (never loaded in Release builds)
    Loader {
        anchors.fill: parent
        active: Boolean(viewRoot.engine && viewRoot.engine.debugDxEnabled)
        source: active ? Qt.resolvedUrl("FyreDiagnosticsOverlay.qml") : ""
        onLoaded: {
            item.engine = Qt.binding(function() { return viewRoot.engine })
            item.session = Qt.binding(function() { return viewRoot.session })
            item.theme = Qt.binding(function() { return viewRoot.theme })
        }
    }

    Loader {
        anchors.fill: parent
        active: Boolean(viewRoot.engine && viewRoot.engine.debugDxEnabled)
        source: active ? Qt.resolvedUrl("FyreNodeHighlightOverlay.qml") : ""
        onLoaded: {
            item.engine = Qt.binding(function() { return viewRoot.engine })
            item.session = Qt.binding(function() { return viewRoot.session })
            item.theme = Qt.binding(function() { return viewRoot.theme })
        }
    }
}
