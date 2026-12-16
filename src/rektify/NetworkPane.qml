import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// The network side of security: traffic, open ports, scanning, the
// firewall, rule generation, app isolation, intrusion detection and privacy.
Item {
    id: pane
    property string section: "traffic"   // traffic, ports, scan, firewall, rules, isolation, ids, privacy

    // Live counters only tick while someone is looking.
    property bool shown: false
    onShownChanged: network.monitoring = shown && section === "traffic"
    onSectionChanged: {
        network.monitoring = shown && section === "traffic"
        if (section === "ports")
            network.refreshSockets()
    }

    function generateRules() { rulesView.generate() }
    function prefillRule(spec) {
        section = "rules"
        rulesView.prefill(spec)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 46
            color: Style.bg
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                spacing: 4
                Repeater {
                    model: [
                        { id: "traffic", label: "Traffic", hint: "live" },
                        { id: "ports", label: "Open ports", hint: String(network.listeners.filter(l => l.scope !== "local" && l.scope !== "containers").length) },
                        { id: "scan", label: "Port scan", hint: scanner.hosts.length ? String(scanner.hosts.length) : "" },
                        { id: "firewall", label: "Firewall", hint: network.firewall.manager || "" },
                        { id: "rules", label: "Rule builder", hint: "" },
                        { id: "isolation", label: "App isolation", hint: "" },
                        { id: "privacy", label: "Privacy", hint: privacy.torActive ? "tor" : "" },
                        { id: "ids", label: "IDS", hint: ids.watchActive ? (ids.counts.critical + ids.counts.high > 0 ? String(ids.counts.critical + ids.counts.high) : "on") : "" }
                    ]
                    delegate: Rectangle {
                        required property var modelData
                        readonly property bool on: pane.section === modelData.id
                        implicitWidth: tabText.implicitWidth + 24
                        implicitHeight: 30
                        radius: 15
                        color: on ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.16) : tabMouse.containsMouse ? Style.raised : "transparent"
                        border.color: on ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.6) : "transparent"
                        Text {
                            id: tabText
                            textFormat: Text.PlainText
                            anchors.centerIn: parent
                            text: modelData.label + (modelData.hint ? "  " + modelData.hint : "")
                            color: parent.on ? theme.accent : Style.muted
                            font.pixelSize: 13
                            font.weight: parent.on ? Font.DemiBold : Font.Normal
                        }
                        MouseArea { id: tabMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: pane.section = modelData.id }
                    }
                }
                Item { Layout.fillWidth: true }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Style.border }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: ["traffic", "ports", "scan", "firewall", "rules", "isolation", "privacy", "ids"].indexOf(pane.section)
            TrafficView {}
            PortsView { onRuleRequested: spec => pane.prefillRule(spec) }
            ScanView {}
            FirewallView {
                onGenerateRequested: pane.section = "rules"
                onDnsRequested: pane.prefillRule({ dns: true })
            }
            RulesView { id: rulesView }
            IsolationView {}
            PrivacyView {}
            IdsView {}
        }
    }
}
