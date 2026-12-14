import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// Every port something on this computer listens on, and whether other
// devices can actually reach it.
Flickable {
    id: view
    signal ruleRequested(var spec)

    clip: true
    contentWidth: width
    contentHeight: body.implicitHeight + 40
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}

    readonly property var exposed: network.listeners.filter(l => l.scope !== "local" && l.scope !== "containers")
    readonly property var local: network.listeners.filter(l => l.scope === "local" || l.scope === "containers")

    ColumnLayout {
        id: body
        x: 20; y: 16
        width: view.width - 40
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text { textFormat: Text.PlainText; text: "Ports open on this computer"; color: Style.text; font.pixelSize: 20; font.weight: Font.DemiBold }
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: view.exposed.length + " listening on a network address, " + view.local.length + " on this computer only."
                          + (network.firewall.collected ? " Firewall read " + network.firewall.when + "." : " Audit the firewall to see which of them other devices can reach.")
                    color: Style.muted
                    font.pixelSize: 13
                    wrapMode: Text.Wrap
                }
            }
            ActionButton { text: "Audit firewall (admin)"; enabled: !backend.busy; onClicked: network.auditFirewall() }
            ActionButton { text: "Show every process (admin)"; enabled: !backend.busy; onClicked: network.listAllListeners() }
            ActionButton { text: "Refresh"; onClicked: network.refreshSockets() }
        }

        Repeater {
            model: [
                { title: "Listening on the network", rows: view.exposed, empty: "Nothing listens beyond this computer. Nice." },
                { title: "This computer and its containers only", rows: view.local, empty: "None." }
            ]
            delegate: ColumnLayout {
                required property var modelData
                Layout.fillWidth: true
                spacing: 6
                SectionTitle { text: modelData.title + " · " + modelData.rows.length }
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: rows.implicitHeight + 12
                    radius: 8
                    color: Style.surface
                    border.color: Style.border
                    Column {
                        id: rows
                        x: 12; y: 6
                        width: parent.width - 24
                        Text {
                            visible: modelData.rows.length === 0
                            textFormat: Text.PlainText
                            text: modelData.empty
                            color: Style.muted
                            font.pixelSize: 13
                            topPadding: 8; bottomPadding: 8
                        }
                        Repeater {
                            model: modelData.rows
                            delegate: Item {
                                id: row
                                required property var modelData
                                width: rows.width
                                height: 40
                                RowLayout {
                                    anchors.fill: parent
                                    spacing: 12
                                    Rectangle {
                                        implicitWidth: 8; implicitHeight: 8; radius: 4
                                        color: row.modelData.scope === "local" || row.modelData.scope === "containers" ? Style.faint : Style.severityColor(row.modelData.exposure)
                                    }
                                    Text {
                                        textFormat: Text.PlainText
                                        Layout.preferredWidth: 90
                                        text: row.modelData.proto.toUpperCase() + " " + row.modelData.port
                                        color: Style.text
                                        font.family: Style.mono
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 1
                                        Text {
                                            textFormat: Text.PlainText
                                            Layout.fillWidth: true
                                            text: (row.modelData.service || "Unknown service") + " · " + (row.modelData.process || "process hidden (needs admin)")
                                            color: Style.text
                                            font.pixelSize: 13
                                            elide: Text.ElideRight
                                        }
                                        Text {
                                            textFormat: Text.PlainText
                                            Layout.fillWidth: true
                                            text: row.modelData.address
                                            color: Style.faint
                                            font.family: Style.mono
                                            font.pixelSize: 11
                                            elide: Text.ElideRight
                                        }
                                    }
                                    Badge { visible: row.modelData.plaintext; text: "unencrypted"; tint: Style.bad }
                                    Badge { visible: row.modelData.docker; text: "docker"; tint: "#83a598" }
                                    Badge { text: Style.verdictLabel(row.modelData.verdict); tint: Style.verdictColor(row.modelData.verdict) }
                                    ActionButton {
                                        visible: row.modelData.scope !== "local" && row.modelData.scope !== "containers"
                                        text: "Make a rule"
                                        onClicked: view.ruleRequested({ proto: row.modelData.proto, port: row.modelData.port })
                                    }
                                }
                                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Style.border; opacity: 0.5 }
                            }
                        }
                    }
                }
            }
        }
        Prose {
            Layout.fillWidth: true
            color: Style.faint
            font.pixelSize: 12
            text: "Ports that Docker publishes skip ufw and firewalld: Docker adds its own rules ahead of them. To keep a container's port private, publish it as 127.0.0.1:PORT:PORT."
        }
    }
}
