// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import ".."

RowLayout {
    id: root
    required property var taskData
    required property bool expanded
    readonly property bool failed: taskData.status === "failed"
    readonly property bool skipped: taskData.status === "skipped"
    spacing: Theme.spacing

    Kirigami.Icon {
        Layout.preferredWidth: Kirigami.Units.iconSizes.small
        Layout.preferredHeight: Kirigami.Units.iconSizes.small
        Layout.alignment: Qt.AlignTop
        source: root.failed ? "dialog-cancel" : root.skipped ? "list-remove" : "dialog-ok-apply"
        color: root.failed ? Kirigami.Theme.negativeTextColor
            : root.skipped ? Kirigami.Theme.disabledTextColor : Kirigami.Theme.positiveTextColor
    }

    Label {
        Layout.preferredWidth: Kirigami.Units.gridUnit * 8
        Layout.fillWidth: !message.visible
        Layout.alignment: Qt.AlignTop
        text: root.taskData.name
        textFormat: Text.PlainText
        wrapMode: root.expanded ? Text.Wrap : Text.NoWrap
        elide: Text.ElideRight
    }

    SecondaryLabel {
        id: message
        Layout.fillWidth: true
        Layout.alignment: Qt.AlignTop
        visible: text.length > 0
        text: root.skipped && root.taskData.message.length === 0 ? "已跳过" : root.taskData.message
        textFormat: Text.PlainText
        wrapMode: root.expanded ? Text.Wrap : Text.NoWrap
        elide: Text.ElideRight
    }

    SecondaryLabel {
        Layout.alignment: Qt.AlignTop
        text: root.taskData.durationText || "—"
    }
}
