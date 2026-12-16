import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// How to get Wazuh results into the checklist. The setup needs sudo and
// Docker, so it runs in a terminal; this gives the commands to copy.
AppDialog {
    id: dialog
    title: "Set up Wazuh"
    width: Math.min(680, Overlay.overlay ? Overlay.overlay.width - 80 : 680)

    property string copied: ""

    // TextEdit owns the clipboard plumbing; it never shows.
    TextEdit { id: clip; visible: false }
    function copy(text) {
        clip.text = text
        clip.selectAll()
        clip.copy()
        copied = text
    }

    property string installError: ""

    actions: [
        ActionButton { text: "Close"; hint: "Esc"; onClicked: dialog.close() },
        ActionButton { text: "Refresh sources"; hint: "R"; onClicked: { dialog.close(); hub.refresh() } }
    ]

    // The opt-in installer: REKTify starts the setup itself, in a terminal,
    // because it needs your sudo password and shows Docker's progress.
    Rectangle {
        Layout.fillWidth: true
        Layout.topMargin: 4
        implicitHeight: autoCol.implicitHeight + 28
        radius: 8
        color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.08)
        border.color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.45)
        ColumnLayout {
            id: autoCol
            x: 14; y: 14
            width: parent.width - 28
            spacing: 8
            Text { textFormat: Text.PlainText; text: "Let REKTify set it up"; color: Style.text; font.pixelSize: 15; font.weight: Font.DemiBold }
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                text: hub.wazuhInstalling
                      ? "Setting up in the terminal window. Follow it there; this card turns green by itself when Wazuh is connected."
                      : "Opens a terminal and runs the whole setup for you: the Wazuh manager in Docker, this computer's agent, and the read-only connection. You'll type your password for sudo there. Nothing is installed until you press the button."
                color: Style.muted
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
            RowLayout {
                spacing: 10
                ActionButton {
                    primary: true
                    text: hub.wazuhInstalling ? "Setting up…" : "Install and connect Wazuh"
                    enabled: !hub.wazuhInstalling
                    onClicked: dialog.installError = hub.installWazuh()
                }
                BusyIndicator { visible: hub.wazuhInstalling; running: visible; implicitWidth: 28; implicitHeight: 28 }
                Text { textFormat: Text.PlainText; visible: dialog.installError !== ""; Layout.fillWidth: true; text: dialog.installError; color: Style.bad; font.pixelSize: 12; wrapMode: Text.Wrap }
            }
        }
    }

    Prose {
        Layout.fillWidth: true
        color: Style.muted
        text: "Wazuh watches this computer all the time: it checks its configuration against the CIS benchmark for Arch and records every change to the files attackers go after. REKTify reads those results with a read-only account, so they land on this checklist next to everything else."
    }

    Repeater {
        model: [
            { heading: "Or run it yourself in a terminal", command: "omacraft-wazuh all",
              note: "Deploys a hardened Wazuh manager in Docker, reachable only from this computer, with passwords of its own; installs and enrolls this computer's agent; and connects REKTify. Needs Docker, about 3 GB of memory while it runs, and about 8 GB of disk for its images." },
            { heading: "Or connect a Wazuh you already run", command: "omacraft-wazuh connect --dir /path/to/your/wazuh-docker/single-node",
              note: "The manager's API must answer on 127.0.0.1:55000. Without an .env holding API_PASSWORD it asks for the API admin password. For a manager on another machine, forward the port first: ssh -L 55000:127.0.0.1:55000 that-machine" },
            { heading: "Check what's set up", command: "omacraft-wazuh status", note: "" }
        ]
        delegate: ColumnLayout {
            required property var modelData
            Layout.fillWidth: true
            Layout.topMargin: 6
            spacing: 6
            Text { textFormat: Text.PlainText; text: modelData.heading; color: Style.text; font.pixelSize: 14; font.weight: Font.DemiBold }
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 40
                radius: 6
                color: Style.surface
                border.color: Style.border
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 6
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        text: modelData.command
                        color: theme.accent
                        font.family: Style.mono
                        font.pixelSize: 13
                        elide: Text.ElideMiddle
                    }
                    ActionButton {
                        text: dialog.copied === modelData.command ? "Copied" : "Copy"
                        onClicked: dialog.copy(modelData.command)
                    }
                }
            }
            Text {
                textFormat: Text.PlainText
                visible: modelData.note !== ""
                Layout.fillWidth: true
                text: modelData.note
                color: Style.muted
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
        }
    }

    Text {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        Layout.topMargin: 4
        text: "The full guide is in REKTify's README under \"Wazuh\"."
        color: Style.faint
        font.pixelSize: 12
        wrapMode: Text.Wrap
    }

    onAboutToShow: copied = ""
}
