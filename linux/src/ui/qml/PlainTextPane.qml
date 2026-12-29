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

    function applyHighlightIfPossible() {
        var targetId = appController.highlightMessageId
        if (appController.activePage !== "plain_text" || targetId.length === 0) {
            return
        }
        var idx = appController.plainTextModel.indexOfId(targetId)
        if (idx >= 0) {
            var next = Object.assign({}, expandedIds)
            next[targetId] = true
            expandedIds = next
            listView.positionViewAtIndex(idx, ListView.Center)
            appController.markAsRead(targetId)
        }
    }

    Connections {
        target: appController
        function onHighlightMessageIdChanged() { root.applyHighlightIfPossible() }
        function onActivePageChanged() { root.applyHighlightIfPossible() }
    }

    Connections {
        target: appController.plainTextModel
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
                text: "纯文本消息"
                font.pixelSize: 18
                font.weight: Font.Medium
            }

            ToolButton {
                text: "全部已读"
                visible: appController.plainTextModel.count > 0
                onClicked: appController.markAllRead("plain_text")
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

    Item {
        Layout.fillWidth: true
        Layout.fillHeight: true

        Label {
            visible: appController.plainTextModel.count === 0
            anchors.centerIn: parent
            text: "暂无消息"
            font.pixelSize: 15
            opacity: 0.6
        }

        ListView {
            id: listView
            visible: appController.plainTextModel.count > 0
            anchors.fill: parent
            clip: true
            topMargin: 16
            bottomMargin: 24
            spacing: 10
            model: appController.plainTextModel

            ScrollBar.vertical: ScrollBar {}

            delegate: Item {
                id: rowWrapper
                required property string id
                required property string title
                required property string body
                required property string source
                required property string createdAtText
                required property bool isRead
                required property string copyText

                readonly property bool isExpanded: Boolean(root.expandedIds[id])
                readonly property bool isHighlighted: appController.highlightMessageId === id

                width: listView.width
                implicitHeight: cardRect.implicitHeight

                Rectangle {
                    id: cardRect
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Math.min(parent.width - 32, 820)
                    implicitHeight: cardColumn.implicitHeight + 28
                    radius: 12
                    color: rowWrapper.isHighlighted
                        ? Qt.alpha(Material.accent, root.isDark ? 0.18 : 0.10)
                        : (root.isDark ? "#232326" : "#FFFFFF")
                    border.width: rowWrapper.isHighlighted ? 1.5 : 1
                    border.color: rowWrapper.isHighlighted
                        ? Material.accent
                        : Qt.alpha(palette.mid, 0.35)

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (!rowWrapper.isRead) {
                                appController.markAsRead(rowWrapper.id)
                            }
                            if (rowWrapper.isHighlighted) {
                                appController.clearHighlight()
                            }
                            root.toggleExpanded(rowWrapper.id)
                        }
                    }

                    ColumnLayout {
                        id: cardColumn
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 14
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Rectangle {
                                visible: !rowWrapper.isRead
                                width: 8
                                height: 8
                                radius: 4
                                color: Material.accent
                            }

                            Label {
                                Layout.fillWidth: true
                                text: rowWrapper.title
                                font.pixelSize: 15
                                font.weight: Font.Medium
                                elide: Text.ElideRight
                            }

                            Label {
                                text: rowWrapper.createdAtText
                                font.pixelSize: 12
                                opacity: 0.62
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            text: rowWrapper.body
                            font.pixelSize: 14
                            wrapMode: Text.Wrap
                            elide: Text.ElideRight
                            maximumLineCount: rowWrapper.isExpanded ? 1000 : 4
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Rectangle {
                                visible: rowWrapper.source.length > 0
                                implicitWidth: sourceLabel.implicitWidth + 14
                                implicitHeight: sourceLabel.implicitHeight + 6
                                radius: 6
                                color: Qt.alpha(palette.text, 0.08)

                                Label {
                                    id: sourceLabel
                                    anchors.centerIn: parent
                                    text: rowWrapper.source
                                    font.pixelSize: 11
                                    opacity: 0.78
                                }
                            }

                            Item { Layout.fillWidth: true }

                            ToolButton {
                                text: "复制"
                                font.pixelSize: 12
                                onClicked: appController.copyToClipboard(rowWrapper.copyText)
                            }

                            ToolButton {
                                text: "删除"
                                font.pixelSize: 12
                                onClicked: appController.deleteMessage(rowWrapper.id)
                            }
                        }
                    }
                }
            }
        }
    }

    MessageTypeSettingsDialog {
        id: typeSettingsDialog
        typeKey: "plain_text"
        typeDisplayName: "纯文本消息"
        messageCount: appController.plainTextModel.count
    }
}
