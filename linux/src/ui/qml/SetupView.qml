import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Item {
    id: root
    property bool tokenVisible: false

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth

        Item {
            width: root.width
            implicitHeight: Math.max(root.height, cardFrame.implicitHeight + 64)

            Frame {
                id: cardFrame
                anchors.centerIn: parent
                width: Math.min(root.width - 48, 460)
                padding: 28
                Material.roundedScale: Material.MediumScale

                ColumnLayout {
                    width: parent.width
                    spacing: 16

                    // Header row
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        ToolButton {
                            visible: setupController.step === 1
                            enabled: !setupController.isLoading
                            text: "←"
                            onClicked: setupController.backToAuth()
                            ToolTip.visible: hovered
                            ToolTip.text: "返回"
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            Label {
                                text: "EventPush"
                                font.pixelSize: 13
                                opacity: 0.65
                            }

                            Label {
                                text: setupController.step === 0 ? "连接服务器" : "绑定设备"
                                font.pixelSize: 22
                                font.weight: Font.Medium
                            }
                        }
                    }

                    // Step 1: Server URL & Token
                    ColumnLayout {
                        visible: setupController.step === 0
                        Layout.fillWidth: true
                        spacing: 14

                        TextField {
                            id: urlField
                            Layout.fillWidth: true
                            placeholderText: "服务器地址"
                            text: setupController.serverUrl
                            enabled: !setupController.isLoading
                            selectByMouse: true
                            Material.containerStyle: Material.Outlined
                            onTextEdited: setupController.serverUrl = text
                            onAccepted: tokenField.forceActiveFocus()
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            TextField {
                                id: tokenField
                                Layout.fillWidth: true
                                placeholderText: "访问令牌"
                                text: setupController.token
                                enabled: !setupController.isLoading
                                selectByMouse: true
                                echoMode: root.tokenVisible ? TextInput.Normal : TextInput.Password
                                Material.containerStyle: Material.Outlined
                                onTextEdited: setupController.token = text
                                onAccepted: setupController.verifyAndProceed()
                            }

                            ToolButton {
                                text: root.tokenVisible ? "隐藏" : "显示"
                                enabled: !setupController.isLoading
                                onClicked: root.tokenVisible = !root.tokenVisible
                            }
                        }

                        Label {
                            visible: setupController.errorMessage.length > 0
                            Layout.fillWidth: true
                            text: setupController.errorMessage
                            color: Material.color(Material.Red)
                            wrapMode: Text.Wrap
                            font.pixelSize: 13
                        }

                        Button {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 44
                            highlighted: true
                            enabled: !setupController.isLoading
                            onClicked: setupController.verifyAndProceed()

                            contentItem: RowLayout {
                                spacing: 8
                                BusyIndicator {
                                    Layout.preferredWidth: 20
                                    Layout.preferredHeight: 20
                                    visible: setupController.isLoading
                                    running: setupController.isLoading
                                }
                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    text: setupController.isLoading ? "正在验证..." : "验证并继续"
                                    color: parent.parent.enabled ? "white" : palette.mid
                                    font.weight: Font.Medium
                                }
                            }
                        }
                    }

                    // Step 2: Device name & UnifiedPush distributor
                    ColumnLayout {
                        visible: setupController.step === 1
                        Layout.fillWidth: true
                        spacing: 14

                        TextField {
                            Layout.fillWidth: true
                            placeholderText: "设备名称"
                            text: setupController.deviceName
                            enabled: !setupController.isLoading
                            selectByMouse: true
                            Material.containerStyle: Material.Outlined
                            onTextEdited: setupController.deviceName = text
                        }

                        RowLayout {
                            Layout.fillWidth: true

                            Label {
                                Layout.fillWidth: true
                                text: "推送服务"
                                font.pixelSize: 15
                                font.weight: Font.Medium
                            }

                            ToolButton {
                                text: "刷新"
                                enabled: !setupController.isLoading
                                onClicked: setupController.refreshDistributor()
                            }
                        }

                        Frame {
                            Layout.fillWidth: true
                            padding: 14
                            Material.roundedScale: Material.SmallScale

                            ColumnLayout {
                                width: parent.width
                                spacing: 4

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Rectangle {
                                        width: 10
                                        height: 10
                                        radius: 5
                                        color: setupController.distributorFound ? "#1E8E3E" : Material.color(Material.Red)
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        text: setupController.distributorFound
                                            ? setupController.distributorName
                                            : "未检测到可用的推送服务"
                                        font.weight: Font.Medium
                                        wrapMode: Text.Wrap
                                    }
                                }

                                Label {
                                    visible: setupController.distributorDetail.length > 0
                                    Layout.fillWidth: true
                                    text: setupController.distributorDetail
                                    opacity: 0.7
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                }
                            }
                        }

                        Label {
                            visible: setupController.errorMessage.length > 0
                            Layout.fillWidth: true
                            text: setupController.errorMessage
                            color: Material.color(Material.Red)
                            wrapMode: Text.Wrap
                            font.pixelSize: 13
                        }

                        Button {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 44
                            highlighted: true
                            enabled: !setupController.isLoading && setupController.distributorFound
                            onClicked: setupController.registerDevice()

                            contentItem: RowLayout {
                                spacing: 8
                                BusyIndicator {
                                    Layout.preferredWidth: 20
                                    Layout.preferredHeight: 20
                                    visible: setupController.isLoading
                                    running: setupController.isLoading
                                }
                                Label {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    text: setupController.isLoading ? "正在绑定..." : "完成绑定"
                                    color: parent.parent.enabled ? "white" : palette.mid
                                    font.weight: Font.Medium
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
