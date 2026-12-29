import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Item {
    id: root
    property bool tokenVisible: false

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth

        Item {
            width: root.width
            implicitHeight: Math.max(root.height, cardFrame.implicitHeight + 4 * Theme.margin)

            Frame {
                id: cardFrame
                anchors.centerIn: parent
                width: Math.min(root.width - 4 * Theme.margin, 460)
                padding: 2 * Theme.margin

                ColumnLayout {
                    width: parent.width
                    spacing: Theme.margin

                    // Header row
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spacing

                        ToolButton {
                            visible: setupController.step === 1
                            enabled: !setupController.isLoading
                            icon.name: "go-previous"
                            onClicked: setupController.backToAuth()
                            ToolTip.visible: hovered
                            ToolTip.text: "返回"
                        }

                        Kirigami.Heading {
                            Layout.fillWidth: true
                            level: 2
                            text: setupController.step === 0 ? "连接服务器" : "绑定设备"
                        }
                    }

                    // Step 1: Server URL & Token
                    ColumnLayout {
                        visible: setupController.step === 0
                        Layout.fillWidth: true
                        spacing: Theme.margin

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
                            spacing: Theme.spacing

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
                            color: Kirigami.Theme.negativeTextColor
                            wrapMode: Text.Wrap
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.spacing

                            BusyIndicator {
                                Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                                Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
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
                        spacing: Theme.margin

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
                            padding: Theme.margin

                            ColumnLayout {
                                width: parent.width
                                spacing: Theme.smallSpacing

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacing

                                    Rectangle {
                                        width: Theme.spacing
                                        height: width
                                        radius: width / 2
                                        color: setupController.distributorFound
                                            ? Kirigami.Theme.positiveTextColor
                                            : Kirigami.Theme.negativeTextColor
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
                                    font: Kirigami.Theme.smallFont
                                    wrapMode: Text.Wrap
                                }
                            }
                        }

                        Label {
                            visible: setupController.errorMessage.length > 0
                            Layout.fillWidth: true
                            text: setupController.errorMessage
                            color: Kirigami.Theme.negativeTextColor
                            wrapMode: Text.Wrap
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.spacing

                            BusyIndicator {
                                Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                                Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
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
