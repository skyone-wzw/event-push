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
        } else if (root.listModel.filter !== 0
                   && root.listModel.totalCount > 0) {
            root.listModel.filter = 0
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

        RowLayout {
            id: filters
            visible: listView.model.totalCount > 0
            spacing: Theme.smallSpacing

            ToolButton {
                text: "全部 (" + listView.model.totalCount + ")"
                checkable: true
                autoExclusive: true
                checked: listView.model.filter === 0
                onClicked: listView.model.filter = 0
            }

            ToolButton {
                text: "成功"
                checkable: true
                autoExclusive: true
                checked: listView.model.filter === 1
                onClicked: listView.model.filter = 1
            }

            ToolButton {
                text: listView.model.issueCount > 0 ? "异常 (" + listView.model.issueCount + ")" : "异常"
                checkable: true
                autoExclusive: true
                checked: listView.model.filter === 2
                onClicked: listView.model.filter = 2
            }
        }

        Item { Layout.fillWidth: true }

        CategoryActions {
            typeId: root.typeId
            typeDisplayName: root.displayName
            messageCount: listView.model.totalCount
            hasUnread: listView.model.hasUnread
            compact: root.width - filters.implicitWidth < Kirigami.Units.gridUnit * 13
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
            text: listView.model.totalCount === 0 ? "暂无备份记录" : "没有匹配的记录"
        }

        delegate: AppCard {
            id: report
            required property string id
            required property bool isRead
            required property bool hasParsedPayload
            required property string status
            required property string statusLabel
            required property string host
            required property string durationText
            required property string topMessage
            required property var tasks
            required property string timeRangeText
            required property string source
            required property string createdAtText
            required property string fallbackTitle
            required property string fallbackBody
            required property string copyText

            readonly property bool expanded: Boolean(root.expandedIds[report.id])
            readonly property int visibleTasks: expanded || tasks.length <= 5 ? tasks.length : 4

            width: listView.width - (listView.needsScrollBar ? verticalBar.width + Theme.smallSpacing : 0)
            interactive: true
            highlighted: appController.highlightMessageId === report.id
            onClicked: {
                if (highlighted) {
                    appController.clearHighlight()
                }
                root.toggleExpanded(report.id)
                if (!isRead) {
                    appController.markAsRead(report.id)
                }
            }

            contentItem: ColumnLayout {
                spacing: Theme.spacing

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacing

                    Rectangle {
                        visible: !report.isRead
                        implicitWidth: Theme.spacing
                        implicitHeight: Theme.spacing
                        radius: width / 2
                        color: Kirigami.Theme.highlightColor
                    }

                    Label {
                        text: report.hasParsedPayload ? report.host : report.fallbackTitle
                        textFormat: Text.PlainText
                        font.bold: true
                        elide: Text.ElideRight
                        wrapMode: report.expanded ? Text.Wrap : Text.NoWrap
                    }

                    Label {
                        visible: report.hasParsedPayload
                        text: report.statusLabel
                        color: report.status === "success" ? Kirigami.Theme.positiveTextColor
                            : report.status === "partial" ? Kirigami.Theme.neutralTextColor
                            : Kirigami.Theme.negativeTextColor
                    }

                    Item { Layout.fillWidth: true }

                    SecondaryLabel {
                        visible: report.durationText.length > 0
                        text: "耗时 " + report.durationText + "  ·"
                    }

                    SecondaryLabel {
                        text: report.createdAtText
                    }

                    ToolButton {
                        visible: report.hasParsedPayload
                        icon.name: report.expanded ? "arrow-down" : "arrow-right"
                        icon.width: Kirigami.Units.iconSizes.small
                        icon.height: Kirigami.Units.iconSizes.small
                        Accessible.name: report.host
                        onClicked: report.clicked()
                    }

                    MessageActions {
                        visible: !report.hasParsedPayload
                        messageId: report.id
                    }
                }

                Label {
                    visible: text.length > 0
                    Layout.fillWidth: true
                    text: report.hasParsedPayload ? report.topMessage : report.fallbackBody
                    textFormat: Text.PlainText
                    color: report.status === "failed" ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                    wrapMode: Text.Wrap
                    elide: Text.ElideRight
                    maximumLineCount: report.hasParsedPayload && !report.expanded ? 2 : 1000
                }

                Kirigami.Separator {
                    Layout.fillWidth: true
                    visible: report.visibleTasks > 0
                }

                Repeater {
                    model: report.visibleTasks
                    delegate: BackupTaskRow {
                        required property int index
                        Layout.fillWidth: true
                        taskData: report.tasks[index]
                        expanded: report.expanded
                    }
                }

                SecondaryLabel {
                    visible: report.tasks.length > report.visibleTasks
                    text: "还有 " + (report.tasks.length - report.visibleTasks) + " 项"
                }

                Kirigami.Separator {
                    Layout.fillWidth: true
                    visible: report.expanded && report.hasParsedPayload
                }

                RowLayout {
                    visible: report.expanded && report.hasParsedPayload
                    Layout.fillWidth: true
                    spacing: Theme.spacing

                    SecondaryLabel {
                        Layout.fillWidth: true
                        text: [report.source, report.timeRangeText].filter(Boolean).join("  ·  ")
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                    }

                    MessageActions {
                        messageId: report.id
                        copyText: report.copyText
                    }
                }
            }
        }
    }
}
