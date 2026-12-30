// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Pane {
    padding: Theme.margin

    component NavigationItem: ItemDelegate {
        id: entry
        property bool active: false
        property string preview: ""
        property string time: ""
        property int unread: 0
        property bool muted: false
        readonly property color foreground: highlighted ? palette.highlightedText : palette.text

        highlighted: active
        Accessible.name: text
        topInset: 0
        bottomInset: 0
        horizontalPadding: Theme.margin
        topPadding: Theme.spacing
        bottomPadding: topPadding

        contentItem: RowLayout {
            spacing: Theme.spacing

            Kirigami.Icon {
                Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                source: entry.icon.name
                selected: entry.highlighted
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacing

                    Label {
                        text: entry.text
                        color: entry.foreground
                        font.bold: entry.highlighted || entry.unread > 0
                        elide: Text.ElideRight
                    }

                    Rectangle {
                        visible: entry.unread > 0
                        implicitWidth: Math.max(implicitHeight, unreadText.implicitWidth + Theme.spacing)
                        implicitHeight: Math.max(Kirigami.Units.gridUnit, unreadText.implicitHeight)
                        radius: height / 2
                        color: entry.highlighted ? palette.highlightedText : palette.highlight

                        Label {
                            id: unreadText
                            anchors.centerIn: parent
                            text: entry.unread > 99 ? "99+" : String(entry.unread)
                            font: Kirigami.Theme.smallFont
                            color: entry.highlighted ? palette.highlight : palette.highlightedText
                        }
                    }

                    Item { Layout.fillWidth: true }

                    Label {
                        visible: entry.muted
                        text: "静音"
                        font: Kirigami.Theme.smallFont
                        color: entry.foreground
                    }

                    Label {
                        visible: entry.time.length > 0
                        text: entry.time
                        font: Kirigami.Theme.smallFont
                        color: entry.foreground
                        opacity: 0.85
                    }
                }

                Label {
                    Layout.fillWidth: true
                    visible: entry.preview.length > 0
                    text: entry.preview
                    textFormat: Text.PlainText
                    font: Kirigami.Theme.smallFont
                    color: entry.foreground
                    opacity: 0.85
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }
            }
        }
    }

    contentItem: ColumnLayout {
        spacing: Theme.smallSpacing

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: !appController.masterPushEnabled
            type: Kirigami.MessageType.Warning
            text: "已暂停接收新推送"
            actions: [
                Kirigami.Action {
                    text: "去开启"
                    onTriggered: appController.navigateToSettings()
                }
            ]
        }

        ListView {
            id: categoryList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: Theme.smallSpacing
            model: appController.categoryModel
            ScrollBar.vertical: ScrollBar {}

            delegate: NavigationItem {
                required property int typeId
                required property string displayName
                required property string iconName
                required property int unreadCount
                required property string latestPreview
                required property string latestTimeText
                required property bool notifyEnabled

                width: categoryList.width
                active: appController.activeEventType === typeId
                text: displayName
                icon.name: iconName
                preview: latestPreview || "暂无消息"
                time: latestTimeText
                unread: unreadCount
                muted: !notifyEnabled
                onClicked: appController.navigateToType(typeId)
            }
        }

        Kirigami.Separator {
            Layout.fillWidth: true
        }

        NavigationItem {
            Layout.fillWidth: true
            active: appController.activeEventType === 0
            text: "设置"
            icon.name: "configure"
            onClicked: appController.navigateToSettings()
        }
    }
}
