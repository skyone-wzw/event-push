import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

RowLayout {
    spacing: 0

    Sidebar {
        Layout.preferredWidth: 268
        Layout.fillHeight: true
    }

    Kirigami.Separator {
        Layout.fillHeight: true
    }

    Item {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.margins: Theme.margin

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
