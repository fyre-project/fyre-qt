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
    property var nodeId: 0
    property var staticNodeData: null
    property string parentOrientation: "vertical"

    // Reactive lookup keyed on session.dataVersion so atomic ops update in-place without recreating delegates!
    readonly property var nodeData: {
        if (session && Number(nodeId) > 0) {
            var _v = session.dataVersion
            return session.nodeVariant(nodeId)
        }
        return staticNodeData ? staticNodeData : ({})
    }

    readonly property string nodeKind: nodeData && nodeData.kind ? String(nodeData.kind) : "element"
    readonly property string rawTag: nodeData && nodeData.tag ? String(nodeData.tag) : ""
    readonly property string canonicalTag: nodeData && nodeData.canonicalTag ? String(nodeData.canonicalTag) : rawTag
    readonly property bool isUnknownTag: Boolean(nodeData && nodeData.unknownTag)
    readonly property string displayText: nodeData && nodeData.displayText !== undefined ? String(nodeData.displayText) : ""
    readonly property var attrs: nodeData && nodeData.attrs ? nodeData.attrs : ({})
    readonly property var style: nodeData && nodeData.style ? nodeData.style : ({})
    readonly property var staticChildren: (staticNodeData && staticNodeData.children) ? staticNodeData.children : []

    readonly property real marginTop: style.hasMargins ? Number(style.marginTop) : 0
    readonly property real marginRight: style.hasMargins ? Number(style.marginRight) : 0
    readonly property real marginBottom: style.hasMargins ? Number(style.marginBottom) : 0
    readonly property real marginLeft: style.hasMargins ? Number(style.marginLeft) : 0

    readonly property bool isBlockElement: {
        var t = canonicalTag
        return t === "ColumnLayout" || t === "VStack" || t === "RowLayout" || t === "HStack"
            || t === "GridLayout" || t === "Flow" || t === "ScrollView"
            || t === "Card" || t === "ElevatedCard" || t === "OutlinedCard"
            || t === "Surface" || t === "Frame" || t === "Box" || t === "Rectangle" || t === "Group"
            || t === "Divider" || t === "ProgressBar" || t === "TextField" || t === "PasswordField"
            || t === "TextArea" || t === "Slider" || t === "TabBar" || t === "Markdown"
            || t === "Code" || t === "AnimatedVisibility" || t === "body" || t === "vml"
            || isUnknownTag
    }

    readonly property bool isTextWrappingTag: {
        var t = canonicalTag
        return t === "Text" || t === "Label" || t === "Markdown" || nodeKind === "text"
    }

    readonly property bool nodeVisible: style.visible !== undefined ? Boolean(style.visible) : true
    visible: nodeVisible
    opacity: style.hasOpacity ? Number(style.opacity) : 1.0
    scale: style.hasScale ? Number(style.scale) : 1.0
    rotation: style.hasRotation ? Number(style.rotation) : 0.0
    clip: Boolean(style.clip)

    implicitWidth: {
        if (style.hasWidth) return Number(style.width) + marginLeft + marginRight
        return (contentLoader.item ? contentLoader.item.implicitWidth : 0) + marginLeft + marginRight
    }
    implicitHeight: {
        if (canonicalTag === "Modal" || canonicalTag === "Sheet") return 0
        if (style.hasHeight) return Number(style.height) + marginTop + marginBottom
        return (contentLoader.item ? contentLoader.item.implicitHeight : 0) + marginTop + marginBottom
    }

    Layout.fillWidth: {
        if (canonicalTag === "Modal" || canonicalTag === "Sheet") return false
        if (style.hasFillWidth) return Boolean(style.fillWidth)
        if (attrs.fillWidth === "true" || attrs.fill === "true") return true
        if (attrs.fillWidth === "false") return false
        if (style.hasWidth) return false
        if (canonicalTag === "Spacer") return parentOrientation === "horizontal"
        if (parentOrientation === "grid") return true
        if (parentOrientation === "vertical" || parentOrientation === "box") {
            return isBlockElement || isTextWrappingTag
        }
        return false
    }

    Layout.fillHeight: {
        if (canonicalTag === "Modal" || canonicalTag === "Sheet") return false
        if (style.hasFillHeight) return Boolean(style.fillHeight)
        if (attrs.fillHeight === "true") return true
        if (canonicalTag === "Spacer") return parentOrientation === "vertical"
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

    // Incremental ListModel preserving child delegate identity across atomic commits.
    ListModel {
        id: childModel
    }

    function syncChildModel() {
        var isLive = Boolean(session && Number(nodeId) > 0)
        if (isLive) {
            var ids = (nodeData && nodeData.childIds) ? nodeData.childIds : []
            var same = (ids.length === childModel.count)
            if (same) {
                for (var i = 0; i < ids.length; ++i) {
                    if (Number(childModel.get(i).childNodeId) !== Number(ids[i])) {
                        same = false
                        break
                    }
                }
            }
            if (!same) {
                childModel.clear()
                for (var j = 0; j < ids.length; ++j) {
                    childModel.append({ childNodeId: Number(ids[j]), isStatic: false, staticIdx: -1 })
                }
            }
        } else {
            var kids = staticChildren
            if (kids.length !== childModel.count) {
                childModel.clear()
                for (var k = 0; k < kids.length; ++k) {
                    childModel.append({ childNodeId: 0, isStatic: true, staticIdx: k })
                }
            }
        }
    }

    onNodeDataChanged: syncChildModel()
    Component.onCompleted: syncChildModel()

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
        case "image": return "\u25A3"
        case "compass": return "\u25CE"
        case "shield": return "\u26E8"
        case "gauge": case "bolt": return "\u26A1"
        case "desktop": case "monitor": return "\u25A2"
        case "font": return "Aa"
        case "bell": return "\u25C9"
        case "star": return "\u2605"
        case "heart": return "\u2665"
        case "folder": return "\u25E7"
        case "refresh": case "reload": return "\u21BB"
        case "back": return "\u2190"
        case "arrow-right": return "\u2192"
        case "lock": return "\u25A0"
        case "info": return "i"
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

    function resolveComponentForTag() {
        if (nodeKind === "text") return textComp
        if (nodeKind === "fragment") return columnComp
        if (isUnknownTag) return unknownTagComp

        switch (canonicalTag) {
        case "ColumnLayout":
        case "VStack":
        case "body":
        case "vml":
        case "Group":
            return columnComp
        case "RowLayout":
        case "HStack":
            return rowComp
        case "GridLayout":
            return gridComp
        case "Flow":
            return flowComp
        case "ScrollView":
            return scrollViewComp
        case "Spacer":
            return spacerComp
        case "Divider":
            return dividerComp
        case "Rectangle":
        case "Card":
        case "ElevatedCard":
        case "OutlinedCard":
        case "Surface":
        case "Frame":
        case "Box":
            return cardComp
        case "Text":
        case "Label":
            return textComp
        case "Markdown":
            return markdownComp
        case "Badge":
        case "Tag":
            return badgeComp
        case "Code":
            return codeComp
        case "Button":
        case "TonalButton":
        case "OutlinedButton":
        case "TextButton":
        case "IconButton":
            return buttonComp
        case "TextField":
        case "PasswordField":
            return textFieldComp
        case "TextArea":
            return textAreaComp
        case "Switch":
            return switchComp
        case "CheckBox":
            return checkBoxComp
        case "RadioButton":
            return radioButtonComp
        case "Slider":
            return sliderComp
        case "SpinBox":
            return spinBoxComp
        case "TabBar":
            return tabBarComp
        case "TabButton":
            return tabButtonComp
        case "ProgressBar":
            return progressBarComp
        case "BusyIndicator":
            return busyIndicatorComp
        case "Image":
            return imageComp
        case "Icon":
            return iconComp
        case "AnimatedBox":
            return animatedBoxComp
        case "PhaseAnimator":
            return phaseAnimatorComp
        case "AnimatedCounter":
            return animatedCounterComp
        case "AnimatedVisibility":
            return animatedVisibilityComp
        case "Link":
            return linkComp
        case "Modal":
        case "Sheet":
            return modalComp
        default:
            return unknownTagComp
        }
    }

    readonly property string componentKey: nodeKind + ":" + (isUnknownTag ? "__unknown__" : canonicalTag)

    Loader {
        id: contentLoader
        anchors.fill: parent
        anchors.topMargin: nodeRoot.marginTop
        anchors.rightMargin: nodeRoot.marginRight
        anchors.bottomMargin: nodeRoot.marginBottom
        anchors.leftMargin: nodeRoot.marginLeft
        sourceComponent: nodeRoot.resolveComponentForTag()
    }

    // -------------------------------------------------------------------------
    // LAYOUTS
    // -------------------------------------------------------------------------
    Component {
        id: columnComp
        Item {
            implicitWidth: col.implicitWidth + (nodeRoot.style.hasPadding ? Number(nodeRoot.style.padLeft) + Number(nodeRoot.style.padRight) : 0)
            implicitHeight: col.implicitHeight + (nodeRoot.style.hasPadding ? Number(nodeRoot.style.padTop) + Number(nodeRoot.style.padBottom) : 0)

            Rectangle {
                anchors.fill: parent
                visible: nodeRoot.style.hasBackground || nodeRoot.style.hasBorder
                color: nodeRoot.style.hasBackground ? nodeRoot.style.background : "transparent"
                radius: nodeRoot.style.hasRadius ? Number(nodeRoot.style.radius) : 0
                border.width: nodeRoot.style.hasBorder ? Number(nodeRoot.style.borderWidth) : 0
                border.color: nodeRoot.style.hasBorder && nodeRoot.style.borderColor !== ""
                              ? nodeRoot.style.borderColor
                              : nodeRoot.theme.border
            }

            ColumnLayout {
                id: col
                anchors.fill: parent
                anchors.topMargin: nodeRoot.style.hasPadding ? Number(nodeRoot.style.padTop) : 0
                anchors.rightMargin: nodeRoot.style.hasPadding ? Number(nodeRoot.style.padRight) : 0
                anchors.bottomMargin: nodeRoot.style.hasPadding ? Number(nodeRoot.style.padBottom) : 0
                anchors.leftMargin: nodeRoot.style.hasPadding ? Number(nodeRoot.style.padLeft) : 0
                spacing: nodeRoot.effectiveSpacing(12)

                Repeater {
                    model: childModel
                    delegate: FyreChildSlot {
                        session: nodeRoot.session
                        theme: nodeRoot.theme
                        nodeId: model.isStatic ? 0 : model.childNodeId
                        staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                        parentOrientation: "vertical"
                    }
                }
            }
        }
    }

    Component {
        id: rowComp
        Item {
            implicitWidth: row.implicitWidth + (nodeRoot.style.hasPadding ? Number(nodeRoot.style.padLeft) + Number(nodeRoot.style.padRight) : 0)
            implicitHeight: row.implicitHeight + (nodeRoot.style.hasPadding ? Number(nodeRoot.style.padTop) + Number(nodeRoot.style.padBottom) : 0)

            Rectangle {
                anchors.fill: parent
                visible: nodeRoot.style.hasBackground || nodeRoot.style.hasBorder
                color: nodeRoot.style.hasBackground ? nodeRoot.style.background : "transparent"
                radius: nodeRoot.style.hasRadius ? Number(nodeRoot.style.radius) : 0
                border.width: nodeRoot.style.hasBorder ? Number(nodeRoot.style.borderWidth) : 0
                border.color: nodeRoot.style.hasBorder && nodeRoot.style.borderColor !== ""
                              ? nodeRoot.style.borderColor
                              : nodeRoot.theme.border
            }

            RowLayout {
                id: row
                anchors.fill: parent
                anchors.topMargin: nodeRoot.style.hasPadding ? Number(nodeRoot.style.padTop) : 0
                anchors.rightMargin: nodeRoot.style.hasPadding ? Number(nodeRoot.style.padRight) : 0
                anchors.bottomMargin: nodeRoot.style.hasPadding ? Number(nodeRoot.style.padBottom) : 0
                anchors.leftMargin: nodeRoot.style.hasPadding ? Number(nodeRoot.style.padLeft) : 0
                spacing: nodeRoot.effectiveSpacing(10)

                Repeater {
                    model: childModel
                    delegate: FyreChildSlot {
                        session: nodeRoot.session
                        theme: nodeRoot.theme
                        nodeId: model.isStatic ? 0 : model.childNodeId
                        staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                        parentOrientation: "horizontal"
                    }
                }
            }
        }
    }

    Component {
        id: gridComp
        GridLayout {
            columns: Math.max(1, Math.round(nodeRoot.attrNum("columns", 2)))
            columnSpacing: nodeRoot.attrNum("columnSpacing", nodeRoot.effectiveSpacing(12))
            rowSpacing: nodeRoot.attrNum("rowSpacing", nodeRoot.effectiveSpacing(12))

            Repeater {
                model: childModel
                delegate: FyreChildSlot {
                    session: nodeRoot.session
                    theme: nodeRoot.theme
                    nodeId: model.isStatic ? 0 : model.childNodeId
                    staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                    parentOrientation: "grid"
                }
            }
        }
    }

    Component {
        id: flowComp
        Flow {
            spacing: nodeRoot.effectiveSpacing(8)

            Repeater {
                model: childModel
                delegate: FyreChildSlot {
                    session: nodeRoot.session
                    theme: nodeRoot.theme
                    nodeId: model.isStatic ? 0 : model.childNodeId
                    staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                    parentOrientation: "flow"
                }
            }
        }
    }

    Component {
        id: scrollViewComp
        ScrollView {
            id: innerScroll
            implicitWidth: 320
            implicitHeight: nodeRoot.style.hasHeight ? Number(nodeRoot.style.height) : nodeRoot.attrNum("height", 260)
            contentWidth: availableWidth
            clip: true

            ColumnLayout {
                width: innerScroll.availableWidth
                spacing: nodeRoot.effectiveSpacing(10)

                Repeater {
                    model: childModel
                    delegate: FyreChildSlot {
                        session: nodeRoot.session
                        theme: nodeRoot.theme
                        nodeId: model.isStatic ? 0 : model.childNodeId
                        staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                        parentOrientation: "vertical"
                    }
                }
            }
        }
    }

    Component {
        id: spacerComp
        Item {
            implicitWidth: nodeRoot.attrNum("size", 8)
            implicitHeight: nodeRoot.attrNum("size", 8)
        }
    }

    Component {
        id: dividerComp
        Rectangle {
            readonly property bool isVert: nodeRoot.attrStr("orientation", "horizontal").toLowerCase() === "vertical"
            implicitWidth: isVert ? 1 : 40
            implicitHeight: isVert ? 24 : 1
            color: nodeRoot.style.hasColor ? nodeRoot.style.color : nodeRoot.theme.border
        }
    }

    Component {
        id: cardComp
        Rectangle {
            readonly property bool isElevated: nodeRoot.canonicalTag === "ElevatedCard"
            readonly property bool isOutlined: nodeRoot.canonicalTag === "OutlinedCard" || nodeRoot.canonicalTag === "Frame"
            readonly property bool isPlainRect: nodeRoot.canonicalTag === "Rectangle" || nodeRoot.canonicalTag === "Box"
            readonly property real pTop: nodeRoot.style.hasPadding ? Number(nodeRoot.style.padTop) : (isPlainRect ? 12 : 16)
            readonly property real pRight: nodeRoot.style.hasPadding ? Number(nodeRoot.style.padRight) : (isPlainRect ? 12 : 18)
            readonly property real pBottom: nodeRoot.style.hasPadding ? Number(nodeRoot.style.padBottom) : (isPlainRect ? 12 : 16)
            readonly property real pLeft: nodeRoot.style.hasPadding ? Number(nodeRoot.style.padLeft) : (isPlainRect ? 12 : 18)

            implicitWidth: cardCol.implicitWidth + pLeft + pRight
            implicitHeight: cardCol.implicitHeight + pTop + pBottom

            color: {
                if (nodeRoot.style.hasBackground) return nodeRoot.style.background
                if (isOutlined) return "transparent"
                if (isElevated) return nodeRoot.theme.surfaceElevated
                return nodeRoot.theme.surfaceBg
            }
            radius: nodeRoot.style.hasRadius ? Number(nodeRoot.style.radius) : (isPlainRect ? 8 : 12)
            border.width: nodeRoot.style.hasBorder ? Number(nodeRoot.style.borderWidth) : (isPlainRect ? 0 : 1)
            border.color: nodeRoot.style.hasBorder && nodeRoot.style.borderColor !== ""
                          ? nodeRoot.style.borderColor
                          : (isElevated ? nodeRoot.theme.borderFocus : nodeRoot.theme.border)

            ColumnLayout {
                id: cardCol
                anchors.fill: parent
                anchors.topMargin: parent.pTop
                anchors.rightMargin: parent.pRight
                anchors.bottomMargin: parent.pBottom
                anchors.leftMargin: parent.pLeft
                spacing: nodeRoot.effectiveSpacing(10)

                Repeater {
                    model: childModel
                    delegate: FyreChildSlot {
                        session: nodeRoot.session
                        theme: nodeRoot.theme
                        nodeId: model.isStatic ? 0 : model.childNodeId
                        staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                        parentOrientation: "box"
                    }
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // TEXT & TYPOGRAPHY
    // -------------------------------------------------------------------------
    Component {
        id: textComp
        Text {
            id: txtItem
            readonly property bool wantsCustomFamily: (nodeRoot.style.hasFontFamily && nodeRoot.style.fontFamily !== "")
                                                      || Boolean(nodeRoot.style.fontMono)
                                                      || nodeRoot.attrBool("mono", false)
            readonly property string requestedFamily: (nodeRoot.style.hasFontFamily && nodeRoot.style.fontFamily !== "")
                                                      ? String(nodeRoot.style.fontFamily)
                                                      : "Menlo"
            text: nodeRoot.displayText
            textFormat: Text.PlainText
            color: {
                if (nodeRoot.style.hasColor) return nodeRoot.style.color
                var role = nodeRoot.attrStr("role", "").toLowerCase()
                if (role === "muted") return nodeRoot.theme.textMuted
                if (role === "secondary") return nodeRoot.theme.textSecondary
                if (role === "accent") return nodeRoot.theme.accent
                if (role === "success") return nodeRoot.theme.success
                if (role === "warning") return nodeRoot.theme.warning
                if (role === "danger") return nodeRoot.theme.danger
                return nodeRoot.theme.textPrimary
            }
            font.pixelSize: nodeRoot.style.hasFontSize
                            ? Number(nodeRoot.style.fontSize)
                            : nodeRoot.attrNum("fontSize", 14)
            font.weight: nodeRoot.style.hasFontWeight
                         ? Number(nodeRoot.style.fontWeight)
                         : (nodeRoot.attrStr("weight", "") === "bold" ? Font.Bold : Font.Normal)
            font.italic: Boolean(nodeRoot.style.fontItalic) || nodeRoot.attrBool("italic", false)
            wrapMode: (nodeRoot.parentOrientation === "vertical" || nodeRoot.parentOrientation === "box" || nodeRoot.parentOrientation === "grid")
                      ? Text.WordWrap
                      : Text.NoWrap
            lineHeight: 1.32
            horizontalAlignment: {
                var al = nodeRoot.style.alignment ? String(nodeRoot.style.alignment) : nodeRoot.attrStr("alignment", "").toLowerCase()
                if (al === "center") return Text.AlignHCenter
                if (al === "right") return Text.AlignRight
                return Text.AlignLeft
            }

            Binding {
                target: txtItem
                property: "font.family"
                value: txtItem.requestedFamily
                when: txtItem.wantsCustomFamily
            }
        }
    }

    Component {
        id: markdownComp
        Text {
            id: mdItem
            text: nodeRoot.displayText
            textFormat: Text.MarkdownText
            color: nodeRoot.style.hasColor ? nodeRoot.style.color : nodeRoot.theme.textPrimary
            linkColor: nodeRoot.theme.accent
            font.pixelSize: nodeRoot.style.hasFontSize ? Number(nodeRoot.style.fontSize) : 14
            wrapMode: Text.WordWrap
            lineHeight: 1.4

            Binding {
                target: mdItem
                property: "font.family"
                value: String(nodeRoot.style.fontFamily)
                when: Boolean(nodeRoot.style.hasFontFamily && nodeRoot.style.fontFamily !== "")
            }
        }
    }

    Component {
        id: badgeComp
        Rectangle {
            readonly property string variant: nodeRoot.attrStr("variant", "accent").toLowerCase()
            readonly property color fgCol: {
                if (nodeRoot.style.hasColor) return nodeRoot.style.color
                if (variant === "muted" || variant === "neutral") return nodeRoot.theme.textSecondary
                return nodeRoot.resolveVariantAccent(variant)
            }
            implicitWidth: badgeText.implicitWidth + 18
            implicitHeight: badgeText.implicitHeight + 8
            radius: nodeRoot.style.hasRadius ? Number(nodeRoot.style.radius) : 999
            color: {
                if (nodeRoot.style.hasBackground) return nodeRoot.style.background
                if (variant === "muted" || variant === "neutral") return nodeRoot.theme.surfaceElevated
                return Qt.rgba(fgCol.r, fgCol.g, fgCol.b, nodeRoot.theme.isDark ? 0.18 : 0.14)
            }
            border.width: nodeRoot.style.hasBorder ? Number(nodeRoot.style.borderWidth) : 1
            border.color: nodeRoot.style.hasBorder && nodeRoot.style.borderColor !== ""
                          ? nodeRoot.style.borderColor
                          : Qt.rgba(fgCol.r, fgCol.g, fgCol.b, 0.45)

            Text {
                id: badgeText
                anchors.centerIn: parent
                text: nodeRoot.displayText
                textFormat: Text.PlainText
                color: parent.fgCol
                font.pixelSize: nodeRoot.style.hasFontSize ? Number(nodeRoot.style.fontSize) : 11
                font.weight: nodeRoot.style.hasFontWeight ? Number(nodeRoot.style.fontWeight) : Font.DemiBold

                Binding {
                    target: badgeText
                    property: "font.family"
                    value: "Menlo"
                    when: Boolean(nodeRoot.style.fontMono)
                }
            }
        }
    }

    Component {
        id: codeComp
        Rectangle {
            readonly property real padH: nodeRoot.style.hasPadding ? Number(nodeRoot.style.padLeft) : 12
            readonly property real padV: nodeRoot.style.hasPadding ? Number(nodeRoot.style.padTop) : 8
            implicitWidth: codeTxt.implicitWidth + padH * 2
            implicitHeight: codeTxt.implicitHeight + padV * 2
            radius: nodeRoot.style.hasRadius ? Number(nodeRoot.style.radius) : 8
            color: nodeRoot.style.hasBackground ? nodeRoot.style.background : nodeRoot.theme.surfaceInput
            border.width: nodeRoot.style.hasBorder ? Number(nodeRoot.style.borderWidth) : 1
            border.color: nodeRoot.style.hasBorder && nodeRoot.style.borderColor !== ""
                          ? nodeRoot.style.borderColor
                          : nodeRoot.theme.border

            Text {
                id: codeTxt
                anchors.fill: parent
                anchors.leftMargin: parent.padH
                anchors.rightMargin: parent.padH
                anchors.topMargin: parent.padV
                anchors.bottomMargin: parent.padV
                text: nodeRoot.displayText
                color: nodeRoot.style.hasColor ? nodeRoot.style.color : nodeRoot.theme.info
                font.family: "Menlo"
                font.pixelSize: nodeRoot.style.hasFontSize ? Number(nodeRoot.style.fontSize) : 12
                wrapMode: Text.WrapAnywhere
                lineHeight: 1.35
            }
        }
    }

    // -------------------------------------------------------------------------
    // CONTROLS (TWO-WAY BINDINGS)
    // -------------------------------------------------------------------------
    Component {
        id: buttonComp
        Button {
            id: btn
            readonly property string tag: nodeRoot.canonicalTag
            readonly property string variant: nodeRoot.attrStr("variant", "primary").toLowerCase()
            readonly property color vColor: nodeRoot.resolveVariantAccent(variant)
            readonly property bool isPrimary: tag === "Button" && variant !== "secondary" && variant !== "tonal" && variant !== "outlined" && variant !== "text"
            readonly property bool isTonal: tag === "TonalButton" || variant === "tonal" || variant === "secondary"
            readonly property bool isOutlined: tag === "OutlinedButton" || variant === "outlined"
            readonly property bool isTextOnly: tag === "TextButton" || variant === "text"
            readonly property bool isIconOnly: tag === "IconButton"

            enabled: !nodeRoot.attrBool("disabled", false)
            text: isIconOnly ? nodeRoot.iconGlyph(nodeRoot.attrStr("icon", nodeRoot.displayText)) : nodeRoot.displayText
            hoverEnabled: true

            leftPadding: isIconOnly ? 10 : (nodeRoot.style.hasPadding ? Number(nodeRoot.style.padLeft) : 14)
            rightPadding: isIconOnly ? 10 : (nodeRoot.style.hasPadding ? Number(nodeRoot.style.padRight) : 14)
            topPadding: isIconOnly ? 8 : (nodeRoot.style.hasPadding ? Number(nodeRoot.style.padTop) : 8)
            bottomPadding: isIconOnly ? 8 : (nodeRoot.style.hasPadding ? Number(nodeRoot.style.padBottom) : 8)

            onClicked: {
                if (nodeRoot.session && Number(nodeRoot.nodeId) > 0) {
                    nodeRoot.session.activate(nodeRoot.nodeId)
                } else if (nodeRoot.session && nodeRoot.attrStr("action", "") !== "") {
                    nodeRoot.session.triggerLifecycleAction(nodeRoot.attrStr("action", ""))
                }
            }

            contentItem: Text {
                text: btn.text
                color: {
                    if (nodeRoot.style.hasColor) return nodeRoot.style.color
                    if (!btn.enabled) return nodeRoot.theme.textMuted
                    if (btn.isPrimary) return nodeRoot.theme.accentText
                    if (btn.isTonal || btn.isTextOnly) return btn.vColor
                    return nodeRoot.theme.textPrimary
                }
                font.pixelSize: nodeRoot.style.hasFontSize ? Number(nodeRoot.style.fontSize) : (btn.isIconOnly ? 15 : 13)
                font.weight: nodeRoot.style.hasFontWeight ? Number(nodeRoot.style.fontWeight) : Font.DemiBold
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }

            background: Rectangle {
                implicitWidth: btn.isIconOnly ? 36 : 84
                implicitHeight: 36
                radius: nodeRoot.style.hasRadius ? Number(nodeRoot.style.radius) : 8
                opacity: btn.enabled ? (btn.down ? 0.85 : 1.0) : 0.45
                color: {
                    if (nodeRoot.style.hasBackground) return nodeRoot.style.background
                    if (btn.isPrimary) return btn.hovered ? Qt.lighter(btn.vColor, 1.12) : btn.vColor
                    if (btn.isTonal) return Qt.rgba(btn.vColor.r, btn.vColor.g, btn.vColor.b, btn.hovered ? 0.28 : 0.18)
                    if (btn.isOutlined || btn.isIconOnly) return btn.hovered ? nodeRoot.theme.surfaceElevated : "transparent"
                    return btn.hovered ? nodeRoot.theme.accentSoft : "transparent"
                }
                border.width: {
                    if (nodeRoot.style.hasBorder) return Number(nodeRoot.style.borderWidth)
                    if (btn.isOutlined || btn.isIconOnly) return 1
                    if (btn.isTonal) return 1
                    return 0
                }
                border.color: {
                    if (nodeRoot.style.hasBorder && nodeRoot.style.borderColor !== "") return nodeRoot.style.borderColor
                    if (btn.isTonal) return Qt.rgba(btn.vColor.r, btn.vColor.g, btn.vColor.b, 0.35)
                    return btn.hovered ? nodeRoot.theme.borderFocus : nodeRoot.theme.border
                }
            }
        }
    }

    Component {
        id: textFieldComp
        TextField {
            id: tf
            readonly property string incomingVal: nodeRoot.attrStr("value", nodeRoot.attrStr("text", ""))
            implicitWidth: 240
            implicitHeight: 38
            echoMode: nodeRoot.canonicalTag === "PasswordField" ? TextInput.Password : TextInput.Normal
            placeholderText: nodeRoot.attrStr("placeholder", "")
            placeholderTextColor: nodeRoot.theme.textMuted
            color: nodeRoot.style.hasColor ? nodeRoot.style.color : nodeRoot.theme.textPrimary
            selectionColor: nodeRoot.theme.accent
            selectedTextColor: nodeRoot.theme.accentText
            font.pixelSize: nodeRoot.style.hasFontSize ? Number(nodeRoot.style.fontSize) : 13
            leftPadding: 12
            rightPadding: 12
            topPadding: 8
            bottomPadding: 8

            Component.onCompleted: text = incomingVal
            onIncomingValChanged: {
                if (!activeFocus && text !== incomingVal) {
                    text = incomingVal
                }
            }
            onTextEdited: {
                if (nodeRoot.session && Number(nodeRoot.nodeId) > 0) {
                    nodeRoot.session.editControl(nodeRoot.nodeId, "text", text)
                }
            }
            onActiveFocusChanged: {
                if (nodeRoot.session && Number(nodeRoot.nodeId) > 0) {
                    nodeRoot.session.setFocus(nodeRoot.nodeId, activeFocus)
                }
            }

            background: Rectangle {
                radius: nodeRoot.style.hasRadius ? Number(nodeRoot.style.radius) : 8
                color: nodeRoot.style.hasBackground ? nodeRoot.style.background : nodeRoot.theme.surfaceInput
                border.width: tf.activeFocus ? 1.5 : 1
                border.color: tf.activeFocus ? nodeRoot.theme.borderFocus : nodeRoot.theme.border
            }
        }
    }

    Component {
        id: textAreaComp
        Rectangle {
            readonly property string incomingVal: nodeRoot.attrStr("value", nodeRoot.displayText)
            implicitWidth: 280
            implicitHeight: nodeRoot.attrNum("height", 84)
            radius: nodeRoot.style.hasRadius ? Number(nodeRoot.style.radius) : 8
            color: nodeRoot.style.hasBackground ? nodeRoot.style.background : nodeRoot.theme.surfaceInput
            border.width: ta.activeFocus ? 1.5 : 1
            border.color: ta.activeFocus ? nodeRoot.theme.borderFocus : nodeRoot.theme.border

            TextArea {
                id: ta
                anchors.fill: parent
                anchors.margins: 8
                placeholderText: nodeRoot.attrStr("placeholder", "")
                placeholderTextColor: nodeRoot.theme.textMuted
                color: nodeRoot.style.hasColor ? nodeRoot.style.color : nodeRoot.theme.textPrimary
                wrapMode: TextEdit.Wrap
                font.pixelSize: nodeRoot.style.hasFontSize ? Number(nodeRoot.style.fontSize) : 13
                background: null

                Component.onCompleted: text = parent.incomingVal
                Connections {
                    target: ta.parent
                    function onIncomingValChanged() {
                        if (!ta.activeFocus && ta.text !== ta.parent.incomingVal) {
                            ta.text = ta.parent.incomingVal
                        }
                    }
                }
                onTextChanged: {
                    if (activeFocus && nodeRoot.session && Number(nodeRoot.nodeId) > 0) {
                        nodeRoot.session.editControl(nodeRoot.nodeId, "text", text)
                    }
                }
            }
        }
    }

    Component {
        id: switchComp
        Switch {
            id: sw
            readonly property bool incomingChecked: nodeRoot.attrBool("checked", false)
            text: nodeRoot.displayText
            checked: incomingChecked
            enabled: !nodeRoot.attrBool("disabled", false)

            onToggled: {
                if (nodeRoot.session && Number(nodeRoot.nodeId) > 0) {
                    nodeRoot.session.editControl(nodeRoot.nodeId, "bool", checked)
                }
            }

            indicator: Rectangle {
                implicitWidth: 42
                implicitHeight: 24
                x: sw.leftPadding
                y: parent.height / 2 - height / 2
                radius: 12
                color: sw.checked ? nodeRoot.theme.accent : nodeRoot.theme.surfaceInput
                border.width: 1
                border.color: sw.checked ? nodeRoot.theme.accent : nodeRoot.theme.border

                Rectangle {
                    x: sw.checked ? parent.width - width - 3 : 3
                    y: 3
                    width: 18
                    height: 18
                    radius: 9
                    color: sw.checked ? nodeRoot.theme.accentText : nodeRoot.theme.textSecondary
                    Behavior on x { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                }
            }

            contentItem: Text {
                leftPadding: sw.indicator.width + (sw.text !== "" ? 10 : 0)
                text: sw.text
                color: nodeRoot.style.hasColor ? nodeRoot.style.color : nodeRoot.theme.textPrimary
                font.pixelSize: 13
                verticalAlignment: Text.AlignVCenter
            }
        }
    }

    Component {
        id: checkBoxComp
        CheckBox {
            id: cb
            readonly property bool incomingChecked: nodeRoot.attrBool("checked", false)
            text: nodeRoot.displayText
            checked: incomingChecked
            enabled: !nodeRoot.attrBool("disabled", false)

            onToggled: {
                if (nodeRoot.session && Number(nodeRoot.nodeId) > 0) {
                    nodeRoot.session.editControl(nodeRoot.nodeId, "bool", checked)
                }
            }

            indicator: Rectangle {
                implicitWidth: 20
                implicitHeight: 20
                x: cb.leftPadding
                y: parent.height / 2 - height / 2
                radius: 5
                color: cb.checked ? nodeRoot.theme.accent : nodeRoot.theme.surfaceInput
                border.width: 1
                border.color: cb.checked ? nodeRoot.theme.accent : nodeRoot.theme.border

                Text {
                    anchors.centerIn: parent
                    visible: cb.checked
                    text: "\u2713"
                    color: nodeRoot.theme.accentText
                    font.pixelSize: 13
                    font.weight: Font.Bold
                }
            }

            contentItem: Text {
                leftPadding: cb.indicator.width + 10
                text: cb.text
                color: nodeRoot.style.hasColor ? nodeRoot.style.color : nodeRoot.theme.textPrimary
                font.pixelSize: 13
                verticalAlignment: Text.AlignVCenter
            }
        }
    }

    Component {
        id: radioButtonComp
        RadioButton {
            id: rb
            readonly property bool incomingChecked: nodeRoot.attrBool("checked", false)
            text: nodeRoot.displayText
            checked: incomingChecked
            autoExclusive: false
            enabled: !nodeRoot.attrBool("disabled", false)

            onClicked: {
                if (nodeRoot.session && Number(nodeRoot.nodeId) > 0) {
                    nodeRoot.session.editControl(nodeRoot.nodeId, "bool", true)
                }
            }

            indicator: Rectangle {
                implicitWidth: 20
                implicitHeight: 20
                x: rb.leftPadding
                y: parent.height / 2 - height / 2
                radius: 10
                color: nodeRoot.theme.surfaceInput
                border.width: rb.checked ? 2 : 1
                border.color: rb.checked ? nodeRoot.theme.accent : nodeRoot.theme.border

                Rectangle {
                    anchors.centerIn: parent
                    width: 8
                    height: 8
                    radius: 4
                    visible: rb.checked
                    color: nodeRoot.theme.accent
                }
            }

            contentItem: Text {
                leftPadding: rb.indicator.width + 10
                text: rb.text
                color: nodeRoot.style.hasColor ? nodeRoot.style.color : nodeRoot.theme.textPrimary
                font.pixelSize: 13
                verticalAlignment: Text.AlignVCenter
            }
        }
    }

    Component {
        id: sliderComp
        Slider {
            id: sl
            from: nodeRoot.attrNum("from", nodeRoot.attrNum("min", 0))
            to: nodeRoot.attrNum("to", nodeRoot.attrNum("max", 100))
            stepSize: nodeRoot.attrNum("stepSize", nodeRoot.attrNum("step", 1))
            value: nodeRoot.attrNum("value", from)
            implicitWidth: 220
            implicitHeight: 28

            onMoved: {
                if (nodeRoot.session && Number(nodeRoot.nodeId) > 0) {
                    nodeRoot.session.editControl(nodeRoot.nodeId, "number", value)
                }
            }

            background: Rectangle {
                x: sl.leftPadding
                y: sl.topPadding + sl.availableHeight / 2 - height / 2
                implicitWidth: 200
                implicitHeight: 6
                width: sl.availableWidth
                height: implicitHeight
                radius: 3
                color: nodeRoot.theme.surfaceInput
                border.width: 1
                border.color: nodeRoot.theme.border

                Rectangle {
                    width: sl.visualPosition * parent.width
                    height: parent.height
                    radius: 3
                    color: nodeRoot.theme.accent
                }
            }

            handle: Rectangle {
                x: sl.leftPadding + sl.visualPosition * (sl.availableWidth - width)
                y: sl.topPadding + sl.availableHeight / 2 - height / 2
                implicitWidth: 18
                implicitHeight: 18
                radius: 9
                color: sl.pressed ? nodeRoot.theme.accentHover : nodeRoot.theme.accent
                border.width: 2
                border.color: nodeRoot.theme.surfaceBg
            }
        }
    }

    Component {
        id: spinBoxComp
        SpinBox {
            id: sb
            from: Math.round(nodeRoot.attrNum("from", nodeRoot.attrNum("min", 0)))
            to: Math.round(nodeRoot.attrNum("to", nodeRoot.attrNum("max", 100)))
            stepSize: Math.round(nodeRoot.attrNum("stepSize", 1))
            value: Math.round(nodeRoot.attrNum("value", 0))

            onValueModified: {
                if (nodeRoot.session && Number(nodeRoot.nodeId) > 0) {
                    nodeRoot.session.editControl(nodeRoot.nodeId, "number", value)
                }
            }

            contentItem: Text {
                text: sb.textFromValue(sb.value, sb.locale)
                color: nodeRoot.theme.textPrimary
                font.pixelSize: 13
                font.weight: Font.Medium
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle {
                implicitWidth: 112
                implicitHeight: 34
                radius: 8
                color: nodeRoot.theme.surfaceInput
                border.width: 1
                border.color: nodeRoot.theme.border
            }
            up.indicator: Rectangle {
                x: parent.width - width
                width: 30
                height: parent.height
                radius: 8
                color: sb.up.pressed ? nodeRoot.theme.accentSoft : "transparent"
                Text { anchors.centerIn: parent; text: "+"; color: nodeRoot.theme.textPrimary; font.pixelSize: 14 }
            }
            down.indicator: Rectangle {
                x: 0
                width: 30
                height: parent.height
                radius: 8
                color: sb.down.pressed ? nodeRoot.theme.accentSoft : "transparent"
                Text { anchors.centerIn: parent; text: "-"; color: nodeRoot.theme.textPrimary; font.pixelSize: 14 }
            }
        }
    }

    Component {
        id: tabBarComp
        Rectangle {
            implicitWidth: tbRow.implicitWidth + 8
            implicitHeight: tbRow.implicitHeight + 8
            radius: 10
            color: nodeRoot.theme.surfaceInput
            border.width: 1
            border.color: nodeRoot.theme.border

            RowLayout {
                id: tbRow
                anchors.fill: parent
                anchors.margins: 4
                spacing: 4

                Repeater {
                    model: childModel
                    delegate: FyreChildSlot {
                        session: nodeRoot.session
                        theme: nodeRoot.theme
                        nodeId: model.isStatic ? 0 : model.childNodeId
                        staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                        parentOrientation: "horizontal"
                    }
                }
            }
        }
    }

    Component {
        id: tabButtonComp
        Button {
            id: tbtn
            readonly property bool isSelected: nodeRoot.attrBool("checked", nodeRoot.attrBool("selected", false))
            text: nodeRoot.displayText
            hoverEnabled: true
            leftPadding: 14
            rightPadding: 14
            topPadding: 7
            bottomPadding: 7

            onClicked: {
                if (nodeRoot.session && Number(nodeRoot.nodeId) > 0) {
                    nodeRoot.session.activate(nodeRoot.nodeId)
                }
            }

            contentItem: Text {
                text: tbtn.text
                color: tbtn.isSelected ? nodeRoot.theme.accentText : nodeRoot.theme.textSecondary
                font.pixelSize: 12
                font.weight: tbtn.isSelected ? Font.DemiBold : Font.Medium
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }

            background: Rectangle {
                radius: 7
                color: tbtn.isSelected
                       ? nodeRoot.theme.accent
                       : (tbtn.hovered ? nodeRoot.theme.surfaceElevated : "transparent")
            }
        }
    }

    Component {
        id: progressBarComp
        ProgressBar {
            id: pb
            from: nodeRoot.attrNum("from", 0)
            to: nodeRoot.attrNum("to", 1)
            value: nodeRoot.attrNum("value", 0)
            indeterminate: nodeRoot.attrBool("indeterminate", false)
            implicitWidth: 200
            implicitHeight: 10

            background: Rectangle {
                implicitHeight: 8
                radius: 4
                color: nodeRoot.theme.surfaceInput
                border.width: 1
                border.color: nodeRoot.theme.border
            }

            contentItem: Item {
                implicitHeight: 8
                Rectangle {
                    width: pb.indeterminate ? parent.width * 0.35 : pb.visualPosition * parent.width
                    height: parent.height
                    radius: 4
                    color: nodeRoot.style.hasColor ? nodeRoot.style.color : nodeRoot.theme.accent
                    Behavior on width { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
                }
            }
        }
    }

    Component {
        id: busyIndicatorComp
        Item {
            id: busy
            readonly property bool isRunning: nodeRoot.attrBool("running", true)
            readonly property real sz: nodeRoot.attrNum("size", 28)
            implicitWidth: sz
            implicitHeight: sz

            Rectangle {
                anchors.fill: parent
                radius: width / 2
                color: "transparent"
                border.width: 3
                border.color: nodeRoot.theme.border
            }

            Item {
                anchors.fill: parent
                visible: busy.isRunning
                RotationAnimator on rotation {
                    from: 0
                    to: 360
                    duration: 900
                    loops: Animation.Infinite
                    running: busy.isRunning
                }
                Rectangle {
                    width: parent.width * 0.36
                    height: 3
                    radius: 1.5
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.top: parent.top
                    color: nodeRoot.style.hasColor ? nodeRoot.style.color : nodeRoot.theme.accent
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // MEDIA & ANIMATIONS
    // -------------------------------------------------------------------------
    Component {
        id: imageComp
        Rectangle {
            id: imgBox
            readonly property string imgSrc: nodeRoot.attrStr("source", nodeRoot.attrStr("src", ""))
            readonly property bool isSimulated404: imgSrc === "image://fyre/broken" || imgSrc.endsWith("/broken")
            readonly property string fallbackLabel: nodeRoot.attrStr("errorText", "Asset unavailable (404)")
            implicitWidth: nodeRoot.style.hasWidth ? Number(nodeRoot.style.width) : nodeRoot.attrNum("width", 260)
            implicitHeight: nodeRoot.style.hasHeight ? Number(nodeRoot.style.height) : nodeRoot.attrNum("height", 150)
            radius: nodeRoot.style.hasRadius ? Number(nodeRoot.style.radius) : 10
            color: nodeRoot.theme.surfaceInput
            border.width: 1
            border.color: (imgBox.isSimulated404 || img.status === Image.Error) ? nodeRoot.theme.danger : nodeRoot.theme.border
            clip: true

            Image {
                id: img
                anchors.fill: parent
                source: imgBox.isSimulated404 ? "" : imgBox.imgSrc
                fillMode: Image.PreserveAspectCrop
                asynchronous: false
                smooth: true
                visible: !imgBox.isSimulated404 && status === Image.Ready
            }

            ColumnLayout {
                anchors.centerIn: parent
                visible: imgBox.isSimulated404 || img.status === Image.Error || imgBox.imgSrc === ""
                spacing: 6

                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: "\u26A0"
                    color: nodeRoot.theme.danger
                    font.pixelSize: 22
                }
                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: imgBox.fallbackLabel
                    color: nodeRoot.theme.textSecondary
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }
                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: imgBox.imgSrc
                    color: nodeRoot.theme.textMuted
                    font.family: "Menlo"
                    font.pixelSize: 10
                }
            }
        }
    }

    Component {
        id: iconComp
        Rectangle {
            readonly property real sz: nodeRoot.attrNum("size", 28)
            readonly property color tint: nodeRoot.style.hasColor
                                          ? nodeRoot.style.color
                                          : nodeRoot.resolveVariantAccent(nodeRoot.attrStr("variant", "accent"))
            implicitWidth: sz
            implicitHeight: sz
            radius: sz * 0.28
            color: nodeRoot.style.hasBackground
                   ? nodeRoot.style.background
                   : Qt.rgba(tint.r, tint.g, tint.b, 0.16)
            border.width: 1
            border.color: Qt.rgba(tint.r, tint.g, tint.b, 0.35)

            Text {
                anchors.centerIn: parent
                text: nodeRoot.iconGlyph(nodeRoot.attrStr("name", nodeRoot.displayText))
                color: parent.tint
                font.pixelSize: Math.max(11, parent.sz * 0.48)
                font.weight: Font.Bold
            }
        }
    }

    Component {
        id: animatedBoxComp
        Item {
            id: animTrack
            readonly property real boxW: nodeRoot.attrNum("boxWidth", nodeRoot.style.hasWidth ? Number(nodeRoot.style.width) : 72)
            readonly property real boxH: nodeRoot.attrNum("boxHeight", nodeRoot.style.hasHeight ? Number(nodeRoot.style.height) : 44)
            readonly property real targetX: nodeRoot.attrNum("offsetX", 0)
            readonly property real targetScale: nodeRoot.attrNum("targetScale", 1.0)
            readonly property real targetRot: nodeRoot.attrNum("targetRotation", 0.0)
            readonly property real targetOpacity: nodeRoot.attrNum("targetOpacity", 1.0)
            readonly property string animCurve: nodeRoot.attrStr("curve", "spring").toLowerCase()
            readonly property int animDuration: Math.round(nodeRoot.attrNum("duration", 520))

            implicitWidth: Math.max(boxW, 240)
            implicitHeight: boxH + 12

            Rectangle {
                anchors.fill: parent
                radius: 10
                color: nodeRoot.theme.surfaceInput
                border.width: 1
                border.color: nodeRoot.theme.border
            }

            Item {
                readonly property real travelX: Math.max(6, Math.min(parent.width - animTrack.boxW - 6, 6 + animTrack.targetX * Math.max(0, parent.width - animTrack.boxW - 12)))
                x: animTrack.animCurve === "spring" ? travelX : 0
                y: (parent.height - animTrack.boxH) / 2
                width: animTrack.boxW
                height: animTrack.boxH

                Behavior on x {
                    SpringAnimation { spring: 3.4; damping: 0.26; mass: 1.0 }
                }

                Rectangle {
                    id: animCube
                    x: animTrack.animCurve !== "spring" ? parent.travelX : 0
                    width: animTrack.boxW
                    height: animTrack.boxH
                    radius: nodeRoot.style.hasRadius ? Number(nodeRoot.style.radius) : 9
                    scale: animTrack.targetScale
                    rotation: animTrack.targetRot
                    opacity: animTrack.targetOpacity
                    color: nodeRoot.style.hasBackground
                           ? nodeRoot.style.background
                           : nodeRoot.resolveVariantAccent(nodeRoot.attrStr("variant", "accent"))

                    Behavior on x {
                        NumberAnimation {
                            duration: animTrack.animDuration
                            easing.type: animTrack.animCurve === "linear" ? Easing.Linear : Easing.OutCubic
                        }
                    }
                    Behavior on scale { SpringAnimation { spring: 4.0; damping: 0.3 } }
                    Behavior on rotation { NumberAnimation { duration: 480; easing.type: Easing.InOutCubic } }
                    Behavior on opacity { NumberAnimation { duration: 300 } }
                    Behavior on color { ColorAnimation { duration: 320 } }

                    Text {
                        anchors.centerIn: parent
                        text: nodeRoot.displayText
                        color: nodeRoot.theme.accentText
                        font.pixelSize: 12
                        font.weight: Font.Bold
                    }
                }
            }
        }
    }

    Component {
        id: phaseAnimatorComp
        Item {
            id: phaseHost
            readonly property bool isRunning: nodeRoot.attrBool("running", true)
            implicitWidth: 64
            implicitHeight: 64

            Rectangle {
                id: pulseHalo
                readonly property color accentCol: nodeRoot.theme.accent
                anchors.centerIn: parent
                width: 52
                height: 52
                radius: 26
                color: Qt.rgba(accentCol.r, accentCol.g, accentCol.b, 0.22)
                border.width: 1
                border.color: accentCol

                SequentialAnimation {
                    running: phaseHost.isRunning
                    loops: Animation.Infinite
                    ParallelAnimation {
                        NumberAnimation { target: pulseHalo; property: "scale"; from: 0.85; to: 1.15; duration: 700; easing.type: Easing.InOutSine }
                        NumberAnimation { target: pulseHalo; property: "opacity"; from: 0.45; to: 1.0; duration: 700; easing.type: Easing.InOutSine }
                    }
                    ParallelAnimation {
                        NumberAnimation { target: pulseHalo; property: "scale"; from: 1.15; to: 0.85; duration: 700; easing.type: Easing.InOutSine }
                        NumberAnimation { target: pulseHalo; property: "opacity"; from: 1.0; to: 0.45; duration: 700; easing.type: Easing.InOutSine }
                    }
                }
            }

            Rectangle {
                id: phaseCore
                anchors.centerIn: parent
                width: 30
                height: 30
                radius: 8
                color: nodeRoot.style.hasBackground ? nodeRoot.style.background : nodeRoot.theme.accent

                SequentialAnimation {
                    running: phaseHost.isRunning
                    loops: Animation.Infinite
                    NumberAnimation { target: phaseCore; property: "rotation"; from: 0; to: 180; duration: 1400; easing.type: Easing.InOutCubic }
                    NumberAnimation { target: phaseCore; property: "rotation"; from: 180; to: 360; duration: 1400; easing.type: Easing.InOutCubic }
                }

                Text {
                    anchors.centerIn: parent
                    text: nodeRoot.displayText !== "" ? nodeRoot.displayText : "\u2726"
                    color: nodeRoot.theme.accentText
                    font.pixelSize: 13
                    font.weight: Font.Bold
                }
            }
        }
    }

    Component {
        id: animatedCounterComp
        Text {
            id: animCnt
            property real numericVal: nodeRoot.attrNum("value", Number(nodeRoot.displayText) || 0)
            Behavior on numericVal { NumberAnimation { duration: 360; easing.type: Easing.OutCubic } }
            text: nodeRoot.attrStr("prefix", "") + Math.round(numericVal).toLocaleString() + nodeRoot.attrStr("suffix", "")
            color: nodeRoot.style.hasColor ? nodeRoot.style.color : nodeRoot.theme.accent
            font.pixelSize: nodeRoot.style.hasFontSize ? Number(nodeRoot.style.fontSize) : 34
            font.weight: Font.Bold
            font.family: "Menlo"
        }
    }

    Component {
        id: animatedVisibilityComp
        Item {
            readonly property bool shown: nodeRoot.attrBool("shown", nodeRoot.attrBool("expanded", true))
            clip: true
            implicitWidth: innerVis.implicitWidth
            implicitHeight: shown ? innerVis.implicitHeight : 0
            opacity: shown ? 1.0 : 0.0

            Behavior on implicitHeight { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
            Behavior on opacity { NumberAnimation { duration: 180 } }

            ColumnLayout {
                id: innerVis
                width: parent.width
                spacing: nodeRoot.effectiveSpacing(8)

                Repeater {
                    model: childModel
                    delegate: FyreChildSlot {
                        session: nodeRoot.session
                        theme: nodeRoot.theme
                        nodeId: model.isStatic ? 0 : model.childNodeId
                        staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                        parentOrientation: "vertical"
                    }
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // NAVIGATION & OVERLAYS
    // -------------------------------------------------------------------------
    Component {
        id: linkComp
        Button {
            id: lnk
            text: nodeRoot.displayText
            hoverEnabled: true
            leftPadding: 4
            rightPadding: 4
            topPadding: 4
            bottomPadding: 4

            onClicked: {
                if (nodeRoot.session && Number(nodeRoot.nodeId) > 0) {
                    nodeRoot.session.activate(nodeRoot.nodeId)
                }
            }

            contentItem: Text {
                text: lnk.text
                color: lnk.hovered ? nodeRoot.theme.accentHover : (nodeRoot.style.hasColor ? nodeRoot.style.color : nodeRoot.theme.accent)
                font.pixelSize: nodeRoot.style.hasFontSize ? Number(nodeRoot.style.fontSize) : 13
                font.weight: Font.Medium
                font.underline: lnk.hovered
            }
            background: Rectangle { color: "transparent" }
        }
    }

    Component {
        id: modalComp
        Item {
            id: modalHolder
            readonly property bool isOpen: nodeRoot.attrBool("open", false)
            implicitWidth: 0
            implicitHeight: 0

            Popup {
                id: popup
                parent: Overlay.overlay
                anchors.centerIn: parent
                modal: true
                focus: true
                closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
                visible: modalHolder.isOpen
                width: Math.min(480, (parent ? parent.width : 640) - 48)
                padding: 20

                onClosed: {
                    if (modalHolder.isOpen && nodeRoot.session && Number(nodeRoot.nodeId) > 0) {
                        nodeRoot.session.dispatchCustomEvent(nodeRoot.nodeId, "close")
                    }
                }

                Overlay.modal: Rectangle {
                    color: nodeRoot.theme.isDark ? "#b3090b12" : "#80101828"
                }

                background: Rectangle {
                    radius: 14
                    color: nodeRoot.theme.surfaceElevated
                    border.width: 1
                    border.color: nodeRoot.theme.borderFocus
                }

                contentItem: ColumnLayout {
                    spacing: 14

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            Layout.fillWidth: true
                            text: nodeRoot.attrStr("title", "Modal Sheet")
                            color: nodeRoot.theme.textPrimary
                            font.pixelSize: 16
                            font.weight: Font.DemiBold
                        }
                        Button {
                            id: closeModalBtn
                            text: "\u2715"
                            onClicked: {
                                if (nodeRoot.session && Number(nodeRoot.nodeId) > 0) {
                                    nodeRoot.session.dispatchCustomEvent(nodeRoot.nodeId, "close")
                                }
                            }
                            contentItem: Text {
                                text: closeModalBtn.text
                                color: nodeRoot.theme.textSecondary
                                font.pixelSize: 13
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                implicitWidth: 28
                                implicitHeight: 28
                                radius: 6
                                color: closeModalBtn.hovered ? nodeRoot.theme.surfaceBg : "transparent"
                            }
                        }
                    }

                    Repeater {
                        model: childModel
                        delegate: FyreChildSlot {
                            session: nodeRoot.session
                            theme: nodeRoot.theme
                            nodeId: model.isStatic ? 0 : model.childNodeId
                            staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                            parentOrientation: "vertical"
                        }
                    }
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // FAULT ISOLATION (UNKNOWN TAGS)
    // -------------------------------------------------------------------------
    Component {
        id: unknownTagComp
        Rectangle {
            readonly property color warnCol: nodeRoot.theme.warning
            implicitWidth: unkCol.implicitWidth + 24
            implicitHeight: unkCol.implicitHeight + 20
            radius: 10
            color: Qt.rgba(warnCol.r, warnCol.g, warnCol.b, 0.12)
            border.width: 1
            border.color: warnCol

            ColumnLayout {
                id: unkCol
                anchors.fill: parent
                anchors.margins: 12
                spacing: 6

                RowLayout {
                    spacing: 8
                    Text {
                        text: "\u26A0"
                        color: nodeRoot.theme.warning
                        font.pixelSize: 13
                    }
                    Text {
                        text: "Fault-isolated unknown tag <" + nodeRoot.rawTag + ">"
                        color: nodeRoot.theme.warning
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        font.family: "Menlo"
                    }
                }

                Repeater {
                    model: childModel
                    delegate: FyreChildSlot {
                        session: nodeRoot.session
                        theme: nodeRoot.theme
                        nodeId: model.isStatic ? 0 : model.childNodeId
                        staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                        parentOrientation: "vertical"
                    }
                }
            }
        }
    }
}
