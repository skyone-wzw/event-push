// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import ".."

RowLayout {
    id: root
    required property string messageId
    property string copyText: ""
    spacing: Theme.spacing

    ToolButton {
        visible: root.copyText.length > 0
        text: "复制"
        icon.name: "edit-copy"
        display: AbstractButton.IconOnly
        ToolTip.text: text
        ToolTip.visible: hovered
        ToolTip.delay: Kirigami.Units.toolTipDelay
        onClicked: appController.copyToClipboard(root.copyText)
    }

    ToolButton {
        text: "删除"
        icon.name: "edit-delete"
        display: AbstractButton.IconOnly
        ToolTip.text: text
        ToolTip.visible: hovered
        ToolTip.delay: Kirigami.Units.toolTipDelay
        onClicked: appController.deleteMessage(root.messageId)
    }
}
