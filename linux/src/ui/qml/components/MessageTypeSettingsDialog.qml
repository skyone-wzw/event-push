import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Dialog {
    id: root
    property string typeKey: ""
    property string typeDisplayName: ""
    property int messageCount: 0

    title: typeDisplayName + "设置"
    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(400, parent ? parent.width - 48 : 400)
    standardButtons: Dialog.Close

    ColumnLayout {
        width: parent.width
        spacing: 14

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Label {
                    text: "显示通知"
                    font.pixelSize: 15
                }
                Label {
                    text: "关闭后仍保留消息记录"
                    font.pixelSize: 12
                    opacity: 0.68
                }
            }

            Switch {
                checked: appController.activeTypeNotifyEnabled
                onToggled: appController.setTypeNotifyEnabled(root.typeKey, checked)
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: palette.mid
            opacity: 0.25
        }

        Button {
            Layout.fillWidth: true
            flat: true
            enabled: root.messageCount > 0
            text: "清空消息记录"
            Material.foreground: enabled ? Material.color(Material.Red) : undefined
            onClicked: {
                root.close()
                clearConfirmDialog.open()
            }
        }
    }

    Dialog {
        id: clearConfirmDialog
        title: "清空消息记录"
        modal: true
        anchors.centerIn: Overlay.overlay
        width: Math.min(380, parent ? parent.width - 48 : 380)
        standardButtons: Dialog.Cancel

        Label {
            width: parent.width
            wrapMode: Text.Wrap
            text: "将删除所有已保存的" + root.typeDisplayName + "，无法恢复。"
        }

        footer: DialogButtonBox {
            Button {
                text: "取消"
                flat: true
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
            Button {
                text: "清空"
                flat: true
                Material.foreground: Material.color(Material.Red)
                onClicked: {
                    appController.clearAllByType(root.typeKey)
                    clearConfirmDialog.close()
                }
            }
        }
    }
}
