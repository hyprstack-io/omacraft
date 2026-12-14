import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// The look every dialog shares. Actions go in the footer row as ActionButtons.
Dialog {
    id: dialog
    default property alias body: content.data
    property alias actions: actionRow.data

    modal: true
    anchors.centerIn: Overlay.overlay
    leftPadding: 24
    rightPadding: 24
    topPadding: 4
    bottomPadding: 0

    Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.62) }

    background: Rectangle {
        color: Style.raised
        radius: 12
        border.color: Style.border
    }

    header: Text {
        text: dialog.title
        color: Style.text
        font.pixelSize: 18
        font.weight: Font.DemiBold
        elide: Text.ElideRight
        leftPadding: 24
        rightPadding: 24
        topPadding: 22
        bottomPadding: 10
    }

    contentItem: ColumnLayout {
        id: content
        spacing: 10
    }

    footer: Item {
        implicitHeight: 68
        RowLayout {
            id: actionRow
            anchors.right: parent.right
            anchors.rightMargin: 24
            anchors.verticalCenter: parent.verticalCenter
            spacing: 8
        }
    }
}
