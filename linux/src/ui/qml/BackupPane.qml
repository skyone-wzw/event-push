import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "components"

ColumnLayout {
    id: root
    spacing: 0

    property var expandedIds: ({})
    readonly property bool isDark: Material.theme === Material.Dark
        || (Material.theme === Material.System && palette.window.hslLightness < 0.5)

    function toggleExpanded(msgId) {
        var next = Object.assign({}, expandedIds)
        if (next[msgId]) {
            delete next[msgId]
        } else {
            next[msgId] = true
        }
        expandedIds = next
    }

    function selectPreviewTasks(tasks, expanded) {
        if (!tasks || tasks.length === 0) {
            return { visible: [], hiddenCount: 0 }
        }
        if (expanded || tasks.length <= 5) {
            return { visible: tasks, hiddenCount: 0 }
        }
        var failed = []
        var others = []
        for (var i = 0; i < tasks.length; ++i) {
            if (tasks[i].status === "failed") {
                failed.push(tasks[i])
            } else {
                others.push(tasks[i])
            }
        }
        var preview = failed.concat(others).slice(0, 4)
        return { visible: preview, hiddenCount: tasks.length - preview.length }
    }

    function applyHighlightIfPossible() {
        var targetId = appController.highlightMessageId
        if (appController.activePage !== "backup_report" || targetId.length === 0) {
            return
        }
        var idx = appController.backupReportModel.indexOfId(targetId)
        if (idx >= 0) {
            var next = Object.assign({}, expandedIds)
            next[targetId] = true
            expandedIds = next
            listView.positionViewAtIndex(idx, ListView.Center)
            appController.markAsRead(targetId)
        } else if (appController.backupReportModel.filter !== 0
                   && appController.backupReportModel.totalCount > 0) {
            appController.backupReportModel.filter = 0
        }
    }

    Connections {
        target: appController
        function onHighlightMessageIdChanged() { root.applyHighlightIfPossible() }
        function onActivePageChanged() { root.applyHighlightIfPossible() }
    }

    Connections {
        target: appController.backupReportModel
        function onCountChanged() { root.applyHighlightIfPossible() }
    }

    ToolBar {
        Layout.fillWidth: true
        Material.elevation: 0

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 8
            spacing: 8

            Label {
                Layout.fillWidth: true
                text: "备份通知"
                font.pixelSize: 18
                font.weight: Font.Medium
            }

            ToolButton {
                text: "全部已读"
                visible: appController.backupReportModel.totalCount > 0
                onClicked: appController.markAllRead("backup_report")
            }

            ToolButton {
                text: "消息设置"
                onClicked: typeSettingsDialog.open()
            }
        }
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 1
        color: palette.mid
        opacity: 0.2
    }

    // Filter row
    Item {
        visible: appController.backupReportModel.totalCount > 0
        Layout.fillWidth: true
        implicitHeight: filterRow.implicitHeight + 16

        RowLayout {
            id: filterRow
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(parent.width - 32, 820)
            spacing: 8

            Button {
                text: "全部"
                flat: appController.backupReportModel.filter !== 0
                highlighted: appController.backupReportModel.filter === 0
                Material.roundedScale: Material.FullScale
                onClicked: appController.backupReportModel.filter = 0
            }

            Button {
                text: "成功"
                flat: appController.backupReportModel.filter !== 1
                highlighted: appController.backupReportModel.filter === 1
                Material.roundedScale: Material.FullScale
                onClicked: appController.backupReportModel.filter = 1
            }

            Button {
                text: appController.backupReportModel.issueCount > 0
                    ? "异常 (" + appController.backupReportModel.issueCount + ")"
                    : "异常"
                flat: appController.backupReportModel.filter !== 2
                highlighted: appController.backupReportModel.filter === 2
                Material.roundedScale: Material.FullScale
                onClicked: appController.backupReportModel.filter = 2
            }

            Item { Layout.fillWidth: true }
        }
    }

    Item {
        Layout.fillWidth: true
        Layout.fillHeight: true

        Label {
            visible: appController.backupReportModel.count === 0
            anchors.centerIn: parent
            text: appController.backupReportModel.totalCount === 0
                ? "暂无备份记录"
                : "没有匹配的记录"
            font.pixelSize: 15
            opacity: 0.6
        }

        ListView {
            id: listView
            visible: appController.backupReportModel.count > 0
            anchors.fill: parent
            clip: true
            topMargin: 8
            bottomMargin: 24
            spacing: 12
            model: appController.backupReportModel

            ScrollBar.vertical: ScrollBar {}

            delegate: Item {
                id: itemWrapper
                required property string id
                required property bool isRead
                required property bool hasParsedPayload
                required property string status
                required property string statusLabel
                required property string host
                required property string durationText
                required property int okCount
                required property int failCount
                required property int skipCount
                required property int taskCount
                required property string topMessage
                required property var tasks
                required property string timeRangeText
                required property string source
                required property string createdAtText
                required property string fallbackTitle
                required property string fallbackBody
                required property string copyText

                readonly property bool isExpanded: Boolean(root.expandedIds[id])
                readonly property bool isHighlighted: appController.highlightMessageId === id
                readonly property var taskPreview: root.selectPreviewTasks(tasks, isExpanded)

                width: listView.width
                implicitHeight: cardRect.implicitHeight

                Rectangle {
                    id: cardRect
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Math.min(parent.width - 32, 820)
                    implicitHeight: cardColumn.implicitHeight + 32
                    radius: 12
                    color: itemWrapper.isHighlighted
                        ? Qt.alpha(Material.accent, root.isDark ? 0.16 : 0.08)
                        : (root.isDark ? "#232326" : "#FFFFFF")
                    border.width: itemWrapper.isHighlighted ? 1.5 : 1
                    border.color: itemWrapper.isHighlighted
                        ? Material.accent
                        : Qt.alpha(palette.mid, 0.35)

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (!itemWrapper.isRead) {
                                appController.markAsRead(itemWrapper.id)
                            }
                            if (itemWrapper.isHighlighted) {
                                appController.clearHighlight()
                            }
                            root.toggleExpanded(itemWrapper.id)
                        }
                    }

                    ColumnLayout {
                        id: cardColumn
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 16
                        spacing: 12

                        // Fallback layout when raw JSON payload fails to parse
                        ColumnLayout {
                            visible: !itemWrapper.hasParsedPayload
                            Layout.fillWidth: true
                            spacing: 6

                            RowLayout {
                                Layout.fillWidth: true
                                Label {
                                    Layout.fillWidth: true
                                    text: itemWrapper.fallbackTitle
                                    font.pixelSize: 15
                                    font.weight: Font.Medium
                                }
                                Label {
                                    text: itemWrapper.createdAtText
                                    font.pixelSize: 12
                                    opacity: 0.62
                                }
                            }

                            Label {
                                Layout.fillWidth: true
                                text: itemWrapper.fallbackBody
                                wrapMode: Text.Wrap
                                opacity: 0.78
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                Item { Layout.fillWidth: true }
                                ToolButton {
                                    text: "删除"
                                    font.pixelSize: 12
                                    onClicked: appController.deleteMessage(itemWrapper.id)
                                }
                            }
                        }

                        // Structured backup report layout
                        ColumnLayout {
                            visible: itemWrapper.hasParsedPayload
                            Layout.fillWidth: true
                            spacing: 10

                            // 1. Unread dot + status badge + time
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Rectangle {
                                    visible: !itemWrapper.isRead
                                    width: 8
                                    height: 8
                                    radius: 4
                                    color: Material.accent
                                }

                                Rectangle {
                                    implicitWidth: badgeText.implicitWidth + 20
                                    implicitHeight: badgeText.implicitHeight + 8
                                    radius: 12
                                    color: Theme.statusContainer(itemWrapper.status, root.isDark)

                                    Label {
                                        id: badgeText
                                        anchors.centerIn: parent
                                        text: itemWrapper.statusLabel
                                        color: Theme.statusOnContainer(itemWrapper.status, root.isDark)
                                        font.pixelSize: 12
                                        font.weight: Font.Medium
                                    }
                                }

                                Item { Layout.fillWidth: true }

                                Label {
                                    text: itemWrapper.createdAtText
                                    font.pixelSize: 12
                                    opacity: 0.62
                                }
                            }

                            // 2. Host + duration + ok/total
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10

                                Label {
                                    Layout.fillWidth: true
                                    text: itemWrapper.host
                                    font.pixelSize: 16
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                }

                                Label {
                                    visible: itemWrapper.durationText.length > 0
                                    text: itemWrapper.durationText
                                    font.family: "monospace"
                                    font.pixelSize: 12
                                    opacity: 0.72
                                }

                                Label {
                                    visible: itemWrapper.taskCount > 0
                                    text: itemWrapper.okCount + "/" + itemWrapper.taskCount
                                    font.family: "monospace"
                                    font.pixelSize: 12
                                    font.weight: Font.Medium
                                    color: Theme.statusAccent(itemWrapper.status, root.isDark)
                                }
                            }

                            // 3. Segmented task health bar
                            RowLayout {
                                visible: itemWrapper.taskCount > 0
                                Layout.fillWidth: true
                                Layout.preferredHeight: 4
                                spacing: 2

                                Rectangle {
                                    visible: itemWrapper.okCount > 0
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    Layout.preferredWidth: itemWrapper.okCount
                                    radius: 2
                                    color: Theme.taskStatusColor("success", root.isDark, palette.mid)
                                }
                                Rectangle {
                                    visible: itemWrapper.failCount > 0
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    Layout.preferredWidth: itemWrapper.failCount
                                    radius: 2
                                    color: Theme.taskStatusColor("failed", root.isDark, palette.mid)
                                }
                                Rectangle {
                                    visible: itemWrapper.skipCount > 0
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    Layout.preferredWidth: itemWrapper.skipCount
                                    radius: 2
                                    color: Qt.alpha(palette.mid, 0.45)
                                }
                            }

                            // 4. Optional top-level message
                            Label {
                                visible: itemWrapper.topMessage.length > 0
                                Layout.fillWidth: true
                                text: itemWrapper.topMessage
                                font.pixelSize: 13
                                color: itemWrapper.status === "failed"
                                    ? Material.color(Material.Red)
                                    : palette.text
                                opacity: itemWrapper.status === "failed" ? 1.0 : 0.75
                                wrapMode: Text.Wrap
                                elide: Text.ElideRight
                                maximumLineCount: itemWrapper.isExpanded ? 100 : 2
                            }

                            // 5. Task list container
                            Rectangle {
                                visible: itemWrapper.taskCount > 0
                                Layout.fillWidth: true
                                implicitHeight: taskColumn.implicitHeight + 24
                                radius: 10
                                color: Qt.alpha(palette.text, root.isDark ? 0.06 : 0.04)

                                ColumnLayout {
                                    id: taskColumn
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.margins: 12
                                    spacing: 8

                                    Repeater {
                                        model: itemWrapper.taskPreview.visible
                                        delegate: BackupTaskRow {
                                            required property var modelData
                                            Layout.fillWidth: true
                                            taskData: modelData
                                            expanded: itemWrapper.isExpanded
                                            isDark: root.isDark
                                        }
                                    }

                                    Label {
                                        visible: itemWrapper.taskPreview.hiddenCount > 0
                                        text: "还有 " + itemWrapper.taskPreview.hiddenCount + " 项"
                                        font.pixelSize: 12
                                        color: Material.accent
                                    }
                                }
                            }

                            // 6. Expanded details & actions
                            ColumnLayout {
                                visible: itemWrapper.isExpanded
                                Layout.fillWidth: true
                                spacing: 10

                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 1
                                    color: palette.mid
                                    opacity: 0.25
                                }

                                Label {
                                    visible: itemWrapper.timeRangeText.length > 0
                                    Layout.fillWidth: true
                                    text: itemWrapper.timeRangeText
                                    font.family: "monospace"
                                    font.pixelSize: 12
                                    opacity: 0.72
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Rectangle {
                                        visible: itemWrapper.source.length > 0
                                        implicitWidth: srcLabel.implicitWidth + 14
                                        implicitHeight: srcLabel.implicitHeight + 6
                                        radius: 6
                                        color: Qt.alpha(palette.text, 0.08)

                                        Label {
                                            id: srcLabel
                                            anchors.centerIn: parent
                                            text: itemWrapper.source
                                            font.pixelSize: 11
                                            opacity: 0.78
                                        }
                                    }

                                    Item { Layout.fillWidth: true }

                                    ToolButton {
                                        text: "复制"
                                        font.pixelSize: 12
                                        onClicked: appController.copyToClipboard(itemWrapper.copyText)
                                    }

                                    ToolButton {
                                        text: "删除"
                                        font.pixelSize: 12
                                        onClicked: appController.deleteMessage(itemWrapper.id)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    MessageTypeSettingsDialog {
        id: typeSettingsDialog
        typeKey: "backup_report"
        typeDisplayName: "备份通知"
        messageCount: appController.backupReportModel.totalCount
    }
}
