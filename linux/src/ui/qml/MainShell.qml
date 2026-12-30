// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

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

        Repeater {
            model: appController.categoryModel

            Loader {
                id: paneLoader
                required property int typeId
                required property string displayName
                required property string paneSource

                anchors.fill: parent
                visible: appController.activeEventType === typeId

                Component.onCompleted: {
                    if (paneSource.length > 0) {
                        setSource(Qt.resolvedUrl(paneSource), {
                            typeId: typeId,
                            displayName: displayName,
                            listModel: appController.modelForType(typeId),
                        })
                    }
                }
            }
        }

        SettingsPane {
            anchors.fill: parent
            visible: appController.activeEventType === 0
        }
    }
}
