import QtQuick
import "."

// A small rounded label: severity, status, category.
Rectangle {
    id: badge
    property string text
    property color tint: Style.muted
    property bool filled: false

    implicitWidth: label.implicitWidth + 14
    implicitHeight: 20
    radius: 4
    color: filled ? tint : Qt.rgba(tint.r, tint.g, tint.b, 0.14)
    border.color: filled ? tint : Qt.rgba(tint.r, tint.g, tint.b, 0.35)

    Text {
        id: label
        textFormat: Text.PlainText
        anchors.centerIn: parent
        text: badge.text
        color: badge.filled ? Style.bg : badge.tint
        font.pixelSize: 11
        font.weight: Font.DemiBold
        font.capitalization: Font.AllUppercase
        font.letterSpacing: 0.4
    }
}
