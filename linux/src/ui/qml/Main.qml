import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

ApplicationWindow {
    id: root
    width: 980
    height: 680
    minimumWidth: 720
    minimumHeight: 520
    visible: false
    title: "EventPush"

    Material.theme: Material.System
    readonly property bool isDark: Material.theme === Material.Dark
        || (Material.theme === Material.System && palette.window.hslLightness < 0.5)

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

    // Bottom toast banner (desktop equivalent of Material Snackbar)
    Rectangle {
        id: toastBanner
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 24
        width: Math.min(toastLabel.implicitWidth + 32, parent.width - 48)
        height: 40
        radius: 8
        color: root.isDark ? "#E6E1E5" : "#313033"
        opacity: 0
        visible: opacity > 0
        z: 100

        Behavior on opacity {
            NumberAnimation { duration: 150 }
        }

        Label {
            id: toastLabel
            anchors.centerIn: parent
            color: root.isDark ? "#313033" : "#F4EFF4"
            elide: Text.ElideRight
            width: Math.min(implicitWidth, root.width - 80)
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
