// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import "components"

ColumnLayout {
    id: root
    spacing: Theme.margin

    required property int typeId
    required property string displayName
    required property var listModel

    property var expandedIds: ({})
    property string handledHighlightId: ""

    Component.onCompleted: Qt.callLater(applyHighlightIfPossible)

    function toggleExpanded(msgId) {
        var next = Object.assign({}, expandedIds)
        if (next[msgId]) {
            delete next[msgId]
        } else {
            next[msgId] = true
        }
        expandedIds = next
    }

    function applyHighlightIfPossible() {
        var targetId = appController.highlightMessageId
        if (appController.activeEventType !== root.typeId || targetId.length === 0) {
            return
        }
        if (root.handledHighlightId === targetId) {
            return
        }
        var idx = root.listModel.indexOfId(targetId)
        if (idx >= 0) {
            root.handledHighlightId = targetId
            var next = Object.assign({}, expandedIds)
            next[targetId] = true
            expandedIds = next
            listView.positionViewAtIndex(idx, ListView.Center)
            appController.markAsRead(targetId)
        }
    }

    Connections {
        target: appController
        function onHighlightMessageIdChanged() {
            root.handledHighlightId = ""
            root.applyHighlightIfPossible()
        }
        function onActiveEventTypeChanged() { root.applyHighlightIfPossible() }
    }

    Connections {
        target: root.listModel
        function onCountChanged() { root.applyHighlightIfPossible() }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.smallSpacing

        SecondaryLabel {
            Layout.fillWidth: true
            text: listView.count > 0 ? "全部 (" + listView.count + ")" : ""
        }

        CategoryActions {
            typeId: root.typeId
            typeDisplayName: root.displayName
            messageCount: listView.count
            hasUnread: root.listModel.hasUnread
        }
    }

    ListView {
        id: listView
        readonly property bool needsScrollBar: contentHeight > height

        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.rightMargin: needsScrollBar ? -Theme.margin : 0
        clip: true
        spacing: Theme.margin
        model: root.listModel
        ScrollBar.vertical: ScrollBar { id: verticalBar }

        SecondaryLabel {
            visible: listView.count === 0
            anchors.centerIn: parent
            text: "暂无消息"
        }

        delegate: AppCard {
            id: row
            required property string id
            required property string title
            required property string body
            required property string source
            required property string createdAtText
            required property bool isRead
            required property string copyText
            readonly property bool expanded: Boolean(root.expandedIds[row.id])

            width: listView.width - (listView.needsScrollBar ? verticalBar.width + Theme.smallSpacing : 0)
            interactive: true
            highlighted: appController.highlightMessageId === row.id
            onClicked: {
                if (highlighted) {
                    appController.clearHighlight()
                }
                root.toggleExpanded(row.id)
                if (!isRead) {
                    appController.markAsRead(row.id)
                }
            }

            contentItem: ColumnLayout {
                spacing: Theme.smallSpacing

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacing

                    Rectangle {
                        visible: !row.isRead
                        implicitWidth: Theme.spacing
                        implicitHeight: Theme.spacing
                        radius: width / 2
                        color: Kirigami.Theme.highlightColor
                    }

                    Label {
                        text: row.title
                        textFormat: Text.PlainText
                        font.bold: true
                        elide: Text.ElideRight
                        wrapMode: row.expanded ? Text.Wrap : Text.NoWrap
                    }

                    SecondaryLabel {
                        Layout.fillWidth: true
                        text: row.source
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                    }

                    SecondaryLabel {
                        text: row.createdAtText
                    }

                    MessageActions {
                        messageId: row.id
                        copyText: row.copyText
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: row.body
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    elide: Text.ElideRight
                    maximumLineCount: row.expanded ? 1000 : 4
                }
            }
        }
    }
}
