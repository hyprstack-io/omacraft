import QtQuick
import QtQuick.Layouts
import "."

// Every keyboard shortcut, toggled with ?.
Rectangle {
    id: overlay
    color: Qt.rgba(0, 0, 0, 0.78)

    readonly property var keys: [
        ["Space", "Audit and refresh every source (asks for administrator rights)"],
        ["Shift+Space", "Audit without administrator rights"],
        ["P", "Show the system and network report"],
        ["G", "Generate the report again (on the report)"],
        ["C", "Show the combined checklist"],
        ["S", "Scan a link or email headers"],
        ["N", "Network: traffic, open ports, port scan, firewall, rules, app isolation"],
        ["R", "Refresh Wazuh and the Arch tracker"],
        ["↑ ↓  /  J K", "Move between findings"],
        ["Enter", "Fix or restore the selected finding"],
        ["M", "Mark the selected checklist entry reviewed, or reopen it"],
        ["F", "Fix everything that can be fixed, in one go"],
        ["Ctrl+Z", "Revert the selected finding's last fix"],
        ["Ctrl+Shift+Z", "Re-apply the fix you just reverted"],
        ["1  2  3  4", "Show: needs attention, passed, other, all"],
        ["T", "Switch between the hardening checks and Lynis"],
        ["L", "Run Lynis"],
        ["I", "Install Lynis"],
        ["H", "Scan for rootkits with rkhunter (installs it first if needed)"],
        ["E", "Export a Markdown report"],
        ["Shift+T", "Accent: REKTify's Gruvbox green, or your Omarchy theme's"],
        ["Esc", "Close a dialog, or stop an unprivileged run"],
        ["?", "Show or hide this help"],
        ["Q", "Quit"]
    ]

    MouseArea { anchors.fill: parent; onClicked: overlay.visible = false }

    Rectangle {
        anchors.centerIn: parent
        width: grid.implicitWidth + 64
        height: grid.implicitHeight + 96
        radius: 12
        color: Style.raised
        border.color: Style.border

        Text {
            x: 32; y: 24
            text: "Keyboard shortcuts"
            color: Style.text
            font.pixelSize: 18
            font.weight: Font.DemiBold
        }

        GridLayout {
            id: grid
            x: 32; y: 64
            columns: 2
            columnSpacing: 28
            rowSpacing: 9
            Repeater {
                model: overlay.keys.length * 2
                delegate: Text {
                    required property int index
                    readonly property var row: overlay.keys[Math.floor(index / 2)]
                    text: index % 2 === 0 ? row[0] : row[1]
                    color: index % 2 === 0 ? theme.accent : Style.text
                    font.family: index % 2 === 0 ? Style.mono : Qt.application.font.family
                    font.pixelSize: 13
                }
            }
        }
    }
}
