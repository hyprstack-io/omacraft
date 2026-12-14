import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// Build firewall rules once and get them for ufw, firewalld, nftables and
// iptables; or DNS resolver settings for systemd-resolved or dnsmasq.
Flickable {
    id: view
    clip: true
    contentWidth: width
    contentHeight: body.implicitHeight + 40
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}

    property string mode: "firewall"   // firewall, dns
    property var rules: [{ action: "deny", direction: "in", proto: "tcp", ports: "", source: "", iface: "", comment: "" }]
    property var output: ({})
    property string shownTool: ""

    // From a checklist entry or the open-ports view.
    function prefill(spec) {
        mode = spec.dns ? "dns" : "firewall"
        if (!spec.dns)
            rules = [{ action: "deny", direction: "in", proto: spec.proto || "tcp", ports: String(spec.port || ""),
                       source: "", iface: "", comment: "block " + (spec.proto || "tcp") + " " + (spec.port || "") }]
        output = {}
        contentY = 0
    }
    // Edits change the rule in place: reassigning the list would rebuild
    // every row and take the cursor out of the field being typed in.
    function setRule(i, key, value) {
        rules[i][key] = value
    }
    function generate() {
        output = mode === "firewall" ? network.generateFirewall(rules) : network.generateDns(dns)
        // Show the firewall that's in charge first.
        const files = output.files || []
        const mine = files.find(f => f.tool === network.firewall.manager)
        shownTool = mine ? mine.tool : files.length ? files[0].tool : ""
    }

    property var dns: ({ resolver: "systemd-resolved", upstream: "quad9", custom: "", dnssec: true, dnsOverTls: true,
                         disableLlmnr: true, disableMdns: false, rebindProtection: true })
    function setDns(key, value) {
        const copy = Object.assign({}, dns)
        copy[key] = value
        dns = copy
    }

    ColumnLayout {
        id: body
        x: 20; y: 16
        width: view.width - 40
        spacing: 12

        RowLayout {
            spacing: 6
            Text { textFormat: Text.PlainText; text: "Rule builder"; color: Style.text; font.pixelSize: 20; font.weight: Font.DemiBold; Layout.rightMargin: 12 }
            Repeater {
                model: [{ id: "firewall", label: "Firewall rules" }, { id: "dns", label: "DNS && DNSSEC" }]
                delegate: TabButton {
                    required property var modelData
                    text: modelData.label
                    checked: view.mode === modelData.id
                    checkable: false
                    width: implicitWidth
                    onClicked: { view.mode = modelData.id; view.output = {} }
                }
            }
        }
        Prose {
            Layout.fillWidth: true
            color: Style.muted
            font.pixelSize: 13
            text: view.mode === "firewall"
                  ? "Describe each rule once and REKTify writes it for every firewall: commands for ufw and firewalld, a drop-in file for nftables, and iptables commands. Nothing is applied for you. Copy what you need, or save it as a file, and run it after reading it. Use the one that's in charge (see Firewall)."
                  : "Settings that make DNS lookups private and verified: DNS over TLS to a resolver you choose, DNSSEC validation, and no LLMNR answers from other machines. Pick the resolver this computer uses (Omarchy uses systemd-resolved)."
        }

        // Firewall rules.
        Repeater {
            model: view.mode === "firewall" ? view.rules : []
            delegate: Rectangle {
                id: ruleCard
                required property var modelData
                required property int index
                Layout.fillWidth: true
                implicitHeight: ruleGrid.implicitHeight + 24
                radius: 8
                color: Style.surface
                border.color: Style.border
                GridLayout {
                    id: ruleGrid
                    x: 12; y: 12
                    width: parent.width - 24
                    columns: 8
                    columnSpacing: 8
                    rowSpacing: 6
                    Repeater {
                        model: ["Action", "Direction", "Protocol", "Ports", "Remote address", "Interface", "Comment", ""]
                        delegate: Text { required property string modelData; textFormat: Text.PlainText; text: modelData; color: Style.faint; font.pixelSize: 11 }
                    }
                    ComboBox {
                        model: ["allow", "deny", "reject", "limit"]
                        currentIndex: Math.max(0, model.indexOf(ruleCard.modelData.action))
                        onActivated: view.setRule(ruleCard.index, "action", currentText)
                        Layout.preferredWidth: 100
                    }
                    ComboBox {
                        model: ["in", "out"]
                        currentIndex: Math.max(0, model.indexOf(ruleCard.modelData.direction))
                        onActivated: view.setRule(ruleCard.index, "direction", currentText)
                        Layout.preferredWidth: 80
                    }
                    ComboBox {
                        model: ["tcp", "udp", "any"]
                        currentIndex: Math.max(0, model.indexOf(ruleCard.modelData.proto))
                        onActivated: view.setRule(ruleCard.index, "proto", currentText)
                        Layout.preferredWidth: 80
                    }
                    TextField {
                        text: ruleCard.modelData.ports
                        placeholderText: "22 or 80,443"
                        font.family: Style.mono
                        Layout.preferredWidth: 120
                        onTextEdited: view.setRule(ruleCard.index, "ports", text)
                    }
                    TextField {
                        text: ruleCard.modelData.source
                        placeholderText: "anywhere, or 192.168.1.0/24"
                        font.family: Style.mono
                        Layout.fillWidth: true
                        onTextEdited: view.setRule(ruleCard.index, "source", text)
                    }
                    ComboBox {
                        model: [""].concat(network.captureInterfaces.filter(i => i !== "any"))
                        displayText: currentText === "" ? "any" : currentText
                        currentIndex: Math.max(0, model.indexOf(ruleCard.modelData.iface))
                        onActivated: view.setRule(ruleCard.index, "iface", currentText)
                        Layout.preferredWidth: 130
                    }
                    TextField {
                        text: ruleCard.modelData.comment
                        placeholderText: "why"
                        Layout.preferredWidth: 160
                        onTextEdited: view.setRule(ruleCard.index, "comment", text)
                    }
                    ActionButton {
                        text: "Remove"
                        enabled: view.rules.length > 1
                        onClicked: { const c = view.rules.slice(); c.splice(ruleCard.index, 1); view.rules = c }
                    }
                }
            }
        }
        RowLayout {
            visible: view.mode === "firewall"
            spacing: 8
            ActionButton {
                text: "Add a rule"
                onClicked: view.rules = view.rules.concat([{ action: "allow", direction: "in", proto: "tcp", ports: "", source: "", iface: "", comment: "" }])
            }
            Text { textFormat: Text.PlainText; text: "Presets:"; color: Style.faint; font.pixelSize: 12; Layout.leftMargin: 8 }
            Repeater {
                model: [
                    { label: "SSH from my network only", rules: [{ action: "allow", direction: "in", proto: "tcp", ports: "22", source: scanner.localNetworks[0] || "192.168.1.0/24", iface: "", comment: "ssh from lan" },
                                                              { action: "deny", direction: "in", proto: "tcp", ports: "22", source: "", iface: "", comment: "ssh from elsewhere" }] },
                    { label: "Rate-limit SSH", rules: [{ action: "limit", direction: "in", proto: "tcp", ports: "22", source: "", iface: "", comment: "slow down guessing" }] },
                    { label: "Block outgoing SMTP", rules: [{ action: "reject", direction: "out", proto: "tcp", ports: "25", source: "", iface: "", comment: "no direct mail" }] },
                    { label: "Block databases from the network", rules: [{ action: "deny", direction: "in", proto: "tcp", ports: "3306,5432,6379,9200,27017", source: "", iface: "", comment: "databases" }] }
                ]
                delegate: ActionButton {
                    required property var modelData
                    text: modelData.label
                    onClicked: { view.rules = modelData.rules; view.output = {} }
                }
            }
        }

        // DNS options.
        Rectangle {
            visible: view.mode === "dns"
            Layout.fillWidth: true
            implicitHeight: dnsGrid.implicitHeight + 28
            radius: 8
            color: Style.surface
            border.color: Style.border
            GridLayout {
                id: dnsGrid
                x: 14; y: 14
                width: parent.width - 28
                columns: 2
                columnSpacing: 16
                rowSpacing: 8
                Text { textFormat: Text.PlainText; text: "Resolver"; color: Style.muted; font.pixelSize: 13 }
                RowLayout {
                    RadioButton { text: "systemd-resolved"; checked: view.dns.resolver === "systemd-resolved"; onClicked: view.setDns("resolver", "systemd-resolved") }
                    RadioButton { text: "dnsmasq"; checked: view.dns.resolver === "dnsmasq"; onClicked: view.setDns("resolver", "dnsmasq") }
                }
                Text { textFormat: Text.PlainText; text: "Upstream"; color: Style.muted; font.pixelSize: 13 }
                RowLayout {
                    ComboBox {
                        Layout.preferredWidth: 260
                        textRole: "label"
                        valueRole: "id"
                        model: [{ id: "quad9", label: "Quad9 (blocks malware domains)" }, { id: "cloudflare", label: "Cloudflare" },
                                { id: "mullvad", label: "Mullvad (no logs)" }, { id: "custom", label: "My own servers…" }]
                        onActivated: view.setDns("upstream", currentValue)
                    }
                    TextField {
                        visible: view.dns.upstream === "custom"
                        Layout.preferredWidth: 320
                        placeholderText: "9.9.9.9#dns.quad9.net 149.112.112.112#dns.quad9.net"
                        font.family: Style.mono
                        onTextEdited: view.setDns("custom", text)
                    }
                }
                Text { textFormat: Text.PlainText; text: "Protection"; color: Style.muted; font.pixelSize: 13 }
                Flow {
                    Layout.fillWidth: true
                    spacing: 4
                    CheckBox { text: "DNSSEC validation"; checked: view.dns.dnssec; onToggled: view.setDns("dnssec", checked) }
                    CheckBox { text: "DNS over TLS"; checked: view.dns.dnsOverTls; onToggled: view.setDns("dnsOverTls", checked) }
                    CheckBox { text: "Turn off LLMNR"; checked: view.dns.disableLlmnr; onToggled: view.setDns("disableLlmnr", checked) }
                    CheckBox { text: "Turn off mDNS"; checked: view.dns.disableMdns; onToggled: view.setDns("disableMdns", checked) }
                    CheckBox { visible: view.dns.resolver === "dnsmasq"; text: "DNS rebinding protection"; checked: view.dns.rebindProtection; onToggled: view.setDns("rebindProtection", checked) }
                }
            }
        }

        RowLayout {
            spacing: 10
            ActionButton { primary: true; text: "Generate"; onClicked: view.generate() }
            Text {
                textFormat: Text.PlainText
                visible: !!view.output.error
                text: view.output.error || ""
                color: Style.bad
                font.pixelSize: 13
            }
        }

        // Output, one tool at a time.
        RowLayout {
            visible: (view.output.files || []).length > 0
            spacing: 6
            Repeater {
                model: view.output.files || []
                delegate: TabButton {
                    required property var modelData
                    text: modelData.title + (network.firewall.manager === modelData.tool ? "  ·  in charge" : "")
                    checked: view.shownTool === modelData.tool
                    checkable: false
                    width: implicitWidth
                    onClicked: view.shownTool = modelData.tool
                }
            }
        }
        Repeater {
            model: (view.output.files || []).filter(f => f.tool === view.shownTool)
            delegate: CodeBlock {
                required property var modelData
                Layout.fillWidth: true
                file: modelData
            }
        }
    }
}
