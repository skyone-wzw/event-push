// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import "components"

ScrollView {
    id: root
    contentWidth: availableWidth

    onVisibleChanged: {
        if (visible) {
            settingsController.syncFromServer()
        }
    }

    ColumnLayout {
        width: root.availableWidth
        spacing: Theme.margin

        AppCard {
            Layout.fillWidth: true

            contentItem: ColumnLayout {
                spacing: Theme.spacing

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacing

                    Label {
                        id: pushLabel
                        Layout.fillWidth: true
                        text: "接收推送"
                    }

                    BusyIndicator {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                        Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                        visible: settingsController.isUpdatingSwitch
                        running: visible
                    }

                    Switch {
                        Accessible.name: pushLabel.text
                        checked: settingsController.masterPushEnabled
                        enabled: !settingsController.isUpdatingSwitch
                        onToggled: settingsController.toggleMasterPush(checked)
                    }
                }

                Kirigami.Separator { Layout.fillWidth: true }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacing

                    Label {
                        id: retentionLabel
                        Layout.fillWidth: true
                        text: "消息保留时间"
                    }

                    ComboBox {
                        id: retentionCombo
                        Accessible.name: retentionLabel.text
                        model: settingsController.retentionOptions()
                        textRole: "label"
                        valueRole: "days"
                        onActivated: settingsController.setRetentionDays(currentValue)

                        Binding {
                            target: retentionCombo
                            property: "currentIndex"
                            value: Math.max(0, retentionCombo.indexOfValue(settingsController.retentionDays))
                        }
                    }
                }

                Kirigami.Separator { Layout.fillWidth: true }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacing

                    Label {
                        id: trayLabel
                        Layout.fillWidth: true
                        text: "关闭窗口时最小化到托盘"
                        wrapMode: Text.Wrap
                    }

                    Switch {
                        Accessible.name: trayLabel.text
                        checked: settingsController.minimizeToTray
                        onToggled: settingsController.setMinimizeToTray(checked)
                        ToolTip.visible: hovered
                        ToolTip.delay: Kirigami.Units.toolTipDelay
                        ToolTip.text: "关闭后关闭窗口即退出，仍可正常接收推送"
                    }
                }
            }
        }

        AppCard {
            Layout.fillWidth: true

            contentItem: ColumnLayout {
                spacing: Theme.margin

                Label {
                    text: "当前设备"
                    font.bold: true
                }

                Repeater {
                    model: [
                        { label: "设备名称", value: settingsController.deviceName },
                        { label: "服务器地址", value: settingsController.serverUrl },
                        { label: "推送服务", value: settingsController.distributor }
                    ]

                    delegate: RowLayout {
                        id: field
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Theme.spacing

                        SecondaryLabel {
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 6
                            Layout.alignment: Qt.AlignTop
                            text: field.modelData.label
                        }

                        TextInput {
                            Layout.fillWidth: true
                            Accessible.name: field.modelData.label
                            readOnly: true
                            selectByMouse: true
                            wrapMode: TextInput.Wrap
                            color: Kirigami.Theme.textColor
                            text: field.modelData.value
                        }
                    }
                }

                Kirigami.Separator { Layout.fillWidth: true }

                Button {
                    Layout.alignment: Qt.AlignRight
                    enabled: !settingsController.isUnbinding
                    text: settingsController.isUnbinding ? "正在解除绑定..." : "解除绑定…"
                    icon.name: "network-disconnect"
                    onClicked: unbindConfirmDialog.open()
                }
            }
        }
    }

    Dialog {
        id: unbindConfirmDialog
        title: "解除绑定"
        modal: true
        anchors.centerIn: Overlay.overlay
        width: Math.min(380, root.width - 2 * Theme.margin)

        Label {
            width: parent.width
            wrapMode: Text.Wrap
            text: "解除后将停止接收推送，并回到初始配置页面。"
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
                    unbindConfirmDialog.close()
                    settingsController.unbind(false)
                }
                contentItem: Label {
                    text: "解除绑定"
                    color: Kirigami.Theme.negativeTextColor
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }
    }

    Connections {
        target: settingsController
        function onUnbindFailed(message) {
            unbindFailedDialog.errorText = message
            unbindFailedDialog.open()
        }
    }

    Dialog {
        id: unbindFailedDialog
        property string errorText: ""
        title: "无法通知服务器解绑"
        modal: true
        anchors.centerIn: Overlay.overlay
        width: Math.min(420, root.width - 2 * Theme.margin)

        Label {
            width: parent.width
            wrapMode: Text.Wrap
            text: unbindFailedDialog.errorText + "\n\n若强制本地解绑，服务器可能仍保留该设备记录。"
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
                    unbindFailedDialog.close()
                    settingsController.unbind(true)
                }
                contentItem: Label {
                    text: "强制本地解绑"
                    color: Kirigami.Theme.negativeTextColor
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
            Button {
                text: "重试"
                flat: true
                onClicked: {
                    unbindFailedDialog.close()
                    settingsController.unbind(false)
                }
            }
        }
    }
}
