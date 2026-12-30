// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

import QtQuick
import QtQuick.Controls
import org.kde.kirigami as Kirigami
import ".."

Control {
    id: card
    property bool highlighted: false
    property bool interactive: false
    signal clicked()

    leftPadding: Theme.margin
    rightPadding: Theme.margin
    topPadding: Theme.margin
    bottomPadding: Theme.margin
    Kirigami.Theme.inherit: false
    Kirigami.Theme.colorSet: Kirigami.Theme.View

    background: Rectangle {
        radius: Kirigami.Units.cornerRadius
        color: card.highlighted
            ? Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, 0.18)
            : Kirigami.Theme.backgroundColor
        border.color: card.highlighted
            ? Kirigami.Theme.highlightColor
            : Kirigami.ColorUtils.linearInterpolation(color, Kirigami.Theme.textColor, Kirigami.Theme.frameContrast)

        MouseArea {
            anchors.fill: parent
            enabled: card.interactive
            onClicked: card.clicked()
        }
    }
}
