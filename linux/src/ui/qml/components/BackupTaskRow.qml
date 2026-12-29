import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import ".."

RowLayout {
    id: root
    property var taskData: ({})
    property bool expanded: false
    property bool isDark: false

    readonly property string status: taskData.status || "success"
    readonly property string statusColor: Theme.taskStatusColor(status, isDark, palette.text)
    readonly property string messageText: taskData.message || ""
    readonly property string durationText: taskData.durationText || ""

    width: parent ? parent.width : implicitWidth
    spacing: 8

    Label {
        Layout.alignment: Qt.AlignTop
        Layout.topMargin: 1
        text: Theme.taskStatusSymbol(root.status)
        color: root.statusColor
        font.weight: Font.Bold
        font.pixelSize: 13
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 2

        Label {
            Layout.fillWidth: true
            text: root.taskData.name || ""
            font.pixelSize: 13
            font.weight: Font.Medium
            elide: Text.ElideRight
        }

        Label {
            visible: root.messageText.length > 0
            Layout.fillWidth: true
            text: root.messageText
            font.pixelSize: 12
            color: root.status === "failed" ? Material.color(Material.Red) : palette.text
            opacity: root.status === "failed" ? 1.0 : 0.72
            wrapMode: root.expanded ? Text.Wrap : Text.NoWrap
            elide: Text.ElideRight
            maximumLineCount: root.expanded ? 100 : 1
        }
    }

    Label {
        visible: root.durationText.length > 0
        Layout.alignment: Qt.AlignTop
        text: root.durationText
        font.family: "monospace"
        font.pixelSize: 12
        opacity: 0.7
    }
}
