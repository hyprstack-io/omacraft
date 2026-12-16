import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// Find open ports on this computer or the devices on your network.
Flickable {
    id: view
    clip: true
    contentWidth: width
    contentHeight: body.implicitHeight + 40
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}

    property string targetMode: "self"
    readonly property string target: targetMode === "custom" ? customTarget.text.trim() : targetMode

    ColumnLayout {
        id: body
        x: 20; y: 16
        width: view.width - 40
        spacing: 12

        Text { textFormat: Text.PlainText; text: "Port scan"; color: Style.text; font.pixelSize: 20; font.weight: Font.DemiBold }
        Prose {
            Layout.fillWidth: true
            color: Style.muted
            font.pixelSize: 13
            text: "Looks for ports left open by accident: a database, a dev server, a printer's Telnet. It tries a TCP connection to each port, notes what answers, and reads the first thing the service says. No administrator rights or raw packets are needed. Only private networks and this computer can be scanned, and only scan networks you own or have permission to test."
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: form.implicitHeight + 28
            radius: 8
            color: Style.surface
            border.color: Style.border
            GridLayout {
                id: form
                x: 14; y: 14
                width: parent.width - 28
                columns: 2
                columnSpacing: 16
                rowSpacing: 10

                Text { textFormat: Text.PlainText; text: "Scan"; color: Style.muted; font.pixelSize: 13 }
                RowLayout {
                    spacing: 6
                    Repeater {
                        model: [
                            { id: "self", label: "This computer" },
                            { id: "lan", label: "My network" + (scanner.localNetworks.length ? " (" + scanner.localNetworks.join(", ") + ")" : "") },
                            { id: "gateway", label: "My router" },
                            { id: "custom", label: "An address or range" }
                        ]
                        delegate: RadioButton {
                            required property var modelData
                            text: modelData.label
                            checked: view.targetMode === modelData.id
                            onClicked: view.targetMode = modelData.id
                        }
                    }
                }
                Item { visible: view.targetMode === "custom"; implicitWidth: 1 }
                TextField {
                    id: customTarget
                    visible: view.targetMode === "custom"
                    Layout.preferredWidth: 320
                    placeholderText: "192.168.1.20 or 192.168.1.0/24"
                    font.family: Style.mono
                }

                Text { textFormat: Text.PlainText; text: "Ports"; color: Style.muted; font.pixelSize: 13 }
                RowLayout {
                    spacing: 8
                    ComboBox {
                        id: portsBox
                        Layout.preferredWidth: 300
                        textRole: "label"
                        valueRole: "id"
                        model: [
                            { id: "common", label: "Common services" },
                            { id: "wellknown", label: "Well-known (1-1024)" },
                            { id: "all", label: "All 65535 (one address only)" },
                            { id: "custom", label: "Choose…" }
                        ]
                    }
                    TextField {
                        id: customPorts
                        visible: portsBox.currentValue === "custom"
                        Layout.preferredWidth: 240
                        placeholderText: "22,80,443,8000-8100"
                        font.family: Style.mono
                    }
                }

                Item { implicitWidth: 1 }
                RowLayout {
                    spacing: 8
                    ActionButton {
                        primary: true
                        text: scanner.running ? "Scanning…" : "Scan"
                        enabled: !scanner.running
                        onClicked: scanner.scan(view.target, portsBox.currentValue === "custom" ? customPorts.text : portsBox.currentValue)
                    }
                    ActionButton {
                        visible: scanner.nmapInstalled
                        text: "Deep scan with nmap"
                        enabled: !scanner.running
                        onClicked: scanner.scanWithNmap(view.target)
                    }
                    ActionButton {
                        visible: !scanner.nmapInstalled
                        text: "Install nmap (admin)"
                        enabled: !backend.busy
                        onClicked: backend.installTool("nmap")
                    }
                    ActionButton { visible: scanner.running; text: "Stop"; onClicked: scanner.stop() }
                }
            }
        }

        // Network health: is it this computer, the router, the internet or DNS?
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: healthCol.implicitHeight + 24
            radius: 8
            color: Style.surface
            border.color: Style.border
            ColumnLayout {
                id: healthCol
                x: 14; y: 12
                width: parent.width - 28
                spacing: 8
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text { textFormat: Text.PlainText; text: "Network health"; color: Style.text; font.pixelSize: 15; font.weight: Font.DemiBold }
                        Text {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            text: netdiag.verdict !== "" ? netdiag.verdict
                                  : "Something not loading? This checks, in order, your connection, the router, the internet, DNS, a captive portal and the packet size, and stops where it breaks."
                            color: netdiag.verdict !== "" ? Style.text : Style.muted
                            font.pixelSize: 12
                        }
                    }
                    ActionButton { primary: !netdiag.running; text: netdiag.running ? "Stop" : "Check my connection"; onClicked: netdiag.running ? netdiag.cancel() : netdiag.run() }
                }
                Repeater {
                    model: netdiag.steps
                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 10
                        Text {
                            Layout.preferredWidth: 16
                            textFormat: Text.PlainText
                            text: ({ ok: "✓", warn: "!", fail: "✗", running: "…", skip: "–", pending: "·" })[modelData.status] || "·"
                            color: ({ ok: Style.good, warn: Style.warn, fail: Style.bad, running: theme.accent })[modelData.status] || Style.faint
                            font.pixelSize: 14
                            font.weight: Font.Bold
                        }
                        Text { Layout.preferredWidth: 150; textFormat: Text.PlainText; text: modelData.label; color: modelData.status === "skip" || modelData.status === "pending" ? Style.faint : Style.text; font.pixelSize: 13 }
                        Text { Layout.fillWidth: true; textFormat: Text.PlainText; wrapMode: Text.Wrap; text: modelData.detail; color: modelData.status === "fail" ? Style.bad : Style.muted; font.pixelSize: 12 }
                    }
                }
            }
        }

        // nmap presets: one click each, against the target chosen above.
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 6
            spacing: 8
            Text { textFormat: Text.PlainText; text: "nmap presets"; color: Style.text; font.pixelSize: 16; font.weight: Font.DemiBold }
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: scanner.nmapInstalled ? "Run against: " + (view.targetMode === "custom" ? (view.target || "an address") : view.targetMode === "lan" ? "my network" : view.targetMode === "gateway" ? "your router" : "this computer")
                                            : "nmap isn't installed"
                color: Style.muted
                font.pixelSize: 12
                elide: Text.ElideRight
            }
        }
        Repeater {
            model: [
                { id: "Discover", label: "What's there" },
                { id: "Audit", label: "Security audits" },
                { id: "Devices", label: "One kind of device or service" }
            ]
            delegate: ColumnLayout {
                id: groupCol
                required property var modelData
                Layout.fillWidth: true
                spacing: 8
                Text { textFormat: Text.PlainText; text: groupCol.modelData.label.toUpperCase(); color: Style.faint; font.pixelSize: 11; font.letterSpacing: 1; Layout.topMargin: 4 }
        GridLayout {
            Layout.fillWidth: true
            columns: Math.max(1, Math.floor(width / 280))
            columnSpacing: 10
            rowSpacing: 10
            Repeater {
                model: scanner.presets.filter(p => p.group === groupCol.modelData.id)
                delegate: Rectangle {
                    id: presetCard
                    required property var modelData
                    readonly property bool usable: scanner.nmapInstalled && !scanner.running
                                                   && (!modelData.oneHost || (view.targetMode === "custom" && view.target !== "" && view.target.indexOf("/") < 0))
                    readonly property bool current: scanner.lastPreset === modelData.id
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredWidth: 1
                    implicitHeight: presetCol.implicitHeight + 24
                    radius: 8
                    color: presetMouse.containsMouse && usable ? Style.raised : Style.surface
                    border.color: current ? theme.accent : Style.border
                    opacity: usable || current ? 1 : 0.55
                    ColumnLayout {
                        id: presetCol
                        x: 14; y: 12
                        width: parent.width - 28
                        spacing: 4
                        RowLayout {
                            Layout.fillWidth: true
                            Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: presetCard.modelData.label; color: presetCard.current ? theme.accent : Style.text; font.pixelSize: 14; font.weight: Font.DemiBold }
                            Text { visible: presetCard.current && scanner.running; textFormat: Text.PlainText; text: "running…"; color: theme.accent; font.pixelSize: 11 }
                            Badge { visible: presetCard.modelData.oneHost; text: "one address"; tint: Style.muted }
                        }
                        Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: presetCard.modelData.detail; color: Style.muted; font.pixelSize: 12; wrapMode: Text.Wrap }
                        Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: presetCard.modelData.command; color: Style.faint; font.family: Style.mono; font.pixelSize: 11; elide: Text.ElideRight }
                    }
                    MouseArea {
                        id: presetMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: presetCard.usable
                        cursorShape: Qt.PointingHandCursor
                        onClicked: scanner.runPreset(presetCard.modelData.id, view.target)
                    }
                }
            }
        }
            }
        }

        // The new-device watch's verdict.
        Rectangle {
            Layout.fillWidth: true
            visible: scanner.lastPreset === "watch" && !scanner.running && scanner.watch.recorded !== undefined
            implicitHeight: watchCol.implicitHeight + 24
            radius: 8
            readonly property bool changedNet: (scanner.watch.added || []).length + (scanner.watch.gone || []).length > 0
            color: changedNet ? Qt.rgba(Style.warn.r, Style.warn.g, Style.warn.b, 0.08) : Qt.rgba(Style.good.r, Style.good.g, Style.good.b, 0.08)
            border.color: changedNet ? Qt.rgba(Style.warn.r, Style.warn.g, Style.warn.b, 0.4) : Qt.rgba(Style.good.r, Style.good.g, Style.good.b, 0.4)
            ColumnLayout {
                id: watchCol
                x: 14; y: 12
                width: parent.width - 28
                spacing: 6
                Text {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    color: parent.parent.changedNet ? Style.warn : Style.good
                    text: scanner.watch.justRecorded ? "Baseline recorded: " + scanner.watch.baselineCount + " devices. Run the watch again later to see what changed."
                          : parent.parent.changedNet ? (scanner.watch.added || []).length + " new, " + (scanner.watch.gone || []).length + " gone since " + String(scanner.watch.baselineAt || "").replace("T", " ")
                          : "No new devices since " + String(scanner.watch.baselineAt || "").replace("T", " ")
                }
                Repeater {
                    model: (scanner.watch.added || []).map(d => ({ sign: "+", d: d })).concat((scanner.watch.gone || []).map(d => ({ sign: "−", d: d })))
                    delegate: Text {
                        required property var modelData
                        textFormat: Text.PlainText
                        text: modelData.sign + "  " + modelData.d.address + (modelData.d.name ? "  " + modelData.d.name : "") + (modelData.d.vendor ? "  (" + modelData.d.vendor + ")" : "")
                        color: modelData.sign === "+" ? Style.warn : Style.muted
                        font.family: Style.mono
                        font.pixelSize: 12
                    }
                }
                ActionButton {
                    visible: parent.parent.changedNet
                    text: "Accept these devices as the new baseline"
                    onClicked: scanner.acceptBaseline()
                }
            }
        }

        // Progress and errors.
        ColumnLayout {
            Layout.fillWidth: true
            visible: scanner.running || scanner.error !== "" || scanner.phase !== ""
            spacing: 6
            RowLayout {
                Layout.fillWidth: true
                Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: scanner.error || scanner.phase; color: scanner.error ? Style.bad : Style.muted; font.pixelSize: 13; wrapMode: Text.Wrap }
                Text { textFormat: Text.PlainText; visible: scanner.running && scanner.progress > 0; text: Math.round(scanner.progress * 100) + "%"; color: Style.muted; font.pixelSize: 12; font.family: Style.mono }
            }
            ProgressBar {
                Layout.fillWidth: true
                visible: scanner.running
                value: scanner.progress
                indeterminate: scanner.progress === 0
            }
        }

        SectionTitle {
            visible: scanner.hosts.length > 0
            text: scanner.lastTarget === "this computer"
                  ? scanner.hosts.length + " address" + (scanner.hosts.length === 1 ? "" : "es") + " of this computer, including container bridges"
                  : scanner.hosts.length + " device" + (scanner.hosts.length === 1 ? "" : "s") + " on " + scanner.lastTarget
        }
        Repeater {
            model: scanner.hosts
            delegate: Rectangle {
                id: hostCard
                required property var modelData
                Layout.fillWidth: true
                implicitHeight: hostCol.implicitHeight + 24
                radius: 8
                color: Style.surface
                border.color: modelData.worst === "critical" || modelData.worst === "high" ? Qt.rgba(Style.bad.r, Style.bad.g, Style.bad.b, 0.5) : Style.border
                ColumnLayout {
                    id: hostCol
                    x: 14; y: 12
                    width: parent.width - 28
                    spacing: 8
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Text { textFormat: Text.PlainText; text: hostCard.modelData.address; color: Style.text; font.family: Style.mono; font.pixelSize: 15; font.weight: Font.DemiBold }
                        Text { textFormat: Text.PlainText; text: hostCard.modelData.name; color: Style.muted; font.pixelSize: 13 }
                        Text { visible: !!hostCard.modelData.vendor; textFormat: Text.PlainText; text: hostCard.modelData.vendor || ""; color: Style.faint; font.pixelSize: 12 }
                        Badge { visible: hostCard.modelData.self; text: "this computer"; tint: theme.accent }
                        Item { Layout.fillWidth: true }
                        Text {
                            textFormat: Text.PlainText
                            text: hostCard.modelData.ports.length === 0 ? "no open ports found" : hostCard.modelData.ports.length + " open"
                            color: Style.muted
                            font.pixelSize: 12
                        }
                    }
                    Repeater {
                        model: hostCard.modelData.ports
                        delegate: RowLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: 10
                            Rectangle { implicitWidth: 7; implicitHeight: 7; radius: 4; color: Style.severityColor(modelData.exposure) }
                            Text { textFormat: Text.PlainText; Layout.preferredWidth: 70; text: modelData.port + "/" + modelData.proto; color: Style.text; font.family: Style.mono; font.pixelSize: 12 }
                            Text { textFormat: Text.PlainText; Layout.preferredWidth: 200; text: modelData.label; color: Style.text; font.pixelSize: 12; elide: Text.ElideRight }
                            Text {
                                textFormat: Text.PlainText
                                Layout.fillWidth: true
                                text: modelData.product || modelData.banner
                                color: Style.faint
                                font.family: Style.mono
                                font.pixelSize: 11
                                elide: Text.ElideRight
                            }
                            Badge { visible: modelData.plaintext; text: "unencrypted"; tint: Style.bad }
                            Badge { text: modelData.exposure; tint: Style.severityColor(modelData.exposure) }
                        }
                    }
                    // What nmap's scripts said, port by port and about the host.
                    Repeater {
                        model: hostCard.modelData.ports.reduce((all, p) => all.concat((p.scripts || []).map(s => ({ where: p.port + "/" + p.proto, id: s.id, output: s.output }))),
                                                               (hostCard.modelData.scripts || []).map(s => ({ where: "host", id: s.id, output: s.output })))
                        delegate: Text {
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.leftMargin: 17
                            textFormat: Text.PlainText
                            text: modelData.where + "  " + modelData.id + ":  " + modelData.output.replace(/\n\s*/g, " · ")
                            color: Style.muted
                            font.family: Style.mono
                            font.pixelSize: 11
                            wrapMode: Text.WrapAnywhere
                            maximumLineCount: 4
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }
    }
}
