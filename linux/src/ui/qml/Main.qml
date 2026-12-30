// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

import QtQuick
import QtQuick.Controls
import org.kde.kirigami as Kirigami

ApplicationWindow {
    id: root
    width: 980
    height: 680
    minimumWidth: 720
    minimumHeight: 520
    visible: false
    title: "EventPush"

    onClosing: function(close) {
        if (appController.handleWindowCloseRequested()) {
            close.accepted = false
        }
    }

    Loader {
        id: contentLoader
        anchors.fill: parent
        sourceComponent: appController.isConfigured ? mainShellComponent : setupViewComponent
    }

    Component {
        id: setupViewComponent
        SetupView {}
    }

    Component {
        id: mainShellComponent
        MainShell {}
    }

    // Bottom toast banner
    Rectangle {
        id: toastBanner
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 2 * Theme.margin
        width: Math.min(toastLabel.implicitWidth + 2 * Theme.margin, parent.width - 4 * Theme.margin)
        height: toastLabel.implicitHeight + 2 * Theme.spacing
        radius: Kirigami.Units.cornerRadius
        color: palette.toolTipBase
        border.width: 1
        border.color: Qt.alpha(palette.mid, 0.5)
        opacity: 0
        visible: opacity > 0
        z: 100

        Behavior on opacity {
            NumberAnimation { duration: 150 }
        }

        Label {
            id: toastLabel
            anchors.centerIn: parent
            color: palette.toolTipText
            elide: Text.ElideRight
            width: parent.width - 2 * Theme.margin
            horizontalAlignment: Text.AlignHCenter
        }

        Timer {
            id: toastTimer
            interval: 2600
            onTriggered: toastBanner.opacity = 0
        }
    }

    Connections {
        target: appController
        function onToastRequested(message) {
            toastLabel.text = message
            toastBanner.opacity = 1
            toastTimer.restart()
        }
    }
}
