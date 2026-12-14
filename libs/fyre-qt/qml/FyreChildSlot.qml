import QtQuick
import QtQuick.Layouts

Loader {
    id: slot

    property var session: null
    property var theme: ({})
    property string nodeId: ""
    property var staticNodeData: null
    property string parentOrientation: "vertical"
    property bool isFrozenSnapshot: false

    visible: item ? item.nodeVisible : true

    Layout.fillWidth: item ? item.Layout.fillWidth : false
    Layout.fillHeight: item ? item.Layout.fillHeight : false
    Layout.preferredWidth: item ? item.Layout.preferredWidth : -1
    Layout.preferredHeight: item ? item.Layout.preferredHeight : -1
    Layout.minimumWidth: item ? item.Layout.minimumWidth : -1
    Layout.minimumHeight: item ? item.Layout.minimumHeight : -1
    Layout.maximumWidth: item ? item.Layout.maximumWidth : Number.POSITIVE_INFINITY
    Layout.maximumHeight: item ? item.Layout.maximumHeight : Number.POSITIVE_INFINITY
    Layout.alignment: item ? item.Layout.alignment : (Qt.AlignTop | Qt.AlignLeft)

    source: Qt.resolvedUrl("FyreNodeView.qml")

    onLoaded: {
        item.session = Qt.binding(function() { return slot.session })
        item.theme = Qt.binding(function() { return slot.theme })
        item.nodeId = Qt.binding(function() { return slot.nodeId })
        item.staticNodeData = Qt.binding(function() { return slot.staticNodeData })
        item.parentOrientation = Qt.binding(function() { return slot.parentOrientation })
        item.isFrozenSnapshot = Qt.binding(function() { return slot.isFrozenSnapshot })
    }
}
