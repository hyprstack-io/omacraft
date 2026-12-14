import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// Live output of a fix, revert, or install, kept open until dismissed.
AppDialog {
    id: dialog
    property string heading: "Working…"
    readonly property bool working: backend.busy && backend.activity !== "recheck"

    title: working ? "Working…" : heading
    width: Math.min(780, Overlay.overlay ? Overlay.overlay.width - 80 : 780)
    height: Math.min(560, Overlay.overlay ? Overlay.overlay.height - 80 : 560)
    closePolicy: working ? Popup.NoAutoClose : Popup.CloseOnEscape

    actions: [
        ActionButton { text: "Close"; hint: "Esc"; primary: !dialog.working; enabled: !dialog.working; onClicked: dialog.close() }
    ]

    Text {
        Layout.fillWidth: true
        visible: backend.busy
        text: backend.statusText
        color: Style.muted
        elide: Text.ElideRight
    }
    ScrollView {
        id: scroller
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        background: Rectangle { color: Style.bg; radius: 6; border.color: Style.border }
        Prose {
            padding: 12
            text: backend.log
            font.family: Style.mono
            font.pixelSize: 12
            wrapMode: Text.WrapAnywhere
            width: scroller.availableWidth
            onTextChanged: cursorPosition = length
        }
    }
}
