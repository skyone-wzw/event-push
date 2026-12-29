import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Pane {
    id: root
    padding: 0

    readonly property bool isDark: palette.window.hslLightness < 0.5

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // App title header
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 16
            Layout.bottomMargin: 12
            spacing: 10

            Image {
                source: "qrc:/icons/dev.skyone.eventpush.svg"
                sourceSize.width: 24
                sourceSize.height: 24
                Layout.preferredWidth: 24
                Layout.preferredHeight: 24
            }

            Label {
                Layout.fillWidth: true
                text: "EventPush"
                font.pixelSize: 16
                font.weight: Font.Medium
            }
        }

        // Paused banner when master push switch is off
        Rectangle {
            visible: !appController.masterPushEnabled
            Layout.fillWidth: true
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            Layout.bottomMargin: 10
            implicitHeight: pausedRow.implicitHeight + 12
            radius: 6
            color: Theme.statusContainer("partial", root.isDark)

            RowLayout {
                id: pausedRow
                anchors.fill: parent
                anchors.margins: 8
                spacing: 6

                Label {
                    Layout.fillWidth: true
                    text: "已暂停接收新推送"
                    font.pixelSize: 12
                    color: Theme.statusOnContainer("partial", root.isDark)
                    wrapMode: Text.Wrap
                }

                ToolButton {
                    text: "去开启"
                    font.pixelSize: 12
                    onClicked: appController.navigateTo("settings")
                }
            }
        }

        // Category list
        ListView {
            id: categoryList
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            clip: true
            spacing: 4
            model: appController.categoryModel

            delegate: ItemDelegate {
                id: navItem
                required property string typeKey
                required property string displayName
                required property string iconName
                required property int totalCount
                required property int unreadCount
                required property string latestPreview
                required property string latestTimeText
                required property bool notifyEnabled

                width: categoryList.width
                topInset: 0
                bottomInset: 0
                leftInset: 6
                rightInset: 6
                leftPadding: 12
                rightPadding: 12
                topPadding: 10
                bottomPadding: 10
                highlighted: appController.activePage === typeKey
                onClicked: appController.navigateTo(typeKey)

                contentItem: ColumnLayout {
                    spacing: 4

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Label {
                            Layout.fillWidth: true
                            text: navItem.displayName
                            color: navItem.highlighted ? palette.highlightedText : palette.text
                            font.pixelSize: 14
                            font.weight: navItem.highlighted ? Font.DemiBold : Font.Medium
                            elide: Text.ElideRight
                        }

                        Label {
                            visible: !navItem.notifyEnabled
                            text: "静音"
                            color: navItem.highlighted ? palette.highlightedText : palette.text
                            font.pixelSize: 11
                            opacity: 0.7
                        }

                        Rectangle {
                            visible: navItem.unreadCount > 0
                            implicitWidth: Math.max(20, unreadText.implicitWidth + 10)
                            implicitHeight: 18
                            radius: 9
                            color: navItem.highlighted ? palette.highlightedText : palette.highlight

                            Label {
                                id: unreadText
                                anchors.centerIn: parent
                                text: navItem.unreadCount > 99 ? "99+" : String(navItem.unreadCount)
                                color: navItem.highlighted ? palette.highlight : palette.highlightedText
                                font.pixelSize: 11
                                font.weight: Font.Medium
                            }
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: navItem.latestPreview.length > 0 ? navItem.latestPreview : "暂无消息"
                        color: navItem.highlighted ? palette.highlightedText : palette.text
                        font.pixelSize: 12
                        opacity: 0.75
                        elide: Text.ElideRight
                        maximumLineCount: 1
                    }

                    RowLayout {
                        Layout.fillWidth: true

                        Label {
                            Layout.fillWidth: true
                            text: navItem.totalCount + " 条"
                            color: navItem.highlighted ? palette.highlightedText : palette.text
                            font.pixelSize: 11
                            opacity: 0.65
                        }

                        Label {
                            visible: navItem.latestTimeText.length > 0
                            text: navItem.latestTimeText
                            color: navItem.highlighted ? palette.highlightedText : palette.text
                            font.pixelSize: 11
                            opacity: 0.65
                        }
                    }
                }
            }
        }

        // Bottom divider and settings entry
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            Layout.leftMargin: 10
            Layout.rightMargin: 10
            color: palette.mid
            opacity: 0.3
        }

        ItemDelegate {
            id: settingsNavItem
            Layout.fillWidth: true
            Layout.margins: 8
            topInset: 0
            bottomInset: 0
            leftInset: 6
            rightInset: 6
            leftPadding: 12
            rightPadding: 12
            topPadding: 10
            bottomPadding: 10
            highlighted: appController.activePage === "settings"
            onClicked: appController.navigateTo("settings")

            contentItem: Label {
                text: "设置"
                color: settingsNavItem.highlighted ? palette.highlightedText : palette.text
                font.pixelSize: 14
                font.weight: settingsNavItem.highlighted ? Font.DemiBold : Font.Medium
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
        }
    }
}
