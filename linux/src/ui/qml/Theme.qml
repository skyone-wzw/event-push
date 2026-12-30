// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

pragma Singleton
import QtQuick
import org.kde.kirigami as Kirigami

QtObject {
    readonly property int smallSpacing: Kirigami.Units.smallSpacing
    readonly property int spacing: 2 * smallSpacing
    readonly property int margin: 3 * smallSpacing
}
