import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// Asks before running one fix, showing the exact script that will run.
AppDialog {
    id: dialog
    property string checkId
    readonly property var d: checkId ? backend.details(checkId) : ({})

    title: "Apply this fix?"
    width: Math.min(720, Overlay.overlay ? Overlay.overlay.width - 80 : 720)
    height: Math.min(600, Overlay.overlay ? Overlay.overlay.height - 80 : 600)

    function apply() {
        close()
        backend.applyFixes([checkId])
    }

    actions: [
        ActionButton { text: "Cancel"; hint: "Esc"; onClicked: dialog.reject() },
        ActionButton { text: "Apply as root"; hint: "Enter"; primary: true; onClicked: dialog.apply() }
    ]

    Shortcut { sequences: ["Return", "Enter"]; enabled: dialog.visible; onActivated: dialog.apply() }

    Text { Layout.fillWidth: true; text: dialog.d.title || ""; color: Style.text; font.pixelSize: 15; font.weight: Font.DemiBold; wrapMode: Text.Wrap }
    Prose { Layout.fillWidth: true; text: dialog.d.fixSummary || ""; color: Style.muted }
    Text {
        visible: !!dialog.d.fixCaution
        Layout.fillWidth: true
        text: "⚠  " + (dialog.d.fixCaution || "")
        color: Style.warn
        wrapMode: Text.Wrap
    }
    SectionTitle { text: "This script runs as root" }
    ScrollView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        background: Rectangle { color: Style.bg; radius: 6; border.color: Style.border }
        Prose {
            padding: 12
            text: dialog.d.fixScript || ""
            font.family: Style.mono
            font.pixelSize: 12
            color: Style.muted
            wrapMode: Text.NoWrap
        }
    }
    Text {
        Layout.fillWidth: true
        text: "Files the fix changes are backed up to /var/lib/rektify/backups first. If anything fails, it is rolled back automatically."
        color: Style.faint
        font.pixelSize: 12
        wrapMode: Text.Wrap
    }
}
