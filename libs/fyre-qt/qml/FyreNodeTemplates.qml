pragma Singleton
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

QtObject {
    id: templatesRoot

    readonly property var _emptyModel: ListModel {}
    readonly property var _emptyNode: QtObject {
        readonly property var session: null
        readonly property var theme: ({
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
        readonly property string nodeId: ""
        readonly property string parentOrientation: "vertical"
        readonly property bool effectiveFrozen: true
        readonly property bool canDispatchEvents: false
        readonly property bool reducedMotion: false
        readonly property string rawTag: ""
        readonly property string canonicalTag: ""
        readonly property string builtInKind: ""
        readonly property string customQmlUrl: ""
        readonly property bool isUnknownTag: false
        readonly property string displayText: ""
        readonly property var attrs: ({})
        readonly property var controlState: null
        readonly property var style: ({})
        readonly property var styleEvents: ({})
        readonly property var stylePresentations: ({})
        readonly property var styleCustom: ({})
        readonly property var staticChildren: []
        function attrStr(k, f) { return f }
        function attrBool(k, f) { return f }
        function attrNum(k, f) { return f }
        function effectiveControlText(f) { return f }
        function effectiveControlBool(f) { return f }
        function effectiveControlNumber(f) { return f }
        function effectiveControlSelection(f) { return f }
        function effectiveControlDate(f) { return f }
        function effectiveControlColor(f) { return f }
        function effectiveSpacing(f) { return f }
        function childNodeInfoAt(i) { return ({}) }
        function iconGlyph(n) { return "\u25CF" }
        function resolveVariantAccent(v) { return theme.accent }
    }

    function componentFor(nodeKind, isUnknownTag, builtInKind) {
        if (nodeKind === "text") return textComp
        if (nodeKind === "fragment") return columnComp
        if (isUnknownTag) return unknownTagComp

        switch (builtInKind) {
        case "column": return columnComp
        case "lazyColumn": return lazyColumnComp
        case "row": return rowComp
        case "zstack": return zstackComp
        case "grid": return gridComp
        case "flow": return flowComp
        case "scrollView": return scrollViewComp
        case "spacer": return spacerComp
        case "divider": return dividerComp
        case "card": return cardComp
        case "groupBox": return groupBoxComp
        case "disclosureGroup": return disclosureGroupComp
        case "form": return formComp
        case "section": return sectionComp
        case "list": return listComp
        case "table": return tableComp
        case "labeledContent": return labeledContentComp
        case "hSplitView": return hSplitViewComp
        case "vSplitView": return vSplitViewComp
        case "contentUnavailable": return contentUnavailableComp
        case "shape": return shapeComp
        case "text": return textComp
        case "markdown": return markdownComp
        case "badge": return badgeComp
        case "code": return codeComp
        case "button": return buttonComp
        case "textField": return textFieldComp
        case "textArea": return textAreaComp
        case "switch": return switchComp
        case "checkBox": return checkBoxComp
        case "radioButton": return radioButtonComp
        case "slider": return sliderComp
        case "spinBox": return spinBoxComp
        case "picker": return pickerComp
        case "menu": return menuComp
        case "datePicker": return datePickerComp
        case "colorPicker": return colorPickerComp
        case "gauge": return gaugeComp
        case "tabBar": return tabBarComp
        case "tabButton": return tabButtonComp
        case "tabView": return tabViewComp
        case "progressBar": return progressBarComp
        case "busyIndicator": return busyIndicatorComp
        case "image": return imageComp
        case "asyncImage": return asyncImageComp
        case "icon": return iconComp
        case "fontFace": return fontFaceComp
        case "animatedBox": return animatedBoxComp
        case "phaseAnimator": return phaseAnimatorComp
        case "keyframeAnimator": return keyframeAnimatorComp
        case "animatedCounter": return animatedCounterComp
        case "animatedVisibility": return animatedVisibilityComp
        case "link": return linkComp
        case "navigationStack": return columnComp
        case "modal": return modalComp
        default: return unknownTagComp
        }
    }

    function faultComponent() {
        return unknownTagComp
    }

    function childNodeInfoAt(hostNode, modelObj, idx) {
        if (!hostNode || !modelObj || idx < 0 || idx >= modelObj.count) return ({})
        if (typeof modelObj.idAt === "function") {
            var cid = String(modelObj.idAt(idx) || "")
            if (cid !== "" && cid !== "0" && hostNode.session) {
                var proxy = hostNode.session.nodeProxy(cid)
                return proxy ? proxy.data : hostNode.session.nodeVariant(cid)
            }
            return ({})
        }
        var row = modelObj.get(idx)
        if (!row) return ({})
        if (row.isStatic) {
            var kids = hostNode.staticChildren
            return (kids && idx < kids.length) ? kids[idx] : ({})
        }
        var sess = hostNode.session
        var rowId = String(row.childNodeId || "")
        if (sess && rowId !== "" && rowId !== "0") {
            var p = sess.nodeProxy(rowId)
            return p ? p.data : sess.nodeVariant(rowId)
        }
        return ({})
    }

    // -------------------------------------------------------------------------
    // LAYOUTS & CONTAINERS
    // -------------------------------------------------------------------------
    property Component lazyColumnComp: Component {
        Item {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            readonly property real padT: nodeRoot.style.hasPadding ? Number(nodeRoot.style.padTop) : 0
            readonly property real padR: nodeRoot.style.hasPadding ? Number(nodeRoot.style.padRight) : 0
            readonly property real padB: nodeRoot.style.hasPadding ? Number(nodeRoot.style.padBottom) : 0
            readonly property real padL: nodeRoot.style.hasPadding ? Number(nodeRoot.style.padLeft) : 0
            readonly property real viewportCap: nodeRoot.style.hasHeight
                                                ? Number(nodeRoot.style.height)
                                                : nodeRoot.attrNum("height", 440)
            implicitWidth: 280 + padL + padR
            implicitHeight: (childModel && childModel.count > 24)
                            ? viewportCap
                            : Math.min(viewportCap, Math.max(40, lazyListView.contentHeight + padT + padB))

            Rectangle {
                anchors.fill: parent
                visible: nodeRoot.style.hasBackground || nodeRoot.style.hasBorder
                color: nodeRoot.style.hasBackground ? nodeRoot.style.background : "transparent"
                radius: nodeRoot.style.hasRadius ? Number(nodeRoot.style.radius) : 0
                border.width: nodeRoot.style.hasBorder ? Number(nodeRoot.style.borderWidth) : 0
                border.color: nodeRoot.style.hasBorder && nodeRoot.style.borderColor !== ""
                              ? nodeRoot.style.borderColor : nodeRoot.theme.border
            }

            ListView {
                id: lazyListView
                objectName: "fyreVirtualizedListView"
                anchors.fill: parent
                anchors.topMargin: parent.padT
                anchors.rightMargin: parent.padR
                anchors.bottomMargin: parent.padB
                anchors.leftMargin: parent.padL
                clip: true
                spacing: nodeRoot.effectiveSpacing(10)
                cacheBuffer: 160
                reuseItems: true
                boundsBehavior: Flickable.StopAtBounds
                model: childModel
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                delegate: FyreChildSlot {
                    width: lazyListView.width
                    session: nodeRoot.session
                    theme: nodeRoot.theme
                    nodeId: model.isStatic ? "" : String(model.childNodeId)
                    staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                    parentOrientation: "vertical"
                    isFrozenSnapshot: nodeRoot.effectiveFrozen
                }
            }
        }
    }

    property Component columnComp: Component {
        Item {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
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
                        nodeId: model.isStatic ? "" : String(model.childNodeId)
                        staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                        parentOrientation: "vertical"
                        isFrozenSnapshot: nodeRoot.effectiveFrozen
                    }
                }
            }
        }
    }

    property Component rowComp: Component {
        Item {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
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
                        nodeId: model.isStatic ? "" : String(model.childNodeId)
                        staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                        parentOrientation: "horizontal"
                        isFrozenSnapshot: nodeRoot.effectiveFrozen
                    }
                }
            }
        }
    }

    property Component zstackComp: Component {
        Item {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: zs
            readonly property real padL: nodeRoot.style.hasPadding ? Number(nodeRoot.style.padLeft) : 0
            readonly property real padR: nodeRoot.style.hasPadding ? Number(nodeRoot.style.padRight) : 0
            readonly property real padT: nodeRoot.style.hasPadding ? Number(nodeRoot.style.padTop) : 0
            readonly property real padB: nodeRoot.style.hasPadding ? Number(nodeRoot.style.padBottom) : 0
            readonly property string alignStr: nodeRoot.attrStr("alignment", "center").toLowerCase()

            implicitWidth: {
                var maxW = 0
                for (var i = 0; i < zsRep.count; ++i) {
                    var it = zsRep.itemAt(i)
                    if (it && it.implicitWidth > maxW) maxW = it.implicitWidth
                }
                return maxW + padL + padR
            }
            implicitHeight: {
                var maxH = 0
                for (var i = 0; i < zsRep.count; ++i) {
                    var it = zsRep.itemAt(i)
                    if (it && it.implicitHeight > maxH) maxH = it.implicitHeight
                }
                return Math.max(24, maxH) + padT + padB
            }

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

            Item {
                id: zsInner
                anchors.fill: parent
                anchors.topMargin: zs.padT
                anchors.rightMargin: zs.padR
                anchors.bottomMargin: zs.padB
                anchors.leftMargin: zs.padL

                Repeater {
                    id: zsRep
                    model: childModel
                    delegate: FyreChildSlot {
                        session: nodeRoot.session
                        theme: nodeRoot.theme
                        nodeId: model.isStatic ? "" : String(model.childNodeId)
                        staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                        parentOrientation: "zstack"
                        isFrozenSnapshot: nodeRoot.effectiveFrozen
                        x: zs.alignStr.indexOf("left") >= 0 || zs.alignStr.indexOf("leading") >= 0
                           ? 0
                           : (zs.alignStr.indexOf("right") >= 0 || zs.alignStr.indexOf("trailing") >= 0
                              ? Math.max(0, zsInner.width - width)
                              : (zsInner.width - width) / 2)
                        y: zs.alignStr.indexOf("top") >= 0
                           ? 0
                           : (zs.alignStr.indexOf("bottom") >= 0
                              ? Math.max(0, zsInner.height - height)
                              : (zsInner.height - height) / 2)
                    }
                }
            }
        }
    }

    property Component gridComp: Component {
        GridLayout {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            columns: Math.max(1, Math.round(nodeRoot.attrNum("columns", 2)))
            columnSpacing: nodeRoot.attrNum("columnSpacing", nodeRoot.effectiveSpacing(12))
            rowSpacing: nodeRoot.attrNum("rowSpacing", nodeRoot.effectiveSpacing(12))

            Repeater {
                model: childModel
                delegate: FyreChildSlot {
                    session: nodeRoot.session
                    theme: nodeRoot.theme
                    nodeId: model.isStatic ? "" : String(model.childNodeId)
                    staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                    parentOrientation: "grid"
                    isFrozenSnapshot: nodeRoot.effectiveFrozen
                }
            }
        }
    }

    property Component flowComp: Component {
        Flow {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            spacing: nodeRoot.effectiveSpacing(8)

            Repeater {
                model: childModel
                delegate: FyreChildSlot {
                    session: nodeRoot.session
                    theme: nodeRoot.theme
                    nodeId: model.isStatic ? "" : String(model.childNodeId)
                    staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                    parentOrientation: "flow"
                    isFrozenSnapshot: nodeRoot.effectiveFrozen
                }
            }
        }
    }

    property Component scrollViewComp: Component {
        ColumnLayout {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            spacing: 6
            implicitWidth: 320
            implicitHeight: nodeRoot.style.hasHeight ? Number(nodeRoot.style.height) : nodeRoot.attrNum("height", 260)

            Button {
                visible: Boolean(nodeRoot.styleEvents && nodeRoot.styleEvents.refreshable)
                text: "\u21BB Refresh"
                Layout.alignment: Qt.AlignRight
                onClicked: {
                    if (nodeRoot.canDispatchEvents && nodeRoot.styleEvents.refreshable) {
                        nodeRoot.session.dispatchCustomEvent(nodeRoot.nodeId, String(nodeRoot.styleEvents.refreshable), {})
                    }
                }
                leftPadding: 10
                rightPadding: 10
                topPadding: 4
                bottomPadding: 4
                contentItem: Text {
                    text: parent.text
                    color: nodeRoot.theme.accent
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                }
                background: Rectangle {
                    radius: 6
                    color: nodeRoot.theme.accentSoft
                }
            }

            ScrollView {
                id: innerScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: availableWidth
                clip: true

                function reportInnerScroll() {
                    if (!nodeRoot.canDispatchEvents || !innerScroll.contentItem) return
                    var flick = innerScroll.contentItem
                    if (flick.contentY === undefined) return
                    nodeRoot.session.reportScrollMetrics(
                        nodeRoot.nodeId,
                        flick.contentWidth,
                        flick.contentHeight,
                        flick.contentX,
                        flick.contentY,
                        innerScroll.availableWidth,
                        innerScroll.availableHeight)
                }

                onWidthChanged: Qt.callLater(reportInnerScroll)
                onHeightChanged: Qt.callLater(reportInnerScroll)
                Component.onCompleted: Qt.callLater(reportInnerScroll)

                Connections {
                    target: innerScroll.contentItem
                    ignoreUnknownSignals: true
                    function onContentXChanged() { Qt.callLater(innerScroll.reportInnerScroll) }
                    function onContentYChanged() { Qt.callLater(innerScroll.reportInnerScroll) }
                    function onContentWidthChanged() { Qt.callLater(innerScroll.reportInnerScroll) }
                    function onContentHeightChanged() { Qt.callLater(innerScroll.reportInnerScroll) }
                }

                Connections {
                    target: nodeRoot.session
                    ignoreUnknownSignals: true
                    function onScrollCommandChanged() {
                        if (!nodeRoot.session || !innerScroll.contentItem) return
                        var cmd = nodeRoot.session.latestScrollCommand
                        if (!cmd || String(cmd.nodeId || "") !== String(nodeRoot.nodeId)) return
                        var flick = innerScroll.contentItem
                        if (flick.contentY === undefined) return
                        if (cmd.kind === "scrollTo") {
                            var maxY = Math.max(0, flick.contentHeight - innerScroll.availableHeight)
                            flick.contentY = Math.max(0, Math.min(maxY, Number(cmd.y || 0)))
                            innerScroll.reportInnerScroll()
                        }
                    }
                }

                ColumnLayout {
                    width: innerScroll.availableWidth
                    spacing: nodeRoot.effectiveSpacing(10)

                    Repeater {
                        model: childModel
                        delegate: FyreChildSlot {
                            session: nodeRoot.session
                            theme: nodeRoot.theme
                            nodeId: model.isStatic ? "" : String(model.childNodeId)
                            staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                            parentOrientation: "vertical"
                            isFrozenSnapshot: nodeRoot.effectiveFrozen
                        }
                    }
                }
            }
        }
    }

    property Component spacerComp: Component {
        Item {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            implicitWidth: nodeRoot.attrNum("size", 8)
            implicitHeight: nodeRoot.attrNum("size", 8)
        }
    }

    property Component dividerComp: Component {
        Rectangle {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            readonly property bool isVert: nodeRoot.attrStr("orientation", "horizontal").toLowerCase() === "vertical"
            implicitWidth: isVert ? 1 : 40
            implicitHeight: isVert ? 24 : 1
            color: nodeRoot.style.hasColor ? nodeRoot.style.color : nodeRoot.theme.border
        }
    }

    property Component cardComp: Component {
        Rectangle {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            readonly property bool isElevated: nodeRoot.canonicalTag === "ElevatedCard"
            readonly property bool isOutlined: nodeRoot.canonicalTag === "OutlinedCard" || nodeRoot.canonicalTag === "Frame"
            readonly property bool isPlainRect: nodeRoot.canonicalTag === "Box"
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
                        nodeId: model.isStatic ? "" : String(model.childNodeId)
                        staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                        parentOrientation: "box"
                        isFrozenSnapshot: nodeRoot.effectiveFrozen
                    }
                }
            }
        }
    }

    property Component groupBoxComp: Component {
        Rectangle {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: gbRect
            readonly property string boxTitle: nodeRoot.attrStr("title", nodeRoot.attrStr("label", ""))
            readonly property bool hasLabelSlot: {
                for (var i = 0; i < childModel.count; ++i) {
                    var info = templatesRoot.childNodeInfoAt(nodeRoot, childModel, i)
                    if (info && info.templateSlot === "label") return true
                }
                return false
            }
            implicitWidth: gbCol.implicitWidth + 32
            implicitHeight: gbCol.implicitHeight + 28
            radius: nodeRoot.style.hasRadius ? Number(nodeRoot.style.radius) : 12
            color: nodeRoot.style.hasBackground ? nodeRoot.style.background : nodeRoot.theme.surfaceBg
            border.width: 1
            border.color: nodeRoot.theme.border

            ColumnLayout {
                id: gbCol
                anchors.fill: parent
                anchors.margins: 14
                spacing: 10

                Text {
                    visible: !gbRect.hasLabelSlot && gbRect.boxTitle !== ""
                    text: gbRect.boxTitle
                    color: nodeRoot.theme.textPrimary
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                }

                Repeater {
                    model: gbRect.hasLabelSlot ? childModel : null
                    delegate: FyreChildSlot {
                        readonly property var info: templatesRoot.childNodeInfoAt(nodeRoot, childModel, index)
                        visible: Boolean(info && info.templateSlot === "label")
                        session: nodeRoot.session
                        theme: nodeRoot.theme
                        nodeId: model.isStatic ? "" : String(model.childNodeId)
                        staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                        parentOrientation: "horizontal"
                        isFrozenSnapshot: nodeRoot.effectiveFrozen
                    }
                }

                Rectangle {
                    visible: gbRect.hasLabelSlot || gbRect.boxTitle !== ""
                    Layout.fillWidth: true
                    height: 1
                    color: nodeRoot.theme.border
                }

                Repeater {
                    model: childModel
                    delegate: FyreChildSlot {
                        readonly property var info: templatesRoot.childNodeInfoAt(nodeRoot, childModel, index)
                        visible: !(info && info.templateSlot === "label") && (item ? item.nodeVisible : true)
                        session: nodeRoot.session
                        theme: nodeRoot.theme
                        nodeId: model.isStatic ? "" : String(model.childNodeId)
                        staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                        parentOrientation: "vertical"
                        isFrozenSnapshot: nodeRoot.effectiveFrozen
                    }
                }
            }
        }
    }

    property Component disclosureGroupComp: Component {
        Rectangle {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: dgBox
            property bool localExpanded: nodeRoot.effectiveControlBool(nodeRoot.attrBool("isExpanded", nodeRoot.attrBool("expanded", false)))
            readonly property bool incomingExpanded: nodeRoot.effectiveControlBool(nodeRoot.attrBool("isExpanded", nodeRoot.attrBool("expanded", false)))
            onIncomingExpandedChanged: localExpanded = incomingExpanded

            implicitWidth: dgCol.implicitWidth + 28
            implicitHeight: dgCol.implicitHeight + 24
            radius: 10
            color: nodeRoot.style.hasBackground ? nodeRoot.style.background : nodeRoot.theme.surfaceBg
            border.width: 1
            border.color: nodeRoot.theme.border

            ColumnLayout {
                id: dgCol
                anchors.fill: parent
                anchors.margins: 12
                spacing: 8

                Button {
                    Layout.fillWidth: true
                    hoverEnabled: true
                    onClicked: {
                        dgBox.localExpanded = !dgBox.localExpanded
                        if (nodeRoot.canDispatchEvents) {
                            nodeRoot.session.editControl(nodeRoot.nodeId, "bool", dgBox.localExpanded)
                            nodeRoot.session.dispatchCustomEvent(nodeRoot.nodeId, "change", { expanded: dgBox.localExpanded })
                        }
                    }
                    background: Rectangle {
                        radius: 6
                        color: parent.hovered ? nodeRoot.theme.surfaceElevated : "transparent"
                    }
                    contentItem: RowLayout {
                        spacing: 8
                        Text {
                            text: dgBox.localExpanded ? "\u25BE" : "\u25B8"
                            color: nodeRoot.theme.accent
                            font.pixelSize: 12
                        }
                        Text {
                            Layout.fillWidth: true
                            text: nodeRoot.attrStr("title", nodeRoot.attrStr("label", "Details"))
                            color: nodeRoot.theme.textPrimary
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    visible: dgBox.localExpanded
                    spacing: 8

                    Repeater {
                        model: childModel
                        delegate: FyreChildSlot {
                            session: nodeRoot.session
                            theme: nodeRoot.theme
                            nodeId: model.isStatic ? "" : String(model.childNodeId)
                            staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                            parentOrientation: "vertical"
                            isFrozenSnapshot: nodeRoot.effectiveFrozen
                        }
                    }
                }
            }
        }
    }

    property Component formComp: Component {
        Rectangle {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            implicitWidth: formCol.implicitWidth + 32
            implicitHeight: formCol.implicitHeight + 32
            radius: 12
            color: nodeRoot.style.hasBackground ? nodeRoot.style.background : nodeRoot.theme.surfaceBg
            border.width: 1
            border.color: nodeRoot.theme.border

            ColumnLayout {
                id: formCol
                anchors.fill: parent
                anchors.margins: 16
                spacing: nodeRoot.effectiveSpacing(14)

                Repeater {
                    model: childModel
                    delegate: FyreChildSlot {
                        session: nodeRoot.session
                        theme: nodeRoot.theme
                        nodeId: model.isStatic ? "" : String(model.childNodeId)
                        staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                        parentOrientation: "vertical"
                        isFrozenSnapshot: nodeRoot.effectiveFrozen
                    }
                }
            }
        }
    }

    property Component sectionComp: Component {
        ColumnLayout {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: secRoot
            readonly property bool hasHeaderSlot: {
                for (var i = 0; i < childModel.count; ++i) {
                    var info = templatesRoot.childNodeInfoAt(nodeRoot, childModel, i)
                    if (info && info.templateSlot === "header") return true
                }
                return false
            }
            readonly property bool hasFooterSlot: {
                for (var i = 0; i < childModel.count; ++i) {
                    var info = templatesRoot.childNodeInfoAt(nodeRoot, childModel, i)
                    if (info && info.templateSlot === "footer") return true
                }
                return false
            }
            spacing: 8
            Text {
                visible: !secRoot.hasHeaderSlot && nodeRoot.attrStr("header", "") !== ""
                text: nodeRoot.attrStr("header", "").toUpperCase()
                color: nodeRoot.theme.textMuted
                font.pixelSize: 11
                font.weight: Font.Bold
            }
            Repeater {
                model: secRoot.hasHeaderSlot ? childModel : null
                delegate: FyreChildSlot {
                    readonly property var info: templatesRoot.childNodeInfoAt(nodeRoot, childModel, index)
                    visible: Boolean(info && info.templateSlot === "header")
                    session: nodeRoot.session
                    theme: nodeRoot.theme
                    nodeId: model.isStatic ? "" : String(model.childNodeId)
                    staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                    parentOrientation: "horizontal"
                    isFrozenSnapshot: nodeRoot.effectiveFrozen
                }
            }
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: secBody.implicitHeight + 24
                radius: 10
                color: nodeRoot.style.hasBackground ? nodeRoot.style.background : nodeRoot.theme.surfaceElevated
                border.width: 1
                border.color: nodeRoot.theme.border

                ColumnLayout {
                    id: secBody
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: nodeRoot.effectiveSpacing(10)

                    Repeater {
                        model: childModel
                        delegate: FyreChildSlot {
                            readonly property var info: templatesRoot.childNodeInfoAt(nodeRoot, childModel, index)
                            readonly property string slotName: info && info.templateSlot ? String(info.templateSlot) : ""
                            visible: slotName !== "header" && slotName !== "footer" && (item ? item.nodeVisible : true)
                            session: nodeRoot.session
                            theme: nodeRoot.theme
                            nodeId: model.isStatic ? "" : String(model.childNodeId)
                            staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                            parentOrientation: "vertical"
                            isFrozenSnapshot: nodeRoot.effectiveFrozen
                        }
                    }
                }
            }
            Text {
                visible: !secRoot.hasFooterSlot && nodeRoot.attrStr("footer", "") !== ""
                text: nodeRoot.attrStr("footer", "")
                color: nodeRoot.theme.textMuted
                font.pixelSize: 11
            }
            Repeater {
                model: secRoot.hasFooterSlot ? childModel : null
                delegate: FyreChildSlot {
                    readonly property var info: templatesRoot.childNodeInfoAt(nodeRoot, childModel, index)
                    visible: Boolean(info && info.templateSlot === "footer")
                    session: nodeRoot.session
                    theme: nodeRoot.theme
                    nodeId: model.isStatic ? "" : String(model.childNodeId)
                    staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                    parentOrientation: "horizontal"
                    isFrozenSnapshot: nodeRoot.effectiveFrozen
                }
            }
        }
    }

    property Component listComp: Component {
        Rectangle {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            readonly property real viewportCap: nodeRoot.style.hasHeight
                                                ? Number(nodeRoot.style.height)
                                                : nodeRoot.attrNum("height", 440)
            implicitWidth: 280
            implicitHeight: (childModel && childModel.count > 24)
                            ? viewportCap
                            : Math.min(viewportCap, Math.max(44, listView.contentHeight + 4))
            radius: nodeRoot.style.hasRadius ? Number(nodeRoot.style.radius) : 10
            color: nodeRoot.style.hasBackground ? nodeRoot.style.background : nodeRoot.theme.surfaceBg
            border.width: 1
            border.color: nodeRoot.theme.border
            clip: true

            ListView {
                id: listView
                objectName: "fyreVirtualizedListView"
                anchors.fill: parent
                anchors.margins: 2
                clip: true
                spacing: 0
                cacheBuffer: 160
                reuseItems: true
                boundsBehavior: Flickable.StopAtBounds
                model: childModel
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                delegate: Column {
                    width: listView.width
                    spacing: 0
                    Item {
                        width: parent.width
                        height: Math.max(36, rowSlot.implicitHeight + 16)
                        FyreChildSlot {
                            id: rowSlot
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            session: nodeRoot.session
                            theme: nodeRoot.theme
                            nodeId: model.isStatic ? "" : String(model.childNodeId)
                            staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                            parentOrientation: "vertical"
                            isFrozenSnapshot: nodeRoot.effectiveFrozen
                        }
                    }
                    Rectangle {
                        width: parent.width
                        height: 1
                        visible: index < childModel.count - 1
                        color: nodeRoot.theme.border
                    }
                }
            }
        }
    }

    property Component tableComp: Component {
        Rectangle {
            id: tblBox
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            readonly property var headerList: {
                var raw = nodeRoot.attrStr("headers", "")
                return raw !== "" ? raw.split(",") : []
            }
            readonly property real headerHeight: headerList.length > 0 ? 34 : 0
            readonly property real viewportCap: nodeRoot.style.hasHeight
                                                ? Number(nodeRoot.style.height)
                                                : nodeRoot.attrNum("height", 440)
            implicitWidth: 320
            implicitHeight: (childModel && childModel.count > 24)
                            ? viewportCap
                            : Math.min(viewportCap, Math.max(headerHeight + 44, headerHeight + tblListView.contentHeight + 4))
            radius: 10
            color: nodeRoot.theme.surfaceBg
            border.width: 1
            border.color: nodeRoot.theme.border
            clip: true

            ColumnLayout {
                id: tblCol
                anchors.fill: parent
                spacing: 0

                Rectangle {
                    Layout.fillWidth: true
                    visible: tblBox.headerList.length > 0
                    implicitHeight: visible ? 34 : 0
                    color: nodeRoot.theme.surfaceElevated
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 12
                        Repeater {
                            model: tblBox.headerList
                            delegate: Text {
                                Layout.fillWidth: true
                                text: String(modelData).trim()
                                color: nodeRoot.theme.textSecondary
                                font.pixelSize: 11
                                font.weight: Font.Bold
                                elide: Text.ElideRight
                            }
                        }
                    }
                }

                ListView {
                    id: tblListView
                    objectName: "fyreVirtualizedListView"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 0
                    cacheBuffer: 160
                    reuseItems: true
                    boundsBehavior: Flickable.StopAtBounds
                    model: childModel
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    delegate: Column {
                        width: tblListView.width
                        spacing: 0
                        Rectangle { width: parent.width; height: 1; color: nodeRoot.theme.border }
                        Item {
                            width: parent.width
                            height: Math.max(34, tblRowSlot.implicitHeight + 14)
                            FyreChildSlot {
                                id: tblRowSlot
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                session: nodeRoot.session
                                theme: nodeRoot.theme
                                nodeId: model.isStatic ? "" : String(model.childNodeId)
                                staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                                parentOrientation: "horizontal"
                                isFrozenSnapshot: nodeRoot.effectiveFrozen
                            }
                        }
                    }
                }
            }
        }
    }

    property Component labeledContentComp: Component {
        RowLayout {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            spacing: 12
            Text {
                text: nodeRoot.attrStr("label", "")
                color: nodeRoot.theme.textSecondary
                font.pixelSize: 13
                font.weight: Font.Medium
            }
            Item { Layout.fillWidth: true }
            Text {
                visible: childModel.count === 0 && nodeRoot.attrStr("value", nodeRoot.displayText) !== ""
                text: nodeRoot.attrStr("value", nodeRoot.displayText)
                color: nodeRoot.theme.textPrimary
                font.pixelSize: 13
                font.weight: Font.DemiBold
            }
            Repeater {
                model: childModel
                delegate: FyreChildSlot {
                    session: nodeRoot.session
                    theme: nodeRoot.theme
                    nodeId: model.isStatic ? "" : String(model.childNodeId)
                    staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                    parentOrientation: "horizontal"
                    isFrozenSnapshot: nodeRoot.effectiveFrozen
                }
            }
        }
    }

    property Component hSplitViewComp: Component {
        SplitView {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            orientation: Qt.Horizontal
            clip: true
            implicitWidth: 420
            implicitHeight: nodeRoot.style.hasHeight ? Number(nodeRoot.style.height) : nodeRoot.attrNum("height", 220)
            handle: Rectangle {
                implicitWidth: 6
                color: SplitHandle.pressed ? nodeRoot.theme.accent : nodeRoot.theme.border
            }
            Repeater {
                model: childModel
                delegate: Item {
                    clip: true
                    SplitView.fillWidth: true
                    SplitView.minimumWidth: 100
                    SplitView.preferredWidth: 200
                    FyreChildSlot {
                        anchors.fill: parent
                        anchors.margins: 4
                        session: nodeRoot.session
                        theme: nodeRoot.theme
                        nodeId: model.isStatic ? "" : String(model.childNodeId)
                        staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                        parentOrientation: "vertical"
                        isFrozenSnapshot: nodeRoot.effectiveFrozen
                    }
                }
            }
        }
    }

    property Component vSplitViewComp: Component {
        SplitView {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            orientation: Qt.Vertical
            clip: true
            implicitWidth: 360
            implicitHeight: nodeRoot.style.hasHeight ? Number(nodeRoot.style.height) : nodeRoot.attrNum("height", 260)
            handle: Rectangle {
                implicitHeight: 6
                color: SplitHandle.pressed ? nodeRoot.theme.accent : nodeRoot.theme.border
            }
            Repeater {
                model: childModel
                delegate: Item {
                    clip: true
                    SplitView.fillHeight: true
                    SplitView.minimumHeight: 60
                    SplitView.preferredHeight: 120
                    FyreChildSlot {
                        anchors.fill: parent
                        anchors.margins: 4
                        session: nodeRoot.session
                        theme: nodeRoot.theme
                        nodeId: model.isStatic ? "" : String(model.childNodeId)
                        staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                        parentOrientation: "vertical"
                        isFrozenSnapshot: nodeRoot.effectiveFrozen
                    }
                }
            }
        }
    }

    property Component contentUnavailableComp: Component {
        Rectangle {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            implicitWidth: Math.max(260, cuCol.implicitWidth + 40)
            implicitHeight: cuCol.implicitHeight + 40
            radius: 12
            color: nodeRoot.style.hasBackground ? nodeRoot.style.background : nodeRoot.theme.surfaceBg
            border.width: 1
            border.color: nodeRoot.theme.border

            ColumnLayout {
                id: cuCol
                anchors.centerIn: parent
                spacing: 8
                width: Math.min(parent.width - 32, 340)

                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: nodeRoot.iconGlyph(nodeRoot.attrStr("icon", nodeRoot.attrStr("systemImage", "tray")))
                    color: nodeRoot.theme.textMuted
                    font.pixelSize: 28
                }
                Text {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: nodeRoot.attrStr("title", nodeRoot.displayText !== "" ? nodeRoot.displayText : "Content Unavailable")
                    color: nodeRoot.theme.textPrimary
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                    wrapMode: Text.WordWrap
                }
                Text {
                    visible: nodeRoot.attrStr("description", "") !== ""
                    Layout.alignment: Qt.AlignHCenter
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: nodeRoot.attrStr("description", "")
                    color: nodeRoot.theme.textSecondary
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }
                Repeater {
                    model: childModel
                    delegate: FyreChildSlot {
                        Layout.alignment: Qt.AlignHCenter
                        session: nodeRoot.session
                        theme: nodeRoot.theme
                        nodeId: model.isStatic ? "" : String(model.childNodeId)
                        staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                        parentOrientation: "vertical"
                        isFrozenSnapshot: nodeRoot.effectiveFrozen
                    }
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // SHAPES (Rectangle / RoundedRectangle / Circle / Capsule / Ellipse)
    // -------------------------------------------------------------------------
    property Component shapeComp: Component {
        Item {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: shapeHost
            readonly property string kind: nodeRoot.canonicalTag
            readonly property bool isContainerRect: kind === "Rectangle"
                                                    && childModel.count > 0
                                                    && !nodeRoot.style.hasTrim
                                                    && !nodeRoot.style.hasStroke
                                                    && !nodeRoot.style.hasStrokeBorder
            readonly property real defaultSz: nodeRoot.attrNum("size", kind === "Circle" ? 64 : 88)
            readonly property real targetW: nodeRoot.style.hasWidth
                                            ? Number(nodeRoot.style.width)
                                            : nodeRoot.attrNum("width", kind === "Circle" ? defaultSz : 120)
            readonly property real targetH: nodeRoot.style.hasHeight
                                            ? Number(nodeRoot.style.height)
                                            : nodeRoot.attrNum("height", kind === "Capsule" ? 40 : (kind === "Ellipse" ? 64 : defaultSz))
            readonly property real cornerR: nodeRoot.style.hasRadius
                                            ? Number(nodeRoot.style.radius)
                                            : nodeRoot.attrNum("cornerRadius", kind === "RoundedRectangle" ? 14 : 0)
            readonly property string fillCol: nodeRoot.style.hasFillColor
                                              ? String(nodeRoot.style.fillColor)
                                              : (nodeRoot.style.hasBackground
                                                 ? String(nodeRoot.style.background)
                                                 : (nodeRoot.style.hasStroke ? "transparent" : String(nodeRoot.theme.accent)))
            readonly property string strokeCol: nodeRoot.style.hasStroke
                                                ? String(nodeRoot.style.strokeColor)
                                                : (nodeRoot.style.hasStrokeBorder
                                                   ? String(nodeRoot.style.strokeBorderColor)
                                                   : (nodeRoot.style.hasBorder ? String(nodeRoot.style.borderColor) : ""))
            readonly property real strokeW: nodeRoot.style.hasStroke
                                            ? Number(nodeRoot.style.strokeWidth)
                                            : (nodeRoot.style.hasStrokeBorder
                                               ? Number(nodeRoot.style.strokeBorderWidth)
                                               : (nodeRoot.style.hasBorder ? Number(nodeRoot.style.borderWidth) : 0))
            readonly property bool hasTrim: Boolean(nodeRoot.style.hasTrim)
            readonly property real trimFrom: hasTrim ? Number(nodeRoot.style.trimFrom) : 0.0
            readonly property real trimTo: hasTrim ? Number(nodeRoot.style.trimTo) : 1.0

            implicitWidth: isContainerRect ? (rectCol.implicitWidth + 24) : targetW
            implicitHeight: isContainerRect ? (rectCol.implicitHeight + 24) : targetH

            // Plain container fallback for legacy <Rectangle><Text>...</Text></Rectangle>
            Rectangle {
                anchors.fill: parent
                visible: shapeHost.isContainerRect
                color: nodeRoot.style.hasBackground ? nodeRoot.style.background : nodeRoot.theme.surfaceBg
                radius: nodeRoot.style.hasRadius ? Number(nodeRoot.style.radius) : 8
                border.width: nodeRoot.style.hasBorder ? Number(nodeRoot.style.borderWidth) : 0
                border.color: nodeRoot.style.hasBorder && nodeRoot.style.borderColor !== ""
                              ? nodeRoot.style.borderColor : nodeRoot.theme.border

                ColumnLayout {
                    id: rectCol
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: nodeRoot.effectiveSpacing(8)
                    Repeater {
                        model: shapeHost.isContainerRect ? childModel : null
                        delegate: FyreChildSlot {
                            session: nodeRoot.session
                            theme: nodeRoot.theme
                            nodeId: model.isStatic ? "" : String(model.childNodeId)
                            staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                            parentOrientation: "box"
                            isFrozenSnapshot: nodeRoot.effectiveFrozen
                        }
                    }
                }
            }

            Canvas {
                id: shapeCanvas
                anchors.fill: parent
                visible: !shapeHost.isContainerRect
                antialiasing: true

                Connections {
                    target: shapeHost
                    function onFillColChanged() { shapeCanvas.requestPaint() }
                    function onStrokeColChanged() { shapeCanvas.requestPaint() }
                    function onStrokeWChanged() { shapeCanvas.requestPaint() }
                    function onTrimFromChanged() { shapeCanvas.requestPaint() }
                    function onTrimToChanged() { shapeCanvas.requestPaint() }
                    function onCornerRChanged() { shapeCanvas.requestPaint() }
                }

                onPaint: {
                    var ctx = getContext("2d")
                    ctx.reset()
                    var w = width
                    var h = height
                    if (w <= 1 || h <= 1) return

                    var sw = shapeHost.strokeW
                    var inset = sw > 0 ? (sw * 0.5 + 1) : 1
                    var rw = Math.max(2, w - inset * 2)
                    var rh = Math.max(2, h - inset * 2)

                    ctx.beginPath()
                    if (shapeHost.kind === "Circle") {
                        var rad = Math.min(rw, rh) * 0.5
                        var a0 = -Math.PI * 0.5 + shapeHost.trimFrom * Math.PI * 2.0
                        var a1 = -Math.PI * 0.5 + shapeHost.trimTo * Math.PI * 2.0
                        ctx.arc(w * 0.5, h * 0.5, rad, a0, a1, false)
                    } else if (shapeHost.kind === "Ellipse") {
                        ctx.save()
                        ctx.translate(w * 0.5, h * 0.5)
                        ctx.scale(rw * 0.5, rh * 0.5)
                        var ea0 = -Math.PI * 0.5 + shapeHost.trimFrom * Math.PI * 2.0
                        var ea1 = -Math.PI * 0.5 + shapeHost.trimTo * Math.PI * 2.0
                        ctx.arc(0, 0, 1.0, ea0, ea1, false)
                        ctx.restore()
                    } else {
                        var r = shapeHost.kind === "Capsule"
                                ? Math.min(rw, rh) * 0.5
                                : Math.min(shapeHost.cornerR, Math.min(rw, rh) * 0.5)
                        if (r > 0) {
                            ctx.roundedRect(inset, inset, rw, rh, r, r)
                        } else {
                            ctx.rect(inset, inset, rw, rh)
                        }
                    }

                    if (shapeHost.fillCol !== "" && shapeHost.fillCol !== "transparent" && !shapeHost.hasTrim) {
                        ctx.fillStyle = shapeHost.fillCol
                        ctx.fill()
                    }
                    if (sw > 0 && shapeHost.strokeCol !== "") {
                        ctx.lineWidth = sw
                        ctx.lineCap = "round"
                        ctx.strokeStyle = shapeHost.strokeCol
                        ctx.stroke()
                    }
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // TEXT & TYPOGRAPHY
    // -------------------------------------------------------------------------
    property Component textComp: Component {
        Text {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: txtItem
            readonly property string labelIcon: nodeRoot.canonicalTag === "Label"
                                                ? nodeRoot.attrStr("icon", nodeRoot.attrStr("systemImage", ""))
                                                : ""
            readonly property bool wantsCustomFamily: (nodeRoot.style.hasFontFamily && nodeRoot.style.fontFamily !== "")
                                                      || Boolean(nodeRoot.style.fontMono)
                                                      || nodeRoot.attrBool("mono", false)
            readonly property string requestedFamily: (nodeRoot.style.hasFontFamily && nodeRoot.style.fontFamily !== "")
                                                      ? String(nodeRoot.style.fontFamily)
                                                      : "Menlo"
            text: (labelIcon !== "" ? nodeRoot.iconGlyph(labelIcon) + "  " : "") + nodeRoot.displayText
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
            font.underline: Boolean(nodeRoot.style.fontUnderline)
            font.strikeout: Boolean(nodeRoot.style.fontStrikethrough)
            font.letterSpacing: nodeRoot.style.hasKerning ? Number(nodeRoot.style.kerning) : 0
            maximumLineCount: nodeRoot.style.hasLineLimit ? Number(nodeRoot.style.lineLimit) : 2147483647
            elide: nodeRoot.style.hasLineLimit ? Text.ElideRight : Text.ElideNone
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

    property Component markdownComp: Component {
        Text {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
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

    property Component badgeComp: Component {
        Rectangle {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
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

    property Component codeComp: Component {
        Rectangle {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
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
    // CONTROLS (TWO-WAY BINDINGS + FOCUS + A11Y)
    // -------------------------------------------------------------------------
    property Component buttonComp: Component {
        Button {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: btn
            readonly property string tag: nodeRoot.canonicalTag
            readonly property string variant: nodeRoot.attrStr("variant", "primary").toLowerCase()
            readonly property color vColor: nodeRoot.resolveVariantAccent(variant)
            readonly property bool isPrimary: tag === "Button" && variant !== "secondary" && variant !== "tonal" && variant !== "outlined" && variant !== "text"
            readonly property bool isTonal: tag === "TonalButton" || variant === "tonal" || variant === "secondary"
            readonly property bool isOutlined: tag === "OutlinedButton" || variant === "outlined"
            readonly property bool isTextOnly: tag === "TextButton" || variant === "text"
            readonly property bool isIconOnly: tag === "IconButton"

            enabled: !nodeRoot.attrBool("disabled", false) && !nodeRoot.effectiveFrozen
            text: isIconOnly ? nodeRoot.iconGlyph(nodeRoot.attrStr("icon", nodeRoot.displayText)) : nodeRoot.displayText
            hoverEnabled: true

            leftPadding: isIconOnly ? 10 : (nodeRoot.style.hasPadding ? Number(nodeRoot.style.padLeft) : 14)
            rightPadding: isIconOnly ? 10 : (nodeRoot.style.hasPadding ? Number(nodeRoot.style.padRight) : 14)
            topPadding: isIconOnly ? 8 : (nodeRoot.style.hasPadding ? Number(nodeRoot.style.padTop) : 8)
            bottomPadding: isIconOnly ? 8 : (nodeRoot.style.hasPadding ? Number(nodeRoot.style.padBottom) : 8)

            onActiveFocusChanged: {
                if (nodeRoot.canDispatchEvents) {
                    nodeRoot.session.setFocus(nodeRoot.nodeId, activeFocus)
                }
            }

            onClicked: {
                if (nodeRoot.canDispatchEvents) {
                    nodeRoot.session.activate(nodeRoot.nodeId)
                } else if (!nodeRoot.effectiveFrozen && nodeRoot.session && nodeRoot.attrStr("action", "") !== "") {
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
                    if (btn.activeFocus) return 1.5
                    if (btn.isOutlined || btn.isIconOnly || btn.isTonal) return 1
                    return 0
                }
                border.color: {
                    if (btn.activeFocus) return nodeRoot.theme.borderFocus
                    if (nodeRoot.style.hasBorder && nodeRoot.style.borderColor !== "") return nodeRoot.style.borderColor
                    if (btn.isTonal) return Qt.rgba(btn.vColor.r, btn.vColor.g, btn.vColor.b, 0.35)
                    return btn.hovered ? nodeRoot.theme.borderFocus : nodeRoot.theme.border
                }
            }
        }
    }

    property Component textFieldComp: Component {
        TextField {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: tf
            readonly property string incomingVal: nodeRoot.effectiveControlText("")
            property var unackedTexts: []
            implicitWidth: 240
            implicitHeight: 38
            enabled: !nodeRoot.attrBool("disabled", false) && !nodeRoot.effectiveFrozen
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

            Component.onCompleted: {
                text = incomingVal
                unackedTexts = []
            }
            onIncomingValChanged: {
                if (!activeFocus) {
                    unackedTexts = []
                    if (text !== incomingVal) text = incomingVal
                    return
                }
                var ackIdx = unackedTexts.indexOf(incomingVal)
                if (ackIdx >= 0) {
                    unackedTexts = unackedTexts.slice(ackIdx + 1)
                    return
                }
                // Authoritative server mutation (e.g. Reset Form) even while TextField holds focus!
                unackedTexts = []
                if (text !== incomingVal) {
                    text = incomingVal
                }
            }
            onTextEdited: {
                if (nodeRoot.canDispatchEvents) {
                    var nextQ = unackedTexts.slice(-31)
                    nextQ.push(text)
                    unackedTexts = nextQ
                    nodeRoot.session.editControl(nodeRoot.nodeId, "text", text)
                }
            }
            onAccepted: {
                if (nodeRoot.canDispatchEvents) {
                    var submitEvt = (nodeRoot.styleEvents && nodeRoot.styleEvents.onSubmit)
                                    ? String(nodeRoot.styleEvents.onSubmit)
                                    : "submit"
                    nodeRoot.session.dispatchCustomEvent(nodeRoot.nodeId, submitEvt, { value: text })
                }
            }
            onActiveFocusChanged: {
                if (nodeRoot.canDispatchEvents) {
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

    property Component textAreaComp: Component {
        Rectangle {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: taBox
            readonly property string incomingVal: nodeRoot.effectiveControlText(nodeRoot.displayText)
            implicitWidth: 280
            implicitHeight: nodeRoot.attrNum("height", 84)
            radius: nodeRoot.style.hasRadius ? Number(nodeRoot.style.radius) : 8
            color: nodeRoot.style.hasBackground ? nodeRoot.style.background : nodeRoot.theme.surfaceInput
            border.width: ta.activeFocus ? 1.5 : 1
            border.color: ta.activeFocus ? nodeRoot.theme.borderFocus : nodeRoot.theme.border
            clip: true

            ScrollView {
                id: taScroll
                anchors.fill: parent
                anchors.margins: 4
                clip: true
                contentWidth: availableWidth
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                TextArea {
                    id: ta
                    property bool syncingFromServer: false
                    property var unackedTexts: []
                    width: taScroll.availableWidth
                    enabled: !nodeRoot.attrBool("disabled", false) && !nodeRoot.effectiveFrozen
                    placeholderText: nodeRoot.attrStr("placeholder", "")
                    placeholderTextColor: nodeRoot.theme.textMuted
                    color: nodeRoot.style.hasColor ? nodeRoot.style.color : nodeRoot.theme.textPrimary
                    selectionColor: nodeRoot.theme.accent
                    selectedTextColor: nodeRoot.theme.accentText
                    wrapMode: TextEdit.Wrap
                    font.pixelSize: nodeRoot.style.hasFontSize ? Number(nodeRoot.style.fontSize) : 13
                    padding: 6
                    background: null

                    function applyServerText(val) {
                        if (text === val) return
                        syncingFromServer = true
                        text = val
                        syncingFromServer = false
                    }

                    Component.onCompleted: {
                        applyServerText(taBox.incomingVal)
                        unackedTexts = []
                    }
                    Connections {
                        target: taBox
                        function onIncomingValChanged() {
                            if (!ta.activeFocus) {
                                ta.unackedTexts = []
                                ta.applyServerText(taBox.incomingVal)
                                return
                            }
                            var ackIdx = ta.unackedTexts.indexOf(taBox.incomingVal)
                            if (ackIdx >= 0) {
                                ta.unackedTexts = ta.unackedTexts.slice(ackIdx + 1)
                                return
                            }
                            ta.unackedTexts = []
                            ta.applyServerText(taBox.incomingVal)
                        }
                    }
                    onTextChanged: {
                        if (!syncingFromServer && activeFocus && nodeRoot.canDispatchEvents) {
                            var nextQ = unackedTexts.slice(-31)
                            nextQ.push(text)
                            unackedTexts = nextQ
                            nodeRoot.session.editControl(nodeRoot.nodeId, "text", text)
                        }
                    }
                    onActiveFocusChanged: {
                        if (nodeRoot.canDispatchEvents) {
                            nodeRoot.session.setFocus(nodeRoot.nodeId, activeFocus)
                        }
                    }
                }
            }
        }
    }

    property Component switchComp: Component {
        Switch {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: sw
            readonly property bool incomingChecked: nodeRoot.effectiveControlBool(nodeRoot.attrBool("checked", nodeRoot.attrBool("isOn", false)))
            text: nodeRoot.displayText
            enabled: !nodeRoot.attrBool("disabled", false) && !nodeRoot.effectiveFrozen

            Component.onCompleted: checked = incomingChecked
            onIncomingCheckedChanged: {
                if (checked !== incomingChecked) checked = incomingChecked
            }

            onToggled: {
                if (nodeRoot.canDispatchEvents) {
                    nodeRoot.session.editControl(nodeRoot.nodeId, "bool", checked)
                }
            }
            onActiveFocusChanged: {
                if (nodeRoot.canDispatchEvents) nodeRoot.session.setFocus(nodeRoot.nodeId, activeFocus)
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
                    Behavior on x {
                        enabled: !nodeRoot.reducedMotion
                        NumberAnimation { duration: nodeRoot.reducedMotion ? 0 : 140; easing.type: Easing.OutCubic }
                    }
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

    property Component checkBoxComp: Component {
        CheckBox {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: cb
            readonly property bool incomingChecked: nodeRoot.effectiveControlBool(nodeRoot.attrBool("checked", false))
            text: nodeRoot.displayText
            enabled: !nodeRoot.attrBool("disabled", false) && !nodeRoot.effectiveFrozen

            Component.onCompleted: checked = incomingChecked
            onIncomingCheckedChanged: {
                if (checked !== incomingChecked) checked = incomingChecked
            }

            onToggled: {
                if (nodeRoot.canDispatchEvents) {
                    nodeRoot.session.editControl(nodeRoot.nodeId, "bool", checked)
                }
            }
            onActiveFocusChanged: {
                if (nodeRoot.canDispatchEvents) nodeRoot.session.setFocus(nodeRoot.nodeId, activeFocus)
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

    property Component radioButtonComp: Component {
        RadioButton {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: rb
            readonly property bool incomingChecked: nodeRoot.effectiveControlBool(nodeRoot.attrBool("checked", false))
            text: nodeRoot.displayText
            autoExclusive: false
            enabled: !nodeRoot.attrBool("disabled", false) && !nodeRoot.effectiveFrozen

            Component.onCompleted: checked = incomingChecked
            onIncomingCheckedChanged: {
                if (checked !== incomingChecked) checked = incomingChecked
            }

            onClicked: {
                checked = true
                if (nodeRoot.canDispatchEvents) {
                    nodeRoot.session.editControl(nodeRoot.nodeId, "bool", true)
                }
            }
            onActiveFocusChanged: {
                if (nodeRoot.canDispatchEvents) nodeRoot.session.setFocus(nodeRoot.nodeId, activeFocus)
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

    property Component sliderComp: Component {
        Slider {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: sl
            from: nodeRoot.attrNum("from", nodeRoot.attrNum("min", 0))
            to: nodeRoot.attrNum("to", nodeRoot.attrNum("max", 100))
            stepSize: nodeRoot.attrNum("stepSize", nodeRoot.attrNum("step", 1))
            readonly property real incomingValue: nodeRoot.effectiveControlNumber(from)
            enabled: !nodeRoot.attrBool("disabled", false) && !nodeRoot.effectiveFrozen
            implicitWidth: 220
            implicitHeight: 28

            Component.onCompleted: value = incomingValue
            onIncomingValueChanged: {
                if (!pressed && Math.abs(value - incomingValue) > 0.0001) {
                    value = incomingValue
                }
            }

            onMoved: {
                if (nodeRoot.canDispatchEvents) {
                    nodeRoot.session.editControl(nodeRoot.nodeId, "number", value)
                }
            }
            onActiveFocusChanged: {
                if (nodeRoot.canDispatchEvents) nodeRoot.session.setFocus(nodeRoot.nodeId, activeFocus)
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

    property Component spinBoxComp: Component {
        RowLayout {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            spacing: 10
            Text {
                visible: nodeRoot.attrStr("label", "") !== ""
                text: nodeRoot.attrStr("label", "")
                color: nodeRoot.theme.textPrimary
                font.pixelSize: 13
            }
            SpinBox {
                id: sb
                from: Math.round(nodeRoot.attrNum("from", nodeRoot.attrNum("min", 0)))
                to: Math.round(nodeRoot.attrNum("to", nodeRoot.attrNum("max", 100)))
                stepSize: Math.max(1, Math.round(nodeRoot.attrNum("stepSize", nodeRoot.attrNum("step", 1))))
                readonly property int incomingValue: Math.round(nodeRoot.effectiveControlNumber(from))
                enabled: !nodeRoot.attrBool("disabled", false) && !nodeRoot.effectiveFrozen

                Component.onCompleted: value = incomingValue
                onIncomingValueChanged: {
                    if (value !== incomingValue) value = incomingValue
                }

                onValueModified: {
                    if (nodeRoot.canDispatchEvents) {
                        nodeRoot.session.editControl(nodeRoot.nodeId, "number", value)
                    }
                }
                onActiveFocusChanged: {
                    if (nodeRoot.canDispatchEvents) nodeRoot.session.setFocus(nodeRoot.nodeId, activeFocus)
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
    }

    property Component pickerComp: Component {
        RowLayout {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: pickerRow
            spacing: 10

            property var cachedOptions: []
            property string lastOptionsKey: ""
            readonly property string incomingSelection: nodeRoot.effectiveControlSelection("")
            readonly property string computedOptionsKey: {
                var raw = nodeRoot.attrStr("options", "")
                if (raw !== "") return "attr:" + raw
                var parts = []
                for (var i = 0; i < childModel.count; ++i) {
                    var info = templatesRoot.childNodeInfoAt(nodeRoot, childModel, i)
                    if (info && info.displayText) parts.push(String(info.displayText))
                }
                return "kids:" + parts.join("\u001F")
            }

            function refreshOptionsIfChanged() {
                var key = computedOptionsKey
                if (key === lastOptionsKey && cachedOptions.length > 0) return
                lastOptionsKey = key
                var nextOpts = []
                var raw = nodeRoot.attrStr("options", "")
                if (raw !== "") {
                    nextOpts = raw.split(",").map(function(s) { return s.trim() }).filter(function(s) { return s.length > 0 })
                } else {
                    for (var i = 0; i < childModel.count; ++i) {
                        var info = templatesRoot.childNodeInfoAt(nodeRoot, childModel, i)
                        if (info && info.displayText) nextOpts.push(String(info.displayText))
                    }
                }
                if (nextOpts.length === 0) nextOpts = ["Option 1", "Option 2"]
                cachedOptions = nextOpts
                combo.syncSelection()
            }

            onComputedOptionsKeyChanged: refreshOptionsIfChanged()
            onIncomingSelectionChanged: combo.syncSelection()
            Component.onCompleted: refreshOptionsIfChanged()

            Text {
                visible: nodeRoot.attrStr("label", "") !== ""
                text: nodeRoot.attrStr("label", "")
                color: nodeRoot.theme.textSecondary
                font.pixelSize: 13
            }

            ComboBox {
                id: combo
                model: pickerRow.cachedOptions
                enabled: !nodeRoot.attrBool("disabled", false) && !nodeRoot.effectiveFrozen
                implicitWidth: 180
                implicitHeight: 36

                function syncSelection() {
                    var sel = pickerRow.incomingSelection
                    if (sel !== "" && pickerRow.cachedOptions && pickerRow.cachedOptions.length > 0) {
                        var idx = pickerRow.cachedOptions.indexOf(sel)
                        if (idx >= 0 && currentIndex !== idx) currentIndex = idx
                    }
                }
                onActivated: function(idx) {
                    if (nodeRoot.canDispatchEvents && idx >= 0 && idx < pickerRow.cachedOptions.length) {
                        nodeRoot.session.editControl(nodeRoot.nodeId, "selection", String(pickerRow.cachedOptions[idx]))
                    }
                }
                onActiveFocusChanged: {
                    if (nodeRoot.canDispatchEvents) nodeRoot.session.setFocus(nodeRoot.nodeId, activeFocus)
                }

                indicator: Text {
                    x: combo.width - width - 10
                    y: combo.topPadding + (combo.availableHeight - height) / 2
                    text: "\u25BE"
                    color: combo.activeFocus ? nodeRoot.theme.accent : nodeRoot.theme.textSecondary
                    font.pixelSize: 12
                }

                contentItem: Text {
                    leftPadding: 10
                    rightPadding: 26
                    text: combo.displayText
                    color: nodeRoot.theme.textPrimary
                    font.pixelSize: 13
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }
                background: Rectangle {
                    radius: 8
                    color: nodeRoot.theme.surfaceInput
                    border.width: combo.activeFocus ? 1.5 : 1
                    border.color: combo.activeFocus ? nodeRoot.theme.borderFocus : nodeRoot.theme.border
                }
                delegate: ItemDelegate {
                    width: combo.width
                    highlighted: combo.highlightedIndex === index
                    contentItem: Text {
                        text: String(modelData)
                        color: highlighted ? nodeRoot.theme.accent : nodeRoot.theme.textPrimary
                        font.pixelSize: 13
                        font.weight: combo.currentIndex === index ? Font.DemiBold : Font.Normal
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }
                    background: Rectangle {
                        radius: 6
                        color: highlighted ? nodeRoot.theme.accentSoft : "transparent"
                    }
                }
                popup: Popup {
                    y: combo.height + 4
                    width: combo.width
                    implicitHeight: Math.min(240, contentItem.implicitHeight + 8)
                    padding: 4
                    contentItem: ListView {
                        clip: true
                        implicitHeight: contentHeight
                        model: combo.popup.visible ? combo.delegateModel : null
                        currentIndex: combo.highlightedIndex
                        ScrollIndicator.vertical: ScrollIndicator {}
                    }
                    background: Rectangle {
                        radius: 8
                        color: nodeRoot.theme.surfaceElevated
                        border.width: 1
                        border.color: nodeRoot.theme.border
                    }
                }
            }
        }
    }

    property Component menuComp: Component {
        Button {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: menuBtn
            text: nodeRoot.attrStr("title", nodeRoot.attrStr("label", "Menu")) + " \u25BE"
            enabled: !nodeRoot.effectiveFrozen
            hoverEnabled: true
            leftPadding: 14
            rightPadding: 14
            topPadding: 8
            bottomPadding: 8

            onClicked: popupMenu.open()

            contentItem: Text {
                text: menuBtn.text
                color: nodeRoot.theme.textPrimary
                font.pixelSize: 13
                font.weight: Font.Medium
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle {
                implicitWidth: 110
                implicitHeight: 36
                radius: 8
                color: menuBtn.hovered ? nodeRoot.theme.surfaceElevated : nodeRoot.theme.surfaceBg
                border.width: 1
                border.color: nodeRoot.theme.border
            }

            Menu {
                id: popupMenu
                y: menuBtn.height + 4
                padding: 4
                background: Rectangle {
                    implicitWidth: 180
                    radius: 8
                    color: nodeRoot.theme.surfaceElevated
                    border.width: 1
                    border.color: nodeRoot.theme.border
                }
                Repeater {
                    model: childModel
                    delegate: MenuItem {
                        id: mItem
                        readonly property var childInfo: templatesRoot.childNodeInfoAt(nodeRoot, childModel, index)
                        text: childInfo && childInfo.displayText ? String(childInfo.displayText) : ("Item " + (index + 1))
                        onTriggered: {
                            var targetChildId = String(model.childNodeId || "")
                            if (nodeRoot.canDispatchEvents && !model.isStatic && targetChildId !== "" && targetChildId !== "0") {
                                nodeRoot.session.activate(targetChildId)
                            }
                        }
                        contentItem: Text {
                            text: mItem.text
                            color: mItem.highlighted ? nodeRoot.theme.accent : nodeRoot.theme.textPrimary
                            font.pixelSize: 13
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                        }
                        background: Rectangle {
                            radius: 6
                            color: mItem.highlighted ? nodeRoot.theme.accentSoft : "transparent"
                        }
                    }
                }
            }
        }
    }

    property Component datePickerComp: Component {
        RowLayout {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            spacing: 10
            Text {
                visible: nodeRoot.attrStr("label", "") !== ""
                text: nodeRoot.attrStr("label", "")
                color: nodeRoot.theme.textSecondary
                font.pixelSize: 13
            }
            TextField {
                id: dpField
                readonly property string incomingDate: nodeRoot.effectiveControlDate("2026-01-01")
                property var unackedTexts: []
                implicitWidth: 150
                implicitHeight: 36
                enabled: !nodeRoot.attrBool("disabled", false) && !nodeRoot.effectiveFrozen
                placeholderText: "YYYY-MM-DD"
                placeholderTextColor: nodeRoot.theme.textMuted
                color: nodeRoot.theme.textPrimary
                selectionColor: nodeRoot.theme.accent
                selectedTextColor: nodeRoot.theme.accentText
                font.family: "Menlo"
                font.pixelSize: 12
                leftPadding: 10
                rightPadding: 10
                Component.onCompleted: {
                    text = incomingDate
                    unackedTexts = []
                }
                onIncomingDateChanged: {
                    if (!activeFocus) {
                        unackedTexts = []
                        if (text !== incomingDate) text = incomingDate
                        return
                    }
                    var ackIdx = unackedTexts.indexOf(incomingDate)
                    if (ackIdx >= 0) {
                        unackedTexts = unackedTexts.slice(ackIdx + 1)
                        return
                    }
                    unackedTexts = []
                    if (text !== incomingDate) text = incomingDate
                }
                onTextEdited: {
                    if (nodeRoot.canDispatchEvents) {
                        var nextQ = unackedTexts.slice(-31)
                        nextQ.push(text)
                        unackedTexts = nextQ
                        nodeRoot.session.editControl(nodeRoot.nodeId, "date", text)
                    }
                }
                background: Rectangle {
                    radius: 8
                    color: nodeRoot.theme.surfaceInput
                    border.width: dpField.activeFocus ? 1.5 : 1
                    border.color: dpField.activeFocus ? nodeRoot.theme.borderFocus : nodeRoot.theme.border
                }
            }
        }
    }

    property Component colorPickerComp: Component {
        RowLayout {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: cpRow
            spacing: 10
            readonly property string incomingHex: nodeRoot.effectiveControlColor("#7aa2f7")
            property string currentHex: "#7aa2f7"
            readonly property var presets: ["#7aa2f7", "#9ece6a", "#e0af68", "#f7768e", "#bb9af7", "#7dcfff"]

            Component.onCompleted: currentHex = incomingHex
            onIncomingHexChanged: {
                if (currentHex !== incomingHex) currentHex = incomingHex
            }

            Text {
                visible: nodeRoot.attrStr("label", "") !== ""
                text: nodeRoot.attrStr("label", "")
                color: nodeRoot.theme.textSecondary
                font.pixelSize: 13
            }
            Rectangle {
                width: 24
                height: 24
                radius: 6
                color: cpRow.currentHex
                border.width: 1
                border.color: nodeRoot.theme.border
            }
            RowLayout {
                spacing: 4
                Repeater {
                    model: cpRow.presets
                    delegate: Rectangle {
                        width: 18
                        height: 18
                        radius: 9
                        color: modelData
                        border.width: cpRow.currentHex.toLowerCase() === String(modelData).toLowerCase() ? 2 : 1
                        border.color: cpRow.currentHex.toLowerCase() === String(modelData).toLowerCase()
                                      ? nodeRoot.theme.textPrimary : nodeRoot.theme.border
                        MouseArea {
                            anchors.fill: parent
                            enabled: !nodeRoot.effectiveFrozen
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                cpRow.currentHex = String(modelData)
                                if (nodeRoot.canDispatchEvents) {
                                    nodeRoot.session.editControl(nodeRoot.nodeId, "color", cpRow.currentHex)
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    property Component gaugeComp: Component {
        Item {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: gHost
            readonly property real minVal: nodeRoot.attrNum("min", 0)
            readonly property real maxVal: Math.max(minVal + 0.0001, nodeRoot.attrNum("max", 100))
            readonly property real val: Math.max(minVal, Math.min(maxVal, nodeRoot.attrNum("value", 0)))
            readonly property real frac: (val - minVal) / (maxVal - minVal)
            readonly property bool isCircular: nodeRoot.attrStr("gaugeStyle", "linear").toLowerCase().indexOf("circ") >= 0
            readonly property string gLabel: nodeRoot.attrStr("label", nodeRoot.displayText)

            implicitWidth: isCircular ? 88 : 220
            implicitHeight: isCircular ? 88 : 42

            ColumnLayout {
                anchors.fill: parent
                visible: !gHost.isCircular
                spacing: 5
                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        Layout.fillWidth: true
                        text: gHost.gLabel
                        color: nodeRoot.theme.textSecondary
                        font.pixelSize: 12
                    }
                    Text {
                        text: Math.round(gHost.frac * 100) + "%"
                        color: nodeRoot.theme.accent
                        font.pixelSize: 12
                        font.weight: Font.Bold
                        font.family: "Menlo"
                    }
                }
                Rectangle {
                    Layout.fillWidth: true
                    height: 8
                    radius: 4
                    color: nodeRoot.theme.surfaceInput
                    border.width: 1
                    border.color: nodeRoot.theme.border
                    Rectangle {
                        width: gHost.frac * parent.width
                        height: parent.height
                        radius: 4
                        color: nodeRoot.style.hasColor ? nodeRoot.style.color : nodeRoot.theme.accent
                    }
                }
            }

            Canvas {
                id: gaugeArc
                anchors.fill: parent
                visible: gHost.isCircular
                antialiasing: true
                Connections {
                    target: gHost
                    function onFracChanged() { gaugeArc.requestPaint() }
                }
                onPaint: {
                    var ctx = getContext("2d")
                    ctx.reset()
                    var cx = width * 0.5
                    var cy = height * 0.5
                    var r = Math.min(width, height) * 0.4
                    var start = Math.PI * 0.75
                    var sweep = Math.PI * 1.5
                    ctx.lineWidth = 7
                    ctx.lineCap = "round"
                    ctx.beginPath()
                    ctx.arc(cx, cy, r, start, start + sweep, false)
                    ctx.strokeStyle = String(nodeRoot.theme.border)
                    ctx.stroke()

                    ctx.beginPath()
                    ctx.arc(cx, cy, r, start, start + sweep * gHost.frac, false)
                    ctx.strokeStyle = nodeRoot.style.hasColor ? String(nodeRoot.style.color) : String(nodeRoot.theme.accent)
                    ctx.stroke()
                }
                Text {
                    anchors.centerIn: parent
                    text: Math.round(gHost.frac * 100) + "%"
                    color: nodeRoot.theme.textPrimary
                    font.pixelSize: 14
                    font.weight: Font.Bold
                    font.family: "Menlo"
                }
            }
        }
    }

    property Component tabBarComp: Component {
        Rectangle {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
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
                        nodeId: model.isStatic ? "" : String(model.childNodeId)
                        staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                        parentOrientation: "horizontal"
                        isFrozenSnapshot: nodeRoot.effectiveFrozen
                    }
                }
            }
        }
    }

    property Component tabButtonComp: Component {
        Button {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: tbtn
            readonly property bool isSelected: nodeRoot.attrBool("checked", nodeRoot.attrBool("selected", false))
            text: nodeRoot.displayText
            enabled: !nodeRoot.effectiveFrozen
            hoverEnabled: true
            leftPadding: 14
            rightPadding: 14
            topPadding: 7
            bottomPadding: 7

            onClicked: {
                if (nodeRoot.canDispatchEvents) {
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

    property Component tabViewComp: Component {
        ColumnLayout {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: tvCol
            readonly property int incomingIdx: Math.max(0, Math.round(nodeRoot.attrNum("currentIndex", nodeRoot.attrNum("selection", 0))))
            property int activeIdx: 0
            spacing: 10

            Component.onCompleted: activeIdx = incomingIdx
            onIncomingIdxChanged: {
                if (activeIdx !== incomingIdx) activeIdx = incomingIdx
            }

            RowLayout {
                spacing: 6
                Repeater {
                    model: childModel
                    delegate: Button {
                        readonly property var info: templatesRoot.childNodeInfoAt(nodeRoot, childModel, index)
                        readonly property bool sel: tvCol.activeIdx === index
                        text: (info && info.attrs && info.attrs.title) ? String(info.attrs.title) : ("Tab " + (index + 1))
                        onClicked: {
                            tvCol.activeIdx = index
                            if (nodeRoot.canDispatchEvents) {
                                nodeRoot.session.editControl(nodeRoot.nodeId, "selection", String(index))
                            }
                        }
                        leftPadding: 12
                        rightPadding: 12
                        topPadding: 6
                        bottomPadding: 6
                        contentItem: Text {
                            text: parent.text
                            color: parent.sel ? nodeRoot.theme.accentText : nodeRoot.theme.textSecondary
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }
                        background: Rectangle {
                            radius: 7
                            color: parent.sel ? nodeRoot.theme.accent : nodeRoot.theme.surfaceBg
                            border.width: 1
                            border.color: nodeRoot.theme.border
                        }
                    }
                }
            }

            Item {
                Layout.fillWidth: true
                implicitHeight: {
                    var activeSlot = tvPages.itemAt(tvCol.activeIdx)
                    return activeSlot ? activeSlot.implicitHeight : 40
                }
                Repeater {
                    id: tvPages
                    model: childModel
                    delegate: FyreChildSlot {
                        width: parent.width
                        visible: index === tvCol.activeIdx
                        session: nodeRoot.session
                        theme: nodeRoot.theme
                        nodeId: model.isStatic ? "" : String(model.childNodeId)
                        staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                        parentOrientation: "vertical"
                        isFrozenSnapshot: nodeRoot.effectiveFrozen
                    }
                }
            }
        }
    }

    property Component progressBarComp: Component {
        ProgressBar {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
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
                id: pbTrack
                implicitHeight: 8
                clip: true
                Rectangle {
                    id: pbFill
                    property real indetProgress: 0.0
                    x: pb.indeterminate ? (-width + (pbTrack.width + width) * indetProgress) : 0
                    width: pb.indeterminate ? Math.max(24, pbTrack.width * 0.35) : pb.visualPosition * pbTrack.width
                    height: parent.height
                    radius: 4
                    color: nodeRoot.style.hasColor ? nodeRoot.style.color : nodeRoot.theme.accent

                    NumberAnimation on indetProgress {
                        from: 0.0
                        to: 1.0
                        duration: 1350
                        loops: Animation.Infinite
                        easing.type: Easing.InOutQuad
                        running: pb.indeterminate && pb.visible && !nodeRoot.reducedMotion
                    }
                    Behavior on width {
                        enabled: !pb.indeterminate && !nodeRoot.reducedMotion
                        NumberAnimation { duration: nodeRoot.reducedMotion ? 0 : 220; easing.type: Easing.OutCubic }
                    }
                }
            }
        }
    }

    property Component busyIndicatorComp: Component {
        Item {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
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
                    running: busy.isRunning && !nodeRoot.reducedMotion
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
    // MEDIA, FONTS & ANIMATIONS
    // -------------------------------------------------------------------------
    property Component imageComp: Component {
        Rectangle {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: imgBox
            readonly property string imgSrc: nodeRoot.attrStr("source", nodeRoot.attrStr("src", ""))
            readonly property var loaderObj: nodeRoot.session ? nodeRoot.session.imageLoader : null
            readonly property bool isSimulated404: imgSrc === "image://fyre/broken" || imgSrc.endsWith("/broken")
            readonly property string fallbackLabel: nodeRoot.attrStr("errorText", "Asset unavailable (404)")
            property string currentPhase: "empty"
            property string safeSource: ""

            function syncImageSource() {
                if (imgSrc === "" || isSimulated404) {
                    currentPhase = "failure"
                    safeSource = ""
                    return
                }
                if (imgSrc.indexOf("image://fyre/") === 0) {
                    currentPhase = "success"
                    safeSource = imgSrc
                    return
                }
                if (loaderObj) {
                    currentPhase = String(loaderObj.phaseForUrl(imgSrc))
                    safeSource = String(loaderObj.resolvedImageSource(imgSrc))
                    if (currentPhase === "empty" && safeSource !== "") {
                        loaderObj.requestLoad(imgSrc)
                        currentPhase = String(loaderObj.phaseForUrl(imgSrc))
                    }
                } else {
                    currentPhase = "failure"
                    safeSource = ""
                }
            }

            Component.onCompleted: syncImageSource()
            onImgSrcChanged: syncImageSource()

            Connections {
                target: imgBox.loaderObj
                function onImagePhaseChanged(url, phase) {
                    if (String(url) === imgBox.imgSrc) {
                        imgBox.syncImageSource()
                    }
                }
            }

            implicitWidth: nodeRoot.style.hasWidth ? Number(nodeRoot.style.width) : nodeRoot.attrNum("width", 260)
            implicitHeight: nodeRoot.style.hasHeight ? Number(nodeRoot.style.height) : nodeRoot.attrNum("height", 150)
            radius: nodeRoot.style.hasRadius ? Number(nodeRoot.style.radius) : 10
            color: nodeRoot.theme.surfaceInput
            border.width: 1
            border.color: (imgBox.isSimulated404 || imgBox.currentPhase === "failure" || img.status === Image.Error)
                          ? nodeRoot.theme.danger
                          : nodeRoot.theme.border
            clip: true

            Image {
                id: img
                readonly property real dpr: Screen.devicePixelRatio > 0 ? Screen.devicePixelRatio : 1.0
                anchors.fill: parent
                source: (imgBox.currentPhase === "success" && imgBox.safeSource !== "") ? imgBox.safeSource : ""
                sourceSize.width: Math.max(1, Math.round((width > 0 ? width : imgBox.implicitWidth) * dpr))
                sourceSize.height: Math.max(1, Math.round((height > 0 ? height : imgBox.implicitHeight) * dpr))
                fillMode: nodeRoot.style.contentMode === "fit"
                          ? Image.PreserveAspectFit
                          : (nodeRoot.style.contentMode === "fill"
                             ? Image.PreserveAspectCrop
                             : (Boolean(nodeRoot.style.resizable) ? Image.Stretch : Image.PreserveAspectCrop))
                asynchronous: true
                smooth: true
                mipmap: true
                visible: !imgBox.isSimulated404 && imgBox.currentPhase === "success" && status === Image.Ready
            }

            ColumnLayout {
                anchors.centerIn: parent
                visible: imgBox.isSimulated404 || imgBox.currentPhase === "failure" || img.status === Image.Error || imgBox.imgSrc === ""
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

    property Component asyncImageComp: Component {
        Item {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: asyncHost
            readonly property string imgUrl: nodeRoot.attrStr("url", nodeRoot.attrStr("source", nodeRoot.attrStr("src", "")))
            readonly property var loaderObj: nodeRoot.session ? nodeRoot.session.imageLoader : null
            property string currentPhase: "empty"
            property string resolvedSource: ""

            implicitWidth: nodeRoot.style.hasWidth ? Number(nodeRoot.style.width) : nodeRoot.attrNum("width", 240)
            implicitHeight: nodeRoot.style.hasHeight ? Number(nodeRoot.style.height) : nodeRoot.attrNum("height", 140)

            function refreshPhase() {
                if (imgUrl === "") {
                    currentPhase = "empty"
                    resolvedSource = ""
                    return
                }
                if (imgUrl.indexOf("image://fyre/") === 0) {
                    if (imgUrl.endsWith("/broken")) {
                        currentPhase = "failure"
                        resolvedSource = ""
                    } else {
                        currentPhase = "success"
                        resolvedSource = imgUrl
                    }
                    return
                }
                if (loaderObj) {
                    currentPhase = String(loaderObj.phaseForUrl(imgUrl))
                    resolvedSource = String(loaderObj.resolvedImageSource(imgUrl))
                }
            }

            Component.onCompleted: {
                if (loaderObj && imgUrl !== "" && imgUrl.indexOf("image://fyre/") !== 0) {
                    loaderObj.requestLoad(imgUrl)
                }
                refreshPhase()
            }

            onImgUrlChanged: {
                if (loaderObj && imgUrl !== "" && imgUrl.indexOf("image://fyre/") !== 0) {
                    loaderObj.requestLoad(imgUrl)
                }
                refreshPhase()
            }

            Connections {
                target: asyncHost.loaderObj
                function onImagePhaseChanged(url, phase) {
                    if (String(url) === asyncHost.imgUrl) {
                        asyncHost.refreshPhase()
                    }
                }
            }

            function findSlotIndex(slotName) {
                for (var i = 0; i < childModel.count; ++i) {
                    var info = templatesRoot.childNodeInfoAt(nodeRoot, childModel, i)
                    if (info && info.templateSlot === slotName) {
                        return i
                    }
                }
                return -1
            }

            readonly property int emptySlotIdx: findSlotIndex("phase.empty")
            readonly property int successSlotIdx: findSlotIndex("phase.success")
            readonly property int failureSlotIdx: findSlotIndex("phase.failure")

            Rectangle {
                anchors.fill: parent
                radius: nodeRoot.style.hasRadius ? Number(nodeRoot.style.radius) : 10
                color: nodeRoot.theme.surfaceInput
                border.width: 1
                border.color: asyncHost.currentPhase === "failure" ? nodeRoot.theme.danger : nodeRoot.theme.border
                clip: true

                Image {
                    readonly property real dpr: Screen.devicePixelRatio > 0 ? Screen.devicePixelRatio : 1.0
                    anchors.fill: parent
                    visible: asyncHost.currentPhase === "success" && asyncHost.resolvedSource !== "" && asyncHost.successSlotIdx < 0
                    source: asyncHost.resolvedSource
                    sourceSize.width: Math.max(1, Math.round((width > 0 ? width : asyncHost.implicitWidth) * dpr))
                    sourceSize.height: Math.max(1, Math.round((height > 0 ? height : asyncHost.implicitHeight) * dpr))
                    fillMode: nodeRoot.style.contentMode === "fit"
                              ? Image.PreserveAspectFit
                              : (nodeRoot.style.contentMode === "fill"
                                 ? Image.PreserveAspectCrop
                                 : (Boolean(nodeRoot.style.resizable) ? Image.Stretch : Image.PreserveAspectCrop))
                    asynchronous: true
                    smooth: true
                    mipmap: true
                }

                // Default empty / loading visual when no phase.empty slot provided
                Text {
                    anchors.centerIn: parent
                    visible: (asyncHost.currentPhase === "empty" || asyncHost.currentPhase === "loading") && asyncHost.emptySlotIdx < 0
                    text: asyncHost.currentPhase === "loading" ? "Loading..." : "No Image"
                    color: nodeRoot.theme.textMuted
                    font.pixelSize: 12
                }

                // Default failure visual when no phase.failure slot provided
                Text {
                    anchors.centerIn: parent
                    visible: asyncHost.currentPhase === "failure" && asyncHost.failureSlotIdx < 0
                    text: "\u26A0 Image failed"
                    color: nodeRoot.theme.danger
                    font.pixelSize: 12
                }

                // Named phase template slots
                Repeater {
                    model: childModel
                    delegate: FyreChildSlot {
                        anchors.centerIn: parent
                        readonly property var info: templatesRoot.childNodeInfoAt(nodeRoot, childModel, index)
                        readonly property string slotName: info && info.templateSlot ? String(info.templateSlot) : ""
                        visible: (slotName === "phase.empty" && (asyncHost.currentPhase === "empty" || asyncHost.currentPhase === "loading"))
                                 || (slotName === "phase.success" && asyncHost.currentPhase === "success")
                                 || (slotName === "phase.failure" && asyncHost.currentPhase === "failure")
                        session: nodeRoot.session
                        theme: nodeRoot.theme
                        nodeId: model.isStatic ? "" : String(model.childNodeId)
                        staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                        parentOrientation: "vertical"
                        isFrozenSnapshot: nodeRoot.effectiveFrozen
                    }
                }
            }
        }
    }

    property Component fontFaceComp: Component {
        Item {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            implicitWidth: 0
            implicitHeight: 0
            visible: false
            Component.onCompleted: {
                if (nodeRoot.canDispatchEvents) {
                    var fam = nodeRoot.attrStr("family", "")
                    var src = nodeRoot.attrStr("src", nodeRoot.attrStr("source", ""))
                    if (fam !== "" && src !== "") {
                        nodeRoot.session.loadFontFaceNode(
                            nodeRoot.nodeId,
                            fam,
                            src,
                            nodeRoot.attrStr("weight", "400"),
                            nodeRoot.attrStr("style", "normal"),
                            nodeRoot.attrStr("display", "swap"))
                    }
                }
            }
        }
    }

    property Component iconComp: Component {
        Rectangle {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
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

    property Component animatedBoxComp: Component {
        Item {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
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
                    enabled: !nodeRoot.reducedMotion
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
                        enabled: !nodeRoot.reducedMotion
                        NumberAnimation {
                            duration: nodeRoot.reducedMotion ? 0 : animTrack.animDuration
                            easing.type: animTrack.animCurve === "linear" ? Easing.Linear : Easing.OutCubic
                        }
                    }
                    Behavior on scale {
                        enabled: !nodeRoot.reducedMotion
                        SpringAnimation { spring: 4.0; damping: 0.3 }
                    }
                    Behavior on rotation {
                        enabled: !nodeRoot.reducedMotion
                        NumberAnimation { duration: nodeRoot.reducedMotion ? 0 : 480; easing.type: Easing.InOutCubic }
                    }
                    Behavior on opacity {
                        enabled: !nodeRoot.reducedMotion
                        NumberAnimation { duration: nodeRoot.reducedMotion ? 0 : 300 }
                    }
                    Behavior on color {
                        enabled: !nodeRoot.reducedMotion
                        ColorAnimation { duration: nodeRoot.reducedMotion ? 0 : 320 }
                    }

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

    property Component phaseAnimatorComp: Component {
        Item {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: phaseHost
            readonly property bool isRunning: nodeRoot.attrBool("running", true) && !nodeRoot.reducedMotion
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

    property Component keyframeAnimatorComp: Component {
        Item {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: kfHost
            readonly property bool isRunning: nodeRoot.attrBool("running", true) && !nodeRoot.reducedMotion
            readonly property int stepMs: Math.max(80, Math.round(nodeRoot.attrNum("duration", 1200) / 4))
            implicitWidth: Math.max(76, kfInner.implicitWidth + 16)
            implicitHeight: Math.max(64, kfInner.implicitHeight + 16)

            Item {
                id: kfInner
                anchors.centerIn: parent
                implicitWidth: childModel.count > 0 ? kfCol.implicitWidth : 44
                implicitHeight: childModel.count > 0 ? kfCol.implicitHeight : 44

                SequentialAnimation {
                    running: kfHost.isRunning
                    loops: Animation.Infinite
                    ParallelAnimation {
                        NumberAnimation { target: kfInner; property: "scale"; from: 1.0; to: 1.16; duration: kfHost.stepMs; easing.type: Easing.OutCubic }
                        NumberAnimation { target: kfInner; property: "rotation"; from: 0; to: -8; duration: kfHost.stepMs; easing.type: Easing.OutCubic }
                    }
                    ParallelAnimation {
                        NumberAnimation { target: kfInner; property: "scale"; from: 1.16; to: 0.92; duration: kfHost.stepMs; easing.type: Easing.InOutQuad }
                        NumberAnimation { target: kfInner; property: "rotation"; from: -8; to: 8; duration: kfHost.stepMs; easing.type: Easing.InOutQuad }
                    }
                    ParallelAnimation {
                        NumberAnimation { target: kfInner; property: "scale"; from: 0.92; to: 1.0; duration: kfHost.stepMs; easing.type: Easing.OutBack }
                        NumberAnimation { target: kfInner; property: "rotation"; from: 8; to: 0; duration: kfHost.stepMs; easing.type: Easing.OutBack }
                    }
                    PauseAnimation { duration: kfHost.stepMs }
                }

                Rectangle {
                    visible: childModel.count === 0
                    anchors.centerIn: parent
                    width: 44
                    height: 44
                    radius: 12
                    color: nodeRoot.theme.accent
                    Text {
                        anchors.centerIn: parent
                        text: nodeRoot.displayText !== "" ? nodeRoot.displayText : "KF"
                        color: nodeRoot.theme.accentText
                        font.pixelSize: 12
                        font.weight: Font.Bold
                    }
                }

                ColumnLayout {
                    id: kfCol
                    visible: childModel.count > 0
                    Repeater {
                        model: childModel
                        delegate: FyreChildSlot {
                            session: nodeRoot.session
                            theme: nodeRoot.theme
                            nodeId: model.isStatic ? "" : String(model.childNodeId)
                            staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                            parentOrientation: "vertical"
                            isFrozenSnapshot: nodeRoot.effectiveFrozen
                        }
                    }
                }
            }
        }
    }

    property Component animatedCounterComp: Component {
        Text {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: animCnt
            property real numericVal: nodeRoot.attrNum("value", Number(nodeRoot.displayText) || 0)
            Behavior on numericVal {
                enabled: !nodeRoot.reducedMotion
                NumberAnimation { duration: nodeRoot.reducedMotion ? 0 : 360; easing.type: Easing.OutCubic }
            }
            text: nodeRoot.attrStr("prefix", "") + Math.round(numericVal).toLocaleString() + nodeRoot.attrStr("suffix", "")
            color: nodeRoot.style.hasColor ? nodeRoot.style.color : nodeRoot.theme.accent
            font.pixelSize: nodeRoot.style.hasFontSize ? Number(nodeRoot.style.fontSize) : 34
            font.weight: Font.Bold
            font.family: "Menlo"
        }
    }

    property Component animatedVisibilityComp: Component {
        Item {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            readonly property bool shown: nodeRoot.attrBool("shown", nodeRoot.attrBool("expanded", true))
            clip: true
            implicitWidth: innerVis.implicitWidth
            implicitHeight: shown ? innerVis.implicitHeight : 0
            opacity: shown ? 1.0 : 0.0

            Behavior on implicitHeight {
                enabled: !nodeRoot.reducedMotion
                NumberAnimation { duration: nodeRoot.reducedMotion ? 0 : 220; easing.type: Easing.OutCubic }
            }
            Behavior on opacity {
                enabled: !nodeRoot.reducedMotion
                NumberAnimation { duration: nodeRoot.reducedMotion ? 0 : 180 }
            }

            ColumnLayout {
                id: innerVis
                width: parent.width
                spacing: nodeRoot.effectiveSpacing(8)

                Repeater {
                    model: childModel
                    delegate: FyreChildSlot {
                        session: nodeRoot.session
                        theme: nodeRoot.theme
                        nodeId: model.isStatic ? "" : String(model.childNodeId)
                        staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                        parentOrientation: "vertical"
                        isFrozenSnapshot: nodeRoot.effectiveFrozen
                    }
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // NAVIGATION & OVERLAYS (Link, NavigationLink, Modal, Sheet, Dialog)
    // -------------------------------------------------------------------------
    property Component linkComp: Component {
        Button {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: lnk
            text: nodeRoot.displayText
            enabled: !nodeRoot.effectiveFrozen
            hoverEnabled: true
            leftPadding: 4
            rightPadding: 4
            topPadding: 4
            bottomPadding: 4

            onClicked: {
                if (nodeRoot.canDispatchEvents) {
                    nodeRoot.session.activate(nodeRoot.nodeId)
                }
            }
            onActiveFocusChanged: {
                if (nodeRoot.canDispatchEvents) nodeRoot.session.setFocus(nodeRoot.nodeId, activeFocus)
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

    property Component modalComp: Component {
        Item {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
            id: modalHolder
            readonly property bool isOpen: nodeRoot.attrBool("open", false)
            implicitWidth: 0
            implicitHeight: 0

            function syncOpenState() {
                if (isOpen) {
                    if (!popup.opened) popup.open()
                } else {
                    if (popup.opened || popup.visible) popup.close()
                }
            }
            onIsOpenChanged: syncOpenState()
            Component.onCompleted: if (isOpen) syncOpenState()

            Popup {
                id: popup
                parent: modalHolder.Overlay.overlay ? modalHolder.Overlay.overlay : modalHolder
                anchors.centerIn: parent
                modal: true
                focus: true
                closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
                width: Math.min(480, Math.max(260, (parent ? parent.width : 640) - 48))
                padding: 20

                onClosed: {
                    if (modalHolder.isOpen && nodeRoot.canDispatchEvents) {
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
                            text: nodeRoot.attrStr("title", nodeRoot.canonicalTag === "Dialog" ? "Dialog" : "Modal Sheet")
                            color: nodeRoot.theme.textPrimary
                            font.pixelSize: 16
                            font.weight: Font.DemiBold
                        }
                        Button {
                            id: closeModalBtn
                            text: "\u2715"
                            onClicked: {
                                if (nodeRoot.canDispatchEvents) {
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
                            nodeId: model.isStatic ? "" : String(model.childNodeId)
                            staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                            parentOrientation: "vertical"
                            isFrozenSnapshot: nodeRoot.effectiveFrozen
                        }
                    }
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // FAULT ISOLATION (UNKNOWN TAGS & BROKEN CUSTOM VIEWS)
    // -------------------------------------------------------------------------
    property Component unknownTagComp: Component {
        Rectangle {
            readonly property var nodeRoot: (parent && parent.hostNode) ? parent.hostNode : templatesRoot._emptyNode
            readonly property var childModel: (parent && parent.hostChildModel) ? parent.hostChildModel : templatesRoot._emptyModel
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
                        text: (nodeRoot.customQmlUrl !== ""
                               ? "Fault-isolated custom view <" + nodeRoot.rawTag + ">"
                               : "Fault-isolated unknown tag <" + nodeRoot.rawTag + ">")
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
                        nodeId: model.isStatic ? "" : String(model.childNodeId)
                        staticNodeData: model.isStatic ? nodeRoot.staticChildren[model.staticIdx] : null
                        parentOrientation: "vertical"
                        isFrozenSnapshot: nodeRoot.effectiveFrozen
                    }
                }
            }
        }
    }
}
