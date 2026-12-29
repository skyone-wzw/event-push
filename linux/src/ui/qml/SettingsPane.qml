import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ColumnLayout {
    id: root
    spacing: 0

    onVisibleChanged: {
        if (visible) {
            settingsController.syncFromServer()
        }
    }

    ToolBar {
        Layout.fillWidth: true
        Material.elevation: 0

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 8

            Label {
                Layout.fillWidth: true
                text: "设置"
                font.pixelSize: 18
                font.weight: Font.Medium
            }
        }
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 1
        color: palette.mid
        opacity: 0.2
    }

    ScrollView {
        id: scrollView
        Layout.fillWidth: true
        Layout.fillHeight: true
        contentWidth: availableWidth

        Item {
            width: scrollView.availableWidth
            implicitHeight: contentCol.implicitHeight + 40

            ColumnLayout {
                id: contentCol
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: parent.top
                anchors.topMargin: 20
                width: Math.min(parent.width - 32, 640)
                spacing: 16

                // General & Push settings card
                Frame {
                    Layout.fillWidth: true
                    padding: 0
                    Material.roundedScale: Material.MediumScale

                    ColumnLayout {
                        width: parent.width
                        spacing: 0

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.margins: 16
                            spacing: 12

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Label {
                                    text: "接收推送"
                                    font.pixelSize: 15
                                }
                                Label {
                                    text: "关闭后不再收到新推送"
                                    font.pixelSize: 12
                                    opacity: 0.68
                                }
                            }

                            BusyIndicator {
                                Layout.preferredWidth: 20
                                Layout.preferredHeight: 20
                                visible: settingsController.isUpdatingSwitch
                                running: settingsController.isUpdatingSwitch
                            }

                            Switch {
                                checked: settingsController.masterPushEnabled
                                enabled: !settingsController.isUpdatingSwitch
                                onToggled: settingsController.toggleMasterPush(checked)
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 1
                            Layout.leftMargin: 16
                            Layout.rightMargin: 16
                            color: palette.mid
                            opacity: 0.25
                        }

                        ItemDelegate {
                            Layout.fillWidth: true
                            padding: 16
                            onClicked: retentionDialog.open()

                            contentItem: RowLayout {
                                Label {
                                    Layout.fillWidth: true
                                    text: "消息保留时间"
                                    font.pixelSize: 15
                                }
                                Label {
                                    text: settingsController.retentionLabel
                                    font.pixelSize: 14
                                    opacity: 0.72
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 1
                            Layout.leftMargin: 16
                            Layout.rightMargin: 16
                            color: palette.mid
                            opacity: 0.25
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.margins: 16
                            spacing: 12

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Label {
                                    text: "关闭窗口时最小化到托盘"
                                    font.pixelSize: 15
                                }
                                Label {
                                    text: "关闭后关闭窗口即退出，仍可正常接收推送"
                                    font.pixelSize: 12
                                    opacity: 0.68
                                    wrapMode: Text.Wrap
                                }
                            }

                            Switch {
                                checked: settingsController.minimizeToTray
                                onToggled: settingsController.setMinimizeToTray(checked)
                            }
                        }
                    }
                }

                // Device info card
                Frame {
                    Layout.fillWidth: true
                    padding: 16
                    Material.roundedScale: Material.MediumScale

                    ColumnLayout {
                        width: parent.width
                        spacing: 12

                        Label {
                            text: "当前设备"
                            font.pixelSize: 13
                            font.weight: Font.Medium
                            color: Material.accent
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label { text: "设备名称"; font.pixelSize: 11; opacity: 0.65 }
                            TextInput {
                                Layout.fillWidth: true
                                readOnly: true
                                selectByMouse: true
                                color: palette.text
                                text: settingsController.deviceName
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label { text: "服务器地址"; font.pixelSize: 11; opacity: 0.65 }
                            TextInput {
                                Layout.fillWidth: true
                                readOnly: true
                                selectByMouse: true
                                color: palette.text
                                text: settingsController.serverUrl
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label { text: "推送服务"; font.pixelSize: 11; opacity: 0.65 }
                            TextInput {
                                Layout.fillWidth: true
                                readOnly: true
                                selectByMouse: true
                                color: palette.text
                                text: settingsController.distributor
                            }
                        }
                    }
                }

                // Unbind button
                Button {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 46
                    enabled: !settingsController.isUnbinding
                    text: settingsController.isUnbinding ? "正在解除绑定..." : "解除绑定"
                    Material.foreground: Material.color(Material.Red)
                    onClicked: unbindConfirmDialog.open()
                }
            }
        }
    }

    Dialog {
        id: retentionDialog
        title: "消息保留时间"
        modal: true
        anchors.centerIn: Overlay.overlay
        width: Math.min(360, root.width - 48)
        standardButtons: Dialog.Close

        ColumnLayout {
            width: parent.width
            spacing: 2

            Repeater {
                model: settingsController.retentionOptions()
                delegate: RadioButton {
                    required property var modelData
                    Layout.fillWidth: true
                    text: modelData.label
                    checked: settingsController.retentionDays === modelData.days
                    onClicked: {
                        settingsController.setRetentionDays(modelData.days)
                        retentionDialog.close()
                    }
                }
            }
        }
    }

    Dialog {
        id: unbindConfirmDialog
        title: "解除绑定"
        modal: true
        anchors.centerIn: Overlay.overlay
        width: Math.min(380, root.width - 48)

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
                text: "解除绑定"
                flat: true
                Material.foreground: Material.color(Material.Red)
                onClicked: {
                    unbindConfirmDialog.close()
                    settingsController.unbind()
                }
            }
        }
    }
}
