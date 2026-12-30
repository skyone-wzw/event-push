// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import ".."

Dialog {
    id: root
    property int typeId: 0
    property string typeDisplayName: ""
    property int messageCount: 0

    title: typeDisplayName + "设置"
    modal: true
    anchors.centerIn: Overlay.overlay
    width: Overlay.overlay ? Math.min(400, Overlay.overlay.width - 2 * Theme.margin) : 400
    standardButtons: Dialog.Close

    ColumnLayout {
        width: parent.width
        spacing: Theme.margin

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.margin

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.smallSpacing

                Label {
                    Layout.fillWidth: true
                    text: "显示通知"
                }
                Label {
                    Layout.fillWidth: true
                    text: "关闭后仍保留消息记录"
                    font: Kirigami.Theme.smallFont
                    opacity: 0.68
                }
            }

            Switch {
                Layout.alignment: Qt.AlignVCenter | Qt.AlignRight
                checked: appController.activeTypeNotifyEnabled
                onToggled: appController.setTypeNotifyEnabled(root.typeId, checked)
            }
        }

        Kirigami.Separator { Layout.fillWidth: true }

        Button {
            Layout.fillWidth: true
            flat: true
            enabled: root.messageCount > 0
            onClicked: {
                root.close()
                clearConfirmDialog.open()
            }
            contentItem: Label {
                text: "清空消息记录"
                color: parent.enabled ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }
    }

    Dialog {
        id: clearConfirmDialog
        title: "清空消息记录"
        modal: true
        anchors.centerIn: Overlay.overlay
        width: Math.min(380, root.width)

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
                flat: true
                onClicked: {
                    appController.clearAllByType(root.typeId)
                    clearConfirmDialog.close()
                }
                contentItem: Label {
                    text: "清空"
                    color: Kirigami.Theme.negativeTextColor
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }
    }
}
