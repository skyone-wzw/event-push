// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import ".."

RowLayout {
    id: root
    required property int typeId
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
        onClicked: appController.markAllRead(root.typeId)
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
        typeId: root.typeId
        typeDisplayName: root.typeDisplayName
        messageCount: root.messageCount
    }
}
