pragma Singleton
import QtQuick
import org.kde.kirigami as Kirigami

QtObject {
    readonly property int smallSpacing: Kirigami.Units.smallSpacing
    readonly property int spacing: 2 * smallSpacing
    readonly property int margin: 3 * smallSpacing
}
