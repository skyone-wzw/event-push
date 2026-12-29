import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    spacing: 0
    readonly property bool isDark: palette.window.hslLightness < 0.5

    onVisibleChanged: {
        if (visible) {
            settingsController.syncFromServer()
        }
    }

    ToolBar {
        Layout.fillWidth: true

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 8

            Label {
                Layout.fillWidth: true
                text: "设置"
                font.pixelSize: 16
                font.weight: Font.Medium
            }
        }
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

                    ColumnLayout {
                        width: parent.width
                        spacing: 0

                        Item {
                            Layout.fillWidth: true
                            implicitHeight: Math.max(64, masterPushRow.implicitHeight + 24)

                            RowLayout {
                                id: masterPushRow
                                anchors.fill: parent
                                anchors.leftMargin: 16
                                anchors.rightMargin: 16
                                anchors.topMargin: 12
                                anchors.bottomMargin: 12
                                spacing: 12

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    Label {
                                        Layout.fillWidth: true
                                        text: "接收推送"
                                        font.pixelSize: 15
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: "关闭后不再收到新推送"
                                        font.pixelSize: 12
                                        opacity: 0.68
                                    }
                                }

                                BusyIndicator {
                                    Layout.alignment: Qt.AlignVCenter
                                    Layout.preferredWidth: 20
                                    Layout.preferredHeight: 20
                                    visible: settingsController.isUpdatingSwitch
                                    running: settingsController.isUpdatingSwitch
                                }

                                Switch {
                                    Layout.alignment: Qt.AlignVCenter | Qt.AlignRight
                                    checked: settingsController.masterPushEnabled
                                    enabled: !settingsController.isUpdatingSwitch
                                    onToggled: settingsController.toggleMasterPush(checked)
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 1
                            color: palette.mid
                            opacity: 0.3
                        }

                        ItemDelegate {
                            Layout.fillWidth: true
                            Layout.minimumHeight: 64
                            topInset: 0
                            bottomInset: 0
                            leftInset: 8
                            rightInset: 8
                            leftPadding: 16
                            rightPadding: 16
                            topPadding: 12
                            bottomPadding: 12
                            onClicked: retentionDialog.open()

                            contentItem: RowLayout {
                                spacing: 12

                                Label {
                                    Layout.fillWidth: true
                                    Layout.alignment: Qt.AlignVCenter
                                    text: "消息保留时间"
                                    font.pixelSize: 15
                                }
                                Label {
                                    Layout.alignment: Qt.AlignVCenter | Qt.AlignRight
                                    text: settingsController.retentionLabel
                                    font.pixelSize: 14
                                    opacity: 0.72
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 1
                            color: palette.mid
                            opacity: 0.3
                        }

                        Item {
                            Layout.fillWidth: true
                            implicitHeight: Math.max(64, traySwitchRow.implicitHeight + 24)

                            RowLayout {
                                id: traySwitchRow
                                anchors.fill: parent
                                anchors.leftMargin: 16
                                anchors.rightMargin: 16
                                anchors.topMargin: 12
                                anchors.bottomMargin: 12
                                spacing: 12

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    Label {
                                        Layout.fillWidth: true
                                        text: "关闭窗口时最小化到托盘"
                                        font.pixelSize: 15
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: "关闭后关闭窗口即退出，仍可正常接收推送"
                                        font.pixelSize: 12
                                        opacity: 0.68
                                        wrapMode: Text.Wrap
                                    }
                                }

                                Switch {
                                    Layout.alignment: Qt.AlignVCenter | Qt.AlignRight
                                    checked: settingsController.minimizeToTray
                                    onToggled: settingsController.setMinimizeToTray(checked)
                                }
                            }
                        }
                    }
                }

                // Device info card
                Frame {
                    Layout.fillWidth: true
                    padding: 16

                    ColumnLayout {
                        width: parent.width
                        spacing: 12

                        Label {
                            text: "当前设备"
                            font.pixelSize: 13
                            font.weight: Font.Medium
                            color: palette.highlight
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
                    enabled: !settingsController.isUnbinding
                    onClicked: unbindConfirmDialog.open()

                    contentItem: Label {
                        text: settingsController.isUnbinding ? "正在解除绑定..." : "解除绑定"
                        color: Theme.errorColor(root.isDark)
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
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
                flat: true
                onClicked: {
                    unbindConfirmDialog.close()
                    settingsController.unbind()
                }
                contentItem: Label {
                    text: "解除绑定"
                    color: Theme.errorColor(root.isDark)
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }
    }
}
