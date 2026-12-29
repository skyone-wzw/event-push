import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

RowLayout {
    id: root
    spacing: 0

    Sidebar {
        Layout.preferredWidth: 268
        Layout.fillHeight: true
    }

    Rectangle {
        Layout.preferredWidth: 1
        Layout.fillHeight: true
        color: palette.mid
        opacity: 0.25
    }

    Item {
        Layout.fillWidth: true
        Layout.fillHeight: true

        PlainTextPane {
            anchors.fill: parent
            visible: appController.activePage === "plain_text"
        }

        BackupPane {
            anchors.fill: parent
            visible: appController.activePage === "backup_report"
        }

        SettingsPane {
            anchors.fill: parent
            visible: appController.activePage === "settings"
        }
    }
}
