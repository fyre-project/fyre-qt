import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: dialogRoot

    required property var session
    required property var theme

    readonly property var dialogData: session && session.activeDialog ? session.activeDialog : ({ active: false })
    readonly property bool isOpen: Boolean(dialogData && dialogData.active)
    readonly property string kind: dialogData && dialogData.kind ? String(dialogData.kind) : "alert"
    readonly property int queueCount: session ? Number(session.pendingDialogCount || 0) : 0

    visible: isOpen
    z: 100

    onIsOpenChanged: {
        if (isOpen && kind === "prompt") {
            promptInput.text = dialogData.defaultText ? String(dialogData.defaultText) : ""
            promptInput.forceActiveFocus()
        }
    }

    onDialogDataChanged: {
        if (isOpen && kind === "prompt") {
            promptInput.text = dialogData.defaultText ? String(dialogData.defaultText) : ""
        }
    }

    Rectangle {
        anchors.fill: parent
        color: theme.isDark ? "#b3090b12" : "#80101828"

        MouseArea {
            anchors.fill: parent
            onClicked: {
                if (dialogRoot.kind === "alert") {
                    dialogRoot.session.respondDialog(true, "")
                }
            }
        }
    }

    Rectangle {
        id: card
        anchors.centerIn: parent
        width: Math.min(parent.width - 48, 440)
        implicitHeight: dialogColumn.implicitHeight + 40
        height: implicitHeight
        radius: 14
        color: theme.surfaceElevated
        border.width: 1
        border.color: theme.borderFocus
        Accessible.role: Accessible.Dialog
        Accessible.name: dialogRoot.dialogData && dialogRoot.dialogData.title ? String(dialogRoot.dialogData.title) : "Dialog"

        ColumnLayout {
            id: dialogColumn
            anchors.fill: parent
            anchors.margins: 20
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Rectangle {
                    width: 8
                    height: 8
                    radius: 4
                    color: dialogRoot.kind === "confirm" ? theme.warning
                         : dialogRoot.kind === "prompt" ? theme.info
                         : theme.accent
                }

                Text {
                    Layout.fillWidth: true
                    text: dialogRoot.dialogData && dialogRoot.dialogData.title
                          ? String(dialogRoot.dialogData.title)
                          : "Dialog"
                    color: theme.textPrimary
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                    wrapMode: Text.WordWrap
                }

                Rectangle {
                    visible: dialogRoot.queueCount > 1
                    radius: 6
                    color: theme.surfaceBg
                    border.width: 1
                    border.color: theme.border
                    implicitWidth: queueTag.implicitWidth + 12
                    implicitHeight: queueTag.implicitHeight + 6

                    Text {
                        id: queueTag
                        anchors.centerIn: parent
                        text: "1 / " + dialogRoot.queueCount
                        color: theme.textSecondary
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                    }
                }

                Rectangle {
                    radius: 6
                    color: theme.accentSoft
                    implicitWidth: kindTag.implicitWidth + 14
                    implicitHeight: kindTag.implicitHeight + 6

                    Text {
                        id: kindTag
                        anchors.centerIn: parent
                        text: dialogRoot.kind.toUpperCase()
                        color: theme.accent
                        font.pixelSize: 10
                        font.weight: Font.Bold
                    }
                }
            }

            Text {
                Layout.fillWidth: true
                text: dialogRoot.dialogData && dialogRoot.dialogData.message
                      ? String(dialogRoot.dialogData.message)
                      : ""
                color: theme.textSecondary
                font.pixelSize: 13
                lineHeight: 1.35
                wrapMode: Text.WordWrap
            }

            TextField {
                id: promptInput
                Layout.fillWidth: true
                visible: dialogRoot.kind === "prompt"
                color: theme.textPrimary
                placeholderTextColor: theme.textMuted
                placeholderText: "Enter value..."
                font.pixelSize: 13
                leftPadding: 12
                rightPadding: 12
                topPadding: 9
                bottomPadding: 9
                background: Rectangle {
                    radius: 8
                    color: theme.surfaceInput
                    border.width: 1
                    border.color: promptInput.activeFocus ? theme.borderFocus : theme.border
                }
                onAccepted: dialogRoot.session.respondDialog(true, promptInput.text)
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 4
                spacing: 10

                Item { Layout.fillWidth: true }

                Button {
                    id: cancelBtn
                    visible: dialogRoot.kind !== "alert"
                    text: dialogRoot.dialogData && dialogRoot.dialogData.cancelLabel
                          ? String(dialogRoot.dialogData.cancelLabel)
                          : "Cancel"
                    onClicked: dialogRoot.session.respondDialog(false, "")
                    leftPadding: 16
                    rightPadding: 16
                    topPadding: 8
                    bottomPadding: 8
                    contentItem: Text {
                        text: cancelBtn.text
                        color: theme.textPrimary
                        font.pixelSize: 13
                        font.weight: Font.Medium
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        radius: 8
                        color: cancelBtn.hovered ? theme.surfaceBg : "transparent"
                        border.width: 1
                        border.color: theme.border
                    }
                }

                Button {
                    id: okBtn
                    text: dialogRoot.dialogData && dialogRoot.dialogData.confirmLabel
                          ? String(dialogRoot.dialogData.confirmLabel)
                          : "OK"
                    onClicked: dialogRoot.session.respondDialog(true, promptInput.text)
                    leftPadding: 18
                    rightPadding: 18
                    topPadding: 8
                    bottomPadding: 8
                    contentItem: Text {
                        text: okBtn.text
                        color: theme.accentText
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        radius: 8
                        color: okBtn.hovered ? theme.accentHover : theme.accent
                    }
                }
            }
        }
    }
}
