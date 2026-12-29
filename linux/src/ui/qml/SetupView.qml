import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    property bool tokenVisible: false
    readonly property bool isDark: palette.window.hslLightness < 0.5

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
                                font.pixelSize: 20
                                font.weight: Font.Medium
                            }
                        }
                    }

                    // Step 1: Server URL & Token
                    ColumnLayout {
                        visible: setupController.step === 0
                        Layout.fillWidth: true
                        spacing: 12

                        TextField {
                            id: urlField
                            Layout.fillWidth: true
                            placeholderText: "服务器地址"
                            text: setupController.serverUrl
                            enabled: !setupController.isLoading
                            selectByMouse: true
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
                                onTextEdited: setupController.token = text
                                onAccepted: setupController.verifyAndProceed()
                            }

                            Button {
                                text: root.tokenVisible ? "隐藏" : "显示"
                                enabled: !setupController.isLoading
                                onClicked: root.tokenVisible = !root.tokenVisible
                            }
                        }

                        Label {
                            visible: setupController.errorMessage.length > 0
                            Layout.fillWidth: true
                            text: setupController.errorMessage
                            color: Theme.errorColor(root.isDark)
                            wrapMode: Text.Wrap
                            font.pixelSize: 13
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            BusyIndicator {
                                Layout.preferredWidth: 24
                                Layout.preferredHeight: 24
                                visible: setupController.isLoading
                                running: setupController.isLoading
                            }

                            Button {
                                Layout.fillWidth: true
                                highlighted: true
                                enabled: !setupController.isLoading
                                text: setupController.isLoading ? "正在验证..." : "验证并继续"
                                onClicked: setupController.verifyAndProceed()
                            }
                        }
                    }

                    // Step 2: Device name & push service
                    ColumnLayout {
                        visible: setupController.step === 1
                        Layout.fillWidth: true
                        spacing: 12

                        TextField {
                            Layout.fillWidth: true
                            placeholderText: "设备名称"
                            text: setupController.deviceName
                            enabled: !setupController.isLoading
                            selectByMouse: true
                            onTextEdited: setupController.deviceName = text
                        }

                        RowLayout {
                            Layout.fillWidth: true

                            Label {
                                Layout.fillWidth: true
                                text: "推送服务"
                                font.pixelSize: 14
                                font.weight: Font.Medium
                            }

                            Button {
                                flat: true
                                text: "刷新"
                                enabled: !setupController.isLoading
                                onClicked: setupController.refreshDistributor()
                            }
                        }

                        Frame {
                            Layout.fillWidth: true
                            padding: 12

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
                                        color: setupController.distributorFound
                                            ? Theme.statusAccent("success", root.isDark)
                                            : Theme.errorColor(root.isDark)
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
                            color: Theme.errorColor(root.isDark)
                            wrapMode: Text.Wrap
                            font.pixelSize: 13
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            BusyIndicator {
                                Layout.preferredWidth: 24
                                Layout.preferredHeight: 24
                                visible: setupController.isLoading
                                running: setupController.isLoading
                            }

                            Button {
                                Layout.fillWidth: true
                                highlighted: true
                                enabled: !setupController.isLoading && setupController.distributorFound
                                text: setupController.isLoading ? "正在绑定..." : "完成绑定"
                                onClicked: setupController.registerDevice()
                            }
                        }
                    }
                }
            }
        }
    }
}
