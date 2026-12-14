import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "."

// Lynis's own warnings and suggestions, next to the built-in checks.
Item {
    id: lynis
    signal openCheck(string id)

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(560, parent.width - 64)
        visible: !backend.lynisInstalled || backend.lynisSummary === ""
        spacing: 14

        Text {
            Layout.fillWidth: true
            text: backend.lynisInstalled ? "Run a Lynis audit" : "Lynis isn't installed"
            color: Style.text
            font.pixelSize: 22
            font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter
        }
        Prose {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            color: Style.muted
            text: backend.lynisInstalled
                  ? "Lynis runs a few hundred more tests and reports warnings and suggestions with its own test IDs. It takes a minute or two. Results that match a hardening check link to it, so you can fix them from there."
                  : "Lynis is the security auditing tool the hardening checks are modeled on. Install it from the Arch repositories to run its full test suite alongside the hardening checks:\n\nsudo pacman -S lynis"
        }
        ActionButton {
            Layout.alignment: Qt.AlignHCenter
            primary: true
            enabled: !backend.busy
            text: backend.lynisInstalled ? "Run Lynis" : "Install Lynis"
            hint: backend.lynisInstalled ? "L" : "I"
            onClicked: backend.lynisInstalled ? backend.runLynis(true) : backend.installLynis()
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 24
        visible: backend.lynisInstalled && backend.lynisSummary !== ""
        spacing: 12

        RowLayout {
            spacing: 18
            ScoreRing { score: backend.lynisIndex; tint: theme.accent; caption: "index" }
            ColumnLayout {
                spacing: 4
                Text { text: "Lynis hardening index"; color: Style.text; font.pixelSize: 18; font.weight: Font.DemiBold }
                Text { text: backend.lynisSummary; color: Style.muted; font.pixelSize: 13 }
            }
            Item { Layout.fillWidth: true }
            ActionButton { text: "Run again"; hint: "L"; enabled: !backend.busy; onClicked: backend.runLynis(true) }
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 8
            model: backend.lynisItems
            ScrollBar.vertical: ScrollBar {}

            delegate: Rectangle {
                required property var modelData
                width: list.width - 12
                implicitHeight: col.implicitHeight + 22
                radius: 8
                color: Style.surface
                border.color: Style.border

                ColumnLayout {
                    id: col
                    x: 14; y: 11
                    width: parent.width - 28
                    spacing: 6
                    RowLayout {
                        spacing: 8
                        Badge { text: modelData.kind; tint: modelData.kind === "warning" ? Style.warn : Style.muted }
                        Text { text: modelData.test; color: Style.faint; font.family: Style.mono; font.pixelSize: 12 }
                        Item { Layout.fillWidth: true }
                        ActionButton {
                            visible: !!modelData.related
                            text: "Open the hardening check →"
                            onClicked: lynis.openCheck(modelData.related)
                        }
                        ActionButton {
                            visible: !!modelData.url
                            text: "About ↗"
                            onClicked: Qt.openUrlExternally(modelData.url)
                        }
                    }
                    Prose { Layout.fillWidth: true; text: modelData.text }
                    Prose { Layout.fillWidth: true; visible: !!modelData.details; text: modelData.details; color: Style.muted; font.pixelSize: 13 }
                    Prose { Layout.fillWidth: true; visible: !!modelData.solution; text: "Solution: " + modelData.solution; color: Style.muted; font.pixelSize: 13 }
                }
            }
        }
    }
}
