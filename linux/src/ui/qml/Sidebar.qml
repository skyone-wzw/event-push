import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Pane {
    id: root
    padding: 0
    Material.elevation: 1

    readonly property bool isDark: Material.theme === Material.Dark
        || (Material.theme === Material.System && palette.window.hslLightness < 0.5)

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
                sourceSize.width: 26
                sourceSize.height: 26
                Layout.preferredWidth: 26
                Layout.preferredHeight: 26
            }

            Label {
                Layout.fillWidth: true
                text: "EventPush"
                font.pixelSize: 18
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
            implicitHeight: pausedRow.implicitHeight + 16
            radius: 8
            color: root.isDark ? "#332B1E" : "#FFF3CD"

            RowLayout {
                id: pausedRow
                anchors.fill: parent
                anchors.margins: 10
                spacing: 6

                Label {
                    Layout.fillWidth: true
                    text: "已暂停接收新推送"
                    font.pixelSize: 12
                    color: root.isDark ? "#FDE68A" : "#664D03"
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
                highlighted: appController.activePage === typeKey
                onClicked: appController.navigateTo(typeKey)

                background: Rectangle {
                    radius: 10
                    color: navItem.highlighted
                        ? Qt.alpha(navItem.Material.accent, root.isDark ? 0.25 : 0.14)
                        : (navItem.hovered ? Qt.alpha(navItem.palette.text, 0.06) : "transparent")
                }

                contentItem: ColumnLayout {
                    spacing: 4

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Label {
                            Layout.fillWidth: true
                            text: navItem.displayName
                            font.pixelSize: 14
                            font.weight: navItem.highlighted ? Font.DemiBold : Font.Medium
                            elide: Text.ElideRight
                        }

                        Label {
                            visible: !navItem.notifyEnabled
                            text: "静音"
                            font.pixelSize: 11
                            opacity: 0.6
                        }

                        Rectangle {
                            visible: navItem.unreadCount > 0
                            implicitWidth: Math.max(20, unreadText.implicitWidth + 10)
                            implicitHeight: 18
                            radius: 9
                            color: navItem.Material.accent

                            Label {
                                id: unreadText
                                anchors.centerIn: parent
                                text: navItem.unreadCount > 99 ? "99+" : String(navItem.unreadCount)
                                color: "white"
                                font.pixelSize: 11
                                font.weight: Font.Medium
                            }
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: navItem.latestPreview.length > 0 ? navItem.latestPreview : "暂无消息"
                        font.pixelSize: 12
                        opacity: 0.7
                        elide: Text.ElideRight
                        maximumLineCount: 1
                    }

                    RowLayout {
                        Layout.fillWidth: true

                        Label {
                            Layout.fillWidth: true
                            text: navItem.totalCount + " 条"
                            font.pixelSize: 11
                            opacity: 0.55
                        }

                        Label {
                            visible: navItem.latestTimeText.length > 0
                            text: navItem.latestTimeText
                            font.pixelSize: 11
                            opacity: 0.55
                        }
                    }
                }
            }
        }

        // Bottom divider and settings entry
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            color: palette.mid
            opacity: 0.25
        }

        ItemDelegate {
            Layout.fillWidth: true
            Layout.margins: 8
            highlighted: appController.activePage === "settings"
            text: "设置"
            onClicked: appController.navigateTo("settings")

            background: Rectangle {
                radius: 10
                color: parent.highlighted
                    ? Qt.alpha(parent.Material.accent, root.isDark ? 0.25 : 0.14)
                    : (parent.hovered ? Qt.alpha(parent.palette.text, 0.06) : "transparent")
            }
        }
    }
}
