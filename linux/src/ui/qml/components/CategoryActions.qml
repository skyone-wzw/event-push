import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import ".."

RowLayout {
    id: root
    required property string typeKey
    required property string typeDisplayName
    required property int messageCount
    required property bool hasUnread
    property bool compact: false
    spacing: Theme.smallSpacing

    ToolButton {
        text: "全部已读"
        icon.name: "mail-mark-read"
        enabled: root.hasUnread
        display: root.compact ? AbstractButton.IconOnly : AbstractButton.TextBesideIcon
        ToolTip.text: text
        ToolTip.visible: root.compact && hovered
        ToolTip.delay: Kirigami.Units.toolTipDelay
        onClicked: appController.markAllRead(root.typeKey)
    }

    ToolButton {
        text: "消息设置"
        icon.name: "notifications"
        display: root.compact ? AbstractButton.IconOnly : AbstractButton.TextBesideIcon
        ToolTip.text: text
        ToolTip.visible: root.compact && hovered
        ToolTip.delay: Kirigami.Units.toolTipDelay
        onClicked: typeSettingsDialog.open()
    }

    MessageTypeSettingsDialog {
        id: typeSettingsDialog
        typeKey: root.typeKey
        typeDisplayName: root.typeDisplayName
        messageCount: root.messageCount
    }
}
