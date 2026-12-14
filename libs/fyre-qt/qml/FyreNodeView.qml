import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: nodeRoot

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
    property var nodeId: 0
    property var staticNodeData: null
    property string parentOrientation: "vertical"
    property bool isFrozenSnapshot: false

    readonly property bool hasNodePayload: (session !== null && Number(nodeId) > 0) || (staticNodeData !== null)

    // Reactive lookup keyed on session.dataVersion so atomic ops update in-place without recreating delegates!
    readonly property var nodeData: {
        if (session && Number(nodeId) > 0 && !isFrozenSnapshot) {
            var _v = session.dataVersion
            return session.nodeVariant(nodeId)
        }
        return staticNodeData ? staticNodeData : ({})
    }

    function resolveThemeColorToken(raw) {
        var s = String(raw || "")
        if (s === "theme:primary") return theme.textPrimary
        if (s === "theme:secondary") return theme.textSecondary
        if (s === "theme:accent") return theme.accent
        return s
    }

    function resolveStyleWithTheme(rawStyle) {
        if (!rawStyle) return ({})
        var needsMap = false
        var keys = ["color", "background", "borderColor", "fillColor", "strokeColor", "strokeBorderColor"]
        for (var i = 0; i < keys.length; ++i) {
            var v = rawStyle[keys[i]]
            if (typeof v === "string" && v.indexOf("theme:") === 0) {
                needsMap = true
                break
            }
        }
        if (!needsMap) return rawStyle
        var copy = {}
        for (var prop in rawStyle) {
            copy[prop] = rawStyle[prop]
        }
        for (var j = 0; j < keys.length; ++j) {
            var k = keys[j]
            if (typeof copy[k] === "string" && copy[k].indexOf("theme:") === 0) {
                copy[k] = resolveThemeColorToken(copy[k])
            }
        }
        return copy
    }

    readonly property bool effectiveFrozen: isFrozenSnapshot || Boolean(nodeData && nodeData.isFrozenSnapshot)
    readonly property bool canDispatchEvents: !effectiveFrozen && Boolean(session && Number(nodeId) > 0)
    readonly property bool reducedMotion: Boolean(session && session.reducedMotion)

    readonly property string nodeKind: nodeData && nodeData.kind ? String(nodeData.kind) : "element"
    readonly property string rawTag: nodeData && nodeData.tag ? String(nodeData.tag) : ""
    readonly property string canonicalTag: nodeData && nodeData.canonicalTag ? String(nodeData.canonicalTag) : rawTag
    readonly property string builtInKind: nodeData && nodeData.builtInKind ? String(nodeData.builtInKind) : ""
    readonly property string customQmlUrl: nodeData && nodeData.qmlUrl ? String(nodeData.qmlUrl) : ""
    readonly property bool isUnknownTag: Boolean(nodeData && nodeData.unknownTag)
    readonly property string displayText: nodeData && nodeData.displayText !== undefined ? String(nodeData.displayText) : ""
    readonly property var attrs: nodeData && nodeData.attrs ? nodeData.attrs : ({})
    readonly property var style: resolveStyleWithTheme(nodeData && nodeData.style ? nodeData.style : ({}))
    readonly property var aria: nodeData && nodeData.aria ? nodeData.aria : ({})
    readonly property var styleEvents: (style && style.events) ? style.events : ({})
    readonly property var styleBindings: (style && style.bindings) ? style.bindings : ({})
    readonly property bool nodeFocused: Boolean(nodeData && nodeData.isFocused)
    readonly property var staticChildren: (staticNodeData && staticNodeData.children) ? staticNodeData.children : []

    readonly property real marginTop: style.hasMargins ? Number(style.marginTop) : 0
    readonly property real marginRight: style.hasMargins ? Number(style.marginRight) : 0
    readonly property real marginBottom: style.hasMargins ? Number(style.marginBottom) : 0
    readonly property real marginLeft: style.hasMargins ? Number(style.marginLeft) : 0

    readonly property bool isBlockElement: {
        if (nodeData && nodeData.isBlockElement !== undefined) {
            return Boolean(nodeData.isBlockElement)
        }
        return isUnknownTag
    }

    readonly property bool isTextWrappingTag: {
        if (nodeKind === "text") return true
        if (nodeData && nodeData.isTextWrapping !== undefined) {
            return Boolean(nodeData.isTextWrapping)
        }
        return false
    }

    readonly property bool isZeroSizeOverlayTag: builtInKind === "modal" || builtInKind === "fontFace"
    readonly property bool nodeVisible: style.visible !== undefined ? Boolean(style.visible) : true

    visible: nodeVisible
    opacity: style.hasOpacity ? Number(style.opacity) : 1.0
    scale: style.hasScale ? Number(style.scale) : 1.0
    rotation: style.hasRotation ? Number(style.rotation) : 0.0
    z: style.hasZIndex ? Number(style.zIndex) : 0.0
    clip: Boolean(style.clip)

    transform: Translate {
        x: nodeRoot.style.hasOffset ? Number(nodeRoot.style.offsetX) : 0
        y: nodeRoot.style.hasOffset ? Number(nodeRoot.style.offsetY) : 0
    }

    // WAI-ARIA -> Qt Accessible bridge
    Accessible.role: resolveAccessibleRole(aria && aria.role ? String(aria.role) : "")
    Accessible.name: aria && aria.label ? String(aria.label) : displayText
    Accessible.description: aria && aria.description ? String(aria.description) : ""
    Accessible.ignored: Boolean(aria && aria.hidden)
    Accessible.checked: Boolean(aria && aria.checked)
    Accessible.checkable: builtInKind === "switch" || builtInKind === "checkBox"
                          || builtInKind === "radioButton" || builtInKind === "disclosureGroup"
    Accessible.focused: nodeFocused || activeFocus

    function resolveAccessibleRole(roleName) {
        var r = String(roleName || "").toLowerCase()
        switch (r) {
        case "button": return Accessible.Button
        case "textbox": return Accessible.EditableText
        case "checkbox": case "switch": return Accessible.CheckBox
        case "radio": return Accessible.RadioButton
        case "slider": return Accessible.Slider
        case "spinbutton": return Accessible.SpinBox
        case "combobox": return Accessible.ComboBox
        case "progressbar": case "meter": return Accessible.ProgressBar
        case "link": return Accessible.Link
        case "dialog": return Accessible.Dialog
        case "img": return Accessible.Graphic
        case "list": return Accessible.List
        case "table": return Accessible.Table
        case "separator": return Accessible.Separator
        case "status": return Accessible.AlertMessage
        case "text": return Accessible.StaticText
        case "menu": return Accessible.PopupMenu
        case "tab": return Accessible.PageTab
        case "tablist": return Accessible.PageTabList
        case "group": case "navigation": case "region": case "form": case "document": return Accessible.Grouping
        default: return Accessible.NoRole
        }
    }

    implicitWidth: {
        if (isZeroSizeOverlayTag) return 0
        if (style.hasWidth) return Number(style.width) + marginLeft + marginRight
        if (isTextWrappingTag
            && (parentOrientation === "vertical" || parentOrientation === "box" || parentOrientation === "grid")) {
            return marginLeft + marginRight
        }
        var itemW = (customQmlUrl !== "" && customViewLoader.item)
                    ? customViewLoader.item.implicitWidth
                    : (contentLoader.item ? contentLoader.item.implicitWidth : 0)
        return itemW + marginLeft + marginRight
    }
    implicitHeight: {
        if (isZeroSizeOverlayTag) return 0
        if (style.hasHeight) return Number(style.height) + marginTop + marginBottom
        var itemH = (customQmlUrl !== "" && customViewLoader.item)
                    ? customViewLoader.item.implicitHeight
                    : (contentLoader.item ? contentLoader.item.implicitHeight : 0)
        return itemH + marginTop + marginBottom
    }

    Layout.fillWidth: {
        if (isZeroSizeOverlayTag) return false
        if (style.hasFillWidth) return Boolean(style.fillWidth)
        if (attrs.fillWidth === "true" || attrs.fill === "true") return true
        if (attrs.fillWidth === "false") return false
        if (style.hasWidth) return false
        if (builtInKind === "spacer") return parentOrientation === "horizontal"
        if (parentOrientation === "grid") return true
        if (parentOrientation === "vertical" || parentOrientation === "box") {
            return isBlockElement || isTextWrappingTag
        }
        return false
    }

    Layout.fillHeight: {
        if (isZeroSizeOverlayTag) return false
        if (style.hasFillHeight) return Boolean(style.fillHeight)
        if (attrs.fillHeight === "true") return true
        if (builtInKind === "spacer") return parentOrientation === "vertical"
        return false
    }

    Layout.preferredWidth: style.hasWidth ? Number(style.width) + marginLeft + marginRight : -1
    Layout.preferredHeight: style.hasHeight ? Number(style.height) + marginTop + marginBottom : -1
    Layout.minimumWidth: style.minWidth !== undefined && Number(style.minWidth) >= 0 ? Number(style.minWidth) : -1
    Layout.minimumHeight: style.minHeight !== undefined && Number(style.minHeight) >= 0 ? Number(style.minHeight) : -1
    Layout.maximumWidth: style.maxWidth !== undefined && Number(style.maxWidth) >= 0 ? Number(style.maxWidth) : Number.POSITIVE_INFINITY
    Layout.maximumHeight: style.maxHeight !== undefined && Number(style.maxHeight) >= 0 ? Number(style.maxHeight) : Number.POSITIVE_INFINITY

    Layout.alignment: {
        var al = style.alignment ? String(style.alignment) : (attrs.alignment ? String(attrs.alignment).toLowerCase() : "")
        if (al === "center") return Qt.AlignHCenter | Qt.AlignVCenter
        if (al === "right") return Qt.AlignRight | Qt.AlignVCenter
        if (al === "left") return Qt.AlignLeft | Qt.AlignVCenter
        if (al === "top") return Qt.AlignTop
        if (al === "bottom") return Qt.AlignBottom
        if (parentOrientation === "grid") return Qt.AlignTop
        if (parentOrientation === "horizontal") return Qt.AlignVCenter
        return Qt.AlignTop | Qt.AlignLeft
    }

    // Incremental ListModel preserving child delegate identity across atomic commits (insert/remove/move, never clear!).
    ListModel {
        id: childModel
    }

    function syncChildModel() {
        var isLive = Boolean(session && Number(nodeId) > 0 && !effectiveFrozen)
        if (isLive) {
            var ids = (nodeData && nodeData.childIds) ? nodeData.childIds : []
            var desiredSet = {}
            for (var t = 0; t < ids.length; ++t) {
                desiredSet[Number(ids[t])] = true
            }

            // Pass 1: Remove deleted or static rows backwards so indices remain valid
            for (var i = childModel.count - 1; i >= 0; --i) {
                var row = childModel.get(i)
                if (row.isStatic || !desiredSet[Number(row.childNodeId)]) {
                    childModel.remove(i, 1)
                }
            }

            // Pass 2: Align order in-place using move() / insert() to preserve existing sibling delegates
            for (var targetIdx = 0; targetIdx < ids.length; ++targetIdx) {
                var wantId = Number(ids[targetIdx])
                if (targetIdx < childModel.count && Number(childModel.get(targetIdx).childNodeId) === wantId) {
                    continue
                }
                var existingIdx = -1
                for (var k = targetIdx + 1; k < childModel.count; ++k) {
                    if (Number(childModel.get(k).childNodeId) === wantId) {
                        existingIdx = k
                        break
                    }
                }
                if (existingIdx >= 0) {
                    childModel.move(existingIdx, targetIdx, 1)
                } else {
                    childModel.insert(targetIdx, { childNodeId: wantId, isStatic: false, staticIdx: -1 })
                }
            }

            // Trim any unexpected extras
            while (childModel.count > ids.length) {
                childModel.remove(childModel.count - 1, 1)
            }
        } else {
            var kids = staticChildren
            var needReset = false
            for (var s = 0; s < childModel.count; ++s) {
                if (!childModel.get(s).isStatic) {
                    needReset = true
                    break
                }
            }
            if (needReset) {
                childModel.clear()
            }
            while (childModel.count > kids.length) {
                childModel.remove(childModel.count - 1, 1)
            }
            for (var c = childModel.count; c < kids.length; ++c) {
                childModel.append({ childNodeId: 0, isStatic: true, staticIdx: c })
            }
        }
    }

    property string lastReportedGeomKey: ""

    function reportGeometryDeferred() {
        if (!canDispatchEvents || width <= 0 || height <= 0) return
        var pt = mapToItem(null, 0, 0)
        var gk = Math.round(pt.x) + "," + Math.round(pt.y) + "," + Math.round(width) + "," + Math.round(height) + "," + (visible ? "1" : "0")
        if (gk === lastReportedGeomKey) return
        lastReportedGeomKey = gk
        session.reportNodeGeometry(
            nodeId,
            pt.x,
            pt.y,
            width,
            height,
            visible,
            z,
            displayText)
    }

    function isDirectFocusOwner() {
        if (!activeFocus) return false
        var w = Window.window
        if (!w || !w.activeFocusItem) return false
        var fi = w.activeFocusItem
        if (fi === nodeRoot) return true
        var cur = fi
        while (cur && cur !== nodeRoot) {
            if (cur.hasNodePayload !== undefined && cur !== nodeRoot) {
                return false
            }
            cur = cur.parent
        }
        return cur === nodeRoot
    }

    onNodeDataChanged: syncChildModel()
    onXChanged: if (canDispatchEvents) Qt.callLater(reportGeometryDeferred)
    onYChanged: if (canDispatchEvents) Qt.callLater(reportGeometryDeferred)
    onWidthChanged: if (canDispatchEvents) Qt.callLater(reportGeometryDeferred)
    onHeightChanged: if (canDispatchEvents) Qt.callLater(reportGeometryDeferred)
    onVisibleChanged: if (canDispatchEvents) Qt.callLater(reportGeometryDeferred)

    onNodeFocusedChanged: {
        if (nodeFocused && canDispatchEvents) {
            var target = (customQmlUrl !== "" && customViewLoader.item) ? customViewLoader.item : contentLoader.item
            if (target && typeof target.forceActiveFocus === "function") {
                target.forceActiveFocus()
            } else {
                nodeRoot.forceActiveFocus()
            }
        }
    }

    Component.onCompleted: {
        syncChildModel()
        if (canDispatchEvents) {
            Qt.callLater(reportGeometryDeferred)
            if (styleEvents && styleEvents.onAppear) {
                session.dispatchCustomEvent(nodeId, String(styleEvents.onAppear), {})
            }
            if (styleEvents && styleEvents.task) {
                session.dispatchCustomEvent(nodeId, String(styleEvents.task), {})
            }
        }
    }

    Component.onDestruction: {
        if (canDispatchEvents) {
            session.removeNodeGeometry(nodeId)
            if (styleEvents && styleEvents.onDisappear) {
                session.dispatchCustomEvent(nodeId, String(styleEvents.onDisappear), {})
            }
        }
    }

    // Hover & keyboard event forwarding (zero double-dispatch, zero N× ancestor bubbling)
    HoverHandler {
        enabled: nodeRoot.canDispatchEvents
        onHoveredChanged: {
            if (!nodeRoot.canDispatchEvents) return
            nodeRoot.session.setHover(nodeRoot.nodeId, hovered)
            if (nodeRoot.styleEvents && nodeRoot.styleEvents.onHover) {
                nodeRoot.session.dispatchCustomEvent(
                    nodeRoot.nodeId,
                    String(nodeRoot.styleEvents.onHover),
                    { hovered: hovered })
            }
        }
    }

    TapHandler {
        id: tapModHandler
        enabled: nodeRoot.canDispatchEvents
                 && Boolean(nodeRoot.styleEvents && (nodeRoot.styleEvents.onTapGesture || nodeRoot.styleEvents.onLongPressGesture))
        onTapped: {
            if (!nodeRoot.canDispatchEvents) return
            if (nodeRoot.styleEvents && nodeRoot.styleEvents.onTapGesture) {
                var needCount = Number(nodeRoot.styleEvents.onTapGestureCount || 1)
                if (tapCount >= needCount) {
                    nodeRoot.session.dispatchCustomEvent(
                        nodeRoot.nodeId,
                        String(nodeRoot.styleEvents.onTapGesture),
                        { tapCount: tapCount })
                }
            }
        }
        onLongPressed: {
            if (!nodeRoot.canDispatchEvents) return
            if (nodeRoot.styleEvents && nodeRoot.styleEvents.onLongPressGesture) {
                nodeRoot.session.dispatchCustomEvent(
                    nodeRoot.nodeId,
                    String(nodeRoot.styleEvents.onLongPressGesture),
                    {})
            }
        }
    }

    Keys.onPressed: function(event) {
        if (!nodeRoot.canDispatchEvents || !nodeRoot.isDirectFocusOwner()) return
        nodeRoot.session.dispatchKeyEvent(
            nodeRoot.nodeId,
            event.text || String(event.key),
            String(event.key),
            true,
            event.modifiers)
    }

    Keys.onReleased: function(event) {
        if (!nodeRoot.canDispatchEvents || !nodeRoot.isDirectFocusOwner()) return
        nodeRoot.session.dispatchKeyEvent(
            nodeRoot.nodeId,
            event.text || String(event.key),
            String(event.key),
            false,
            event.modifiers)
    }

    function attrStr(key, fallback) {
        if (attrs && attrs[key] !== undefined && attrs[key] !== null) {
            return String(attrs[key])
        }
        return fallback
    }

    function attrBool(key, fallback) {
        if (!attrs || attrs[key] === undefined) return fallback
        var v = String(attrs[key]).toLowerCase()
        if (v === "true" || v === "1" || v === "yes") return true
        if (v === "false" || v === "0" || v === "no") return false
        return fallback
    }

    function attrNum(key, fallback) {
        if (!attrs || attrs[key] === undefined) return fallback
        var n = Number(attrs[key])
        return isNaN(n) ? fallback : n
    }

    function effectiveSpacing(fallback) {
        if (style.hasSpacing && Number(style.spacing) >= 0) return Number(style.spacing)
        return attrNum("spacing", fallback)
    }

    function childNodeInfoAt(idx) {
        if (idx < 0 || idx >= childModel.count) return ({})
        var row = childModel.get(idx)
        if (row.isStatic) {
            return (staticChildren && idx < staticChildren.length) ? staticChildren[idx] : ({})
        }
        if (session && Number(row.childNodeId) > 0) {
            var _v = session.dataVersion
            return session.nodeVariant(row.childNodeId)
        }
        return ({})
    }

    function iconGlyph(name) {
        var k = String(name || "").toLowerCase()
        switch (k) {
        case "rocket": return "\u27A4"
        case "sparkle": case "sparkles": return "\u2726"
        case "check": case "check-circle": return "\u2713"
        case "warning": case "alert": return "\u26A0"
        case "error": case "x": return "\u2715"
        case "offline": case "wifi-off": return "\u29B8"
        case "terminal": case "code": return ">_"
        case "palette": return "\u25C8"
        case "layers": return "\u2630"
        case "sliders": return "\u2699"
        case "play": return "\u25B6"
        case "image": case "photo": return "\u25A3"
        case "compass": return "\u25CE"
        case "shield": return "\u26E8"
        case "gauge": case "bolt": return "\u26A1"
        case "desktop": case "monitor": return "\u25A2"
        case "font": return "Aa"
        case "bell": return "\u25C9"
        case "star": return "\u2605"
        case "heart": return "\u2665"
        case "folder": case "tray": return "\u25E7"
        case "refresh": case "reload": return "\u21BB"
        case "back": return "\u2190"
        case "arrow-right": return "\u2192"
        case "lock": return "\u25A0"
        case "info": return "i"
        case "shapes": case "graphics": return "\u25C6"
        default: return "\u25CF"
        }
    }

    function resolveVariantAccent(variant) {
        var v = String(variant || "").toLowerCase()
        if (v === "success") return theme.success
        if (v === "warning") return theme.warning
        if (v === "danger" || v === "error") return theme.danger
        if (v === "info") return theme.info
        return theme.accent
    }

    // Dynamic custom QML component loader with FYRE-VIEW-001 fault isolation
    Loader {
        id: customViewLoader
        anchors.fill: parent
        anchors.topMargin: nodeRoot.marginTop
        anchors.rightMargin: nodeRoot.marginRight
        anchors.bottomMargin: nodeRoot.marginBottom
        anchors.leftMargin: nodeRoot.marginLeft
        active: nodeRoot.hasNodePayload && nodeRoot.customQmlUrl !== ""
        source: active ? nodeRoot.customQmlUrl : ""

        onStatusChanged: {
            if (status === Loader.Error) {
                if (nodeRoot.session && Number(nodeRoot.nodeId) > 0) {
                    nodeRoot.session.reportViewLoadError(
                        nodeRoot.nodeId,
                        nodeRoot.rawTag,
                        "Failed to load QML component from " + nodeRoot.customQmlUrl)
                }
            } else if (status === Loader.Ready && item) {
                if (item.hasOwnProperty("session")) item.session = Qt.binding(function() { return nodeRoot.session })
                if (item.hasOwnProperty("theme")) item.theme = Qt.binding(function() { return nodeRoot.theme })
                if (item.hasOwnProperty("nodeId")) item.nodeId = Qt.binding(function() { return nodeRoot.nodeId })
                if (item.hasOwnProperty("nodeData")) item.nodeData = Qt.binding(function() { return nodeRoot.nodeData })
                if (item.hasOwnProperty("attrs")) item.attrs = Qt.binding(function() { return nodeRoot.attrs })
                if (item.hasOwnProperty("style")) item.style = Qt.binding(function() { return nodeRoot.style })
                if (item.hasOwnProperty("displayText")) item.displayText = Qt.binding(function() { return nodeRoot.displayText })
            }
        }
    }

    // Built-in component loader backed by singleton FyreNodeTemplates (also fault-isolation fallback)
    Loader {
        id: contentLoader
        readonly property var hostNode: nodeRoot
        readonly property var hostChildModel: childModel
        anchors.fill: parent
        anchors.topMargin: nodeRoot.marginTop
        anchors.rightMargin: nodeRoot.marginRight
        anchors.bottomMargin: nodeRoot.marginBottom
        anchors.leftMargin: nodeRoot.marginLeft
        active: nodeRoot.hasNodePayload
                && (nodeRoot.customQmlUrl === "" || customViewLoader.status === Loader.Error)
        sourceComponent: !active
                         ? null
                         : ((nodeRoot.customQmlUrl !== "" && customViewLoader.status === Loader.Error)
                            ? FyreNodeTemplates.faultComponent()
                            : FyreNodeTemplates.componentFor(nodeRoot.nodeKind, nodeRoot.isUnknownTag, nodeRoot.builtInKind))
    }

    // $binding-driven modifier presentation (sheet / alert / popover / fullScreenCover)
    Loader {
        id: bindingOverlayLoader
        active: nodeRoot.hasNodePayload
                && Boolean(nodeRoot.styleBindings
                           && (nodeRoot.styleBindings.sheet || nodeRoot.styleBindings.alert
                               || nodeRoot.styleBindings.popover || nodeRoot.styleBindings.fullScreenCover))
        sourceComponent: Item {
            id: bindHost
            readonly property var activeBind: nodeRoot.styleBindings.sheet
                                              || nodeRoot.styleBindings.alert
                                              || nodeRoot.styleBindings.popover
                                              || nodeRoot.styleBindings.fullScreenCover
                                              || ({})
            readonly property string bindAttr: activeBind.attributeName
                                               ? String(activeBind.attributeName)
                                               : (activeBind.attr ? String(activeBind.attr) : "")
            readonly property string bindKind: activeBind.kind
                                               ? String(activeBind.kind)
                                               : (nodeRoot.styleBindings.sheet ? "sheet"
                                                  : (nodeRoot.styleBindings.alert ? "alert"
                                                     : (nodeRoot.styleBindings.popover ? "popover" : "fullScreenCover")))
            readonly property string bindEventName: activeBind.eventName
                                                    ? String(activeBind.eventName)
                                                    : (bindKind + ":dismiss")
            readonly property string bindTitle: activeBind.title
                                                ? String(activeBind.title)
                                                : nodeRoot.attrStr("title", bindKind.toUpperCase())
            readonly property string contentSlotName: activeBind.contentSlot ? String(activeBind.contentSlot) : ""
            readonly property string actionsSlotName: activeBind.actionsSlot ? String(activeBind.actionsSlot) : ""
            readonly property bool presented: bindAttr !== "" && nodeRoot.attrBool(bindAttr, false)

            function syncOpenState() {
                if (presented) {
                    if (!bindPopup.opened) bindPopup.open()
                } else {
                    if (bindPopup.opened || bindPopup.visible) bindPopup.close()
                }
            }

            onPresentedChanged: syncOpenState()
            Component.onCompleted: if (presented) syncOpenState()

            Popup {
                id: bindPopup
                parent: bindHost.Overlay.overlay ? bindHost.Overlay.overlay : bindHost
                anchors.centerIn: parent
                modal: bindHost.bindKind !== "popover"
                focus: true
                closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
                width: bindHost.bindKind === "fullScreenCover"
                       ? (parent ? parent.width : 640)
                       : Math.min(440, Math.max(260, (parent ? parent.width : 640) - 48))
                padding: 18

                onClosed: {
                    if (bindHost.presented && nodeRoot.canDispatchEvents && bindHost.bindAttr !== "") {
                        nodeRoot.session.updateBinding(nodeRoot.nodeId, bindHost.bindAttr, false, bindHost.bindEventName)
                    }
                }
                background: Rectangle {
                    radius: bindHost.bindKind === "fullScreenCover" ? 0 : 12
                    color: nodeRoot.theme.surfaceElevated
                    border.width: 1
                    border.color: nodeRoot.theme.borderFocus
                }
                contentItem: ColumnLayout {
                    spacing: 12
                    Text {
                        text: bindHost.bindTitle
                        color: nodeRoot.theme.textPrimary
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                    }
                    Text {
                        visible: bindHost.contentSlotName === ""
                        text: nodeRoot.attrStr("message", nodeRoot.displayText)
                        color: nodeRoot.theme.textSecondary
                        font.pixelSize: 13
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                    Repeater {
                        model: (bindHost.contentSlotName !== "" || bindHost.actionsSlotName !== "") ? childModel : null
                        delegate: FyreChildSlot {
                            readonly property var info: nodeRoot.childNodeInfoAt(index)
                            readonly property string slotName: info && info.templateSlot ? String(info.templateSlot) : ""
                            visible: (bindHost.contentSlotName !== "" && slotName === bindHost.contentSlotName)
                                     || (bindHost.actionsSlotName !== "" && slotName === bindHost.actionsSlotName)
                            Layout.fillWidth: true
                            session: nodeRoot.session
                            theme: nodeRoot.theme
                            nodeId: model.isStatic ? 0 : model.childNodeId
                            staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                            parentOrientation: "vertical"
                            isFrozenSnapshot: nodeRoot.effectiveFrozen
                        }
                    }
                    Button {
                        id: bindDismissBtn
                        text: "Dismiss"
                        Layout.alignment: Qt.AlignRight
                        onClicked: bindPopup.close()
                        leftPadding: 14
                        rightPadding: 14
                        topPadding: 7
                        bottomPadding: 7
                        contentItem: Text {
                            text: bindDismissBtn.text
                            color: nodeRoot.theme.accentText
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle {
                            radius: 7
                            color: bindDismissBtn.hovered ? nodeRoot.theme.accentHover : nodeRoot.theme.accent
                        }
                    }
                }
            }
        }
    }
}
