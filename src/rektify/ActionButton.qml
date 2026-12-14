import QtQuick
import QtQuick.Controls
import "."

// A button with an explicit look (filled accent when primary, outlined
// otherwise) and its keyboard shortcut shown beside the label.
Button {
    id: button
    property string hint
    property bool primary: false

    leftPadding: 14
    rightPadding: 14
    topPadding: 8
    bottomPadding: 8
    opacity: enabled ? 1 : 0.4

    contentItem: Row {
        spacing: 8
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: button.text
            color: button.primary ? theme.accentForeground : Style.text
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            visible: button.hint !== ""
            text: button.hint
            color: button.primary ? theme.accentForeground : Style.faint
            opacity: button.primary ? 0.65 : 1
            font.family: Style.mono
            font.pixelSize: 11
        }
    }

    background: Rectangle {
        implicitHeight: 34
        radius: 6
        color: button.primary ? (button.down ? Qt.darker(theme.accent, 1.2) : button.hovered ? Qt.lighter(theme.accent, 1.08) : theme.accent)
                              : (button.down ? Style.border : button.hovered ? Style.raised : "transparent")
        border.color: button.primary ? "transparent" : Style.border
    }
}
