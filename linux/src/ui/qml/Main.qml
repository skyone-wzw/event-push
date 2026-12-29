import QtQuick
import QtQuick.Controls

ApplicationWindow {
    id: root
    width: 980
    height: 680
    minimumWidth: 720
    minimumHeight: 520
    visible: false
    title: "EventPush"

    readonly property bool isDark: palette.window.hslLightness < 0.5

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
        anchors.bottomMargin: 24
        width: Math.min(toastLabel.implicitWidth + 32, parent.width - 48)
        height: 40
        radius: 6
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
