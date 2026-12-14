import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// One generated file or set of commands: where it goes, how to apply it, the
// text itself, and buttons to copy, save, or (for files in your home) put it
// in place.
Rectangle {
    id: block
    property var file: ({})
    property bool installable: false
    property string status: ""
    signal install(string path, string content)

    implicitHeight: col.implicitHeight + 24
    radius: 8
    color: Style.surface
    border.color: Style.border

    TextEdit { id: clip; visible: false }

    ColumnLayout {
        id: col
        x: 14; y: 12
        width: parent.width - 28
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Text { textFormat: Text.PlainText; text: block.file.title || ""; color: Style.text; font.pixelSize: 14; font.weight: Font.DemiBold }
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                text: block.file.path || ""
                color: theme.accent
                font.family: Style.mono
                font.pixelSize: 12
                elide: Text.ElideMiddle
            }
            Text { textFormat: Text.PlainText; visible: block.status !== ""; text: block.status; color: Style.good; font.pixelSize: 12 }
            ActionButton {
                text: "Copy"
                onClicked: { clip.text = block.file.content; clip.selectAll(); clip.copy(); block.status = "Copied" }
            }
            ActionButton {
                text: "Save as…"
                onClicked: backend.saveText((block.file.path || "rektify-" + block.file.tool + ".txt").split("/").pop(), block.file.content)
            }
            ActionButton {
                visible: block.installable
                primary: true
                text: "Put it in place"
                onClicked: block.install(block.file.path, block.file.content)
            }
        }
        Text {
            textFormat: Text.PlainText
            visible: !!block.file.apply
            Layout.fillWidth: true
            text: block.file.apply || ""
            color: Style.muted
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: Math.min(code.implicitHeight + 20, 360)
            radius: 6
            color: Style.bg
            border.color: Style.border
            Flickable {
                anchors.fill: parent
                anchors.margins: 10
                clip: true
                contentWidth: code.implicitWidth
                contentHeight: code.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                ScrollBar.horizontal: ScrollBar {}
                TextEdit {
                    id: code
                    textFormat: TextEdit.PlainText
                    readOnly: true
                    selectByMouse: true
                    text: block.file.content || ""
                    color: Style.text
                    selectionColor: theme.accent
                    selectedTextColor: theme.accentForeground
                    font.family: Style.mono
                    font.pixelSize: 12
                }
            }
        }
    }
}
