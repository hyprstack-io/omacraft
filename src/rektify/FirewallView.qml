import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// The firewall as it is: which manager is in charge, default policies, what
// is let in and what is blocked, every rule, and the DNS resolver's settings.
Flickable {
    id: view
    signal generateRequested()
    signal dnsRequested()

    clip: true
    contentWidth: width
    contentHeight: body.implicitHeight + 40
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}

    readonly property var fw: network.firewall
    property string rawShown: ""

    ColumnLayout {
        id: body
        x: 20; y: 16
        width: view.width - 40
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text { textFormat: Text.PlainText; text: "Firewall audit"; color: Style.text; font.pixelSize: 20; font.weight: Font.DemiBold }
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: view.fw.collected ? "Read " + view.fw.when + " from nft, iptables, ufw, firewalld and systemd-resolved."
                                            : "Reads the live rules from nftables, iptables, ufw and firewalld, and the DNS resolver's settings. Needs administrator rights; nothing is changed."
                    color: Style.muted
                    font.pixelSize: 13
                    wrapMode: Text.Wrap
                }
            }
            ActionButton { primary: true; text: view.fw.collected ? "Audit again (admin)" : "Audit firewall (admin)"; enabled: !backend.busy; onClicked: network.auditFirewall() }
            ActionButton { text: "Make rules…"; onClicked: view.generateRequested() }
        }

        // Summary cards.
        GridLayout {
            Layout.fillWidth: true
            visible: view.fw.collected
            columns: Math.max(2, Math.floor(body.width / 260))
            columnSpacing: 10
            rowSpacing: 10

            Repeater {
                model: {
                    const f = view.fw
                    const ufw = f.ufw || {}
                    const cards = []
                    const manager = f.manager || ""
                    cards.push({ title: "In charge", value: manager || "Nothing", tint: manager ? Style.good : Style.bad,
                                 note: Object.keys(f.services || {}).filter(k => ["ufw", "firewalld", "nftables", "iptables", "ip6tables"].includes(k) && f.services[k] === "active").map(k => k + " active").join(" · ") || "no firewall service active" })
                    if (manager === "ufw")
                        cards.push({ title: "Default policy", value: "in: " + ufw.defaultIn + " · out: " + ufw.defaultOut,
                                     tint: ufw.defaultIn === "allow" ? Style.bad : Style.good, note: "routed: " + (ufw.defaultRouted || "?") + " · logging " + ufw.logging })
                    const inputs = (f.chains || []).filter(c => c.hook === "input")
                    cards.push({ title: "Input chains", value: inputs.length ? inputs.map(c => (c.policy || "accept")).join(" · ") : "none",
                                 tint: inputs.some(c => (c.policy || "").toLowerCase() === "drop") ? Style.good : Style.warn,
                                 note: inputs.map(c => c.backend + " " + c.family + " " + c.table + "/" + c.name + " (" + c.rules + " rules)").join("\n") })
                    cards.push({ title: "Let in", value: (f.allowed || []).length + " rule" + ((f.allowed || []).length === 1 ? "" : "s"),
                                 tint: Style.text, note: "blocked explicitly: " + (f.blocked || []).length })
                    const d = f.dns || {}
                    cards.push({ title: "DNS", value: "DNSSEC " + (d.dnssec || "?") + " · " + (d.dnsOverTls ? "encrypted (DoT)" : "unencrypted"),
                                 tint: d.dnsOverTls && (d.dnssec || "").startsWith("yes") ? Style.good : Style.warn,
                                 note: (d.mode ? "resolv.conf: " + d.mode + " · " : "") + (d.llmnr ? "LLMNR on · " : "") + (d.dnsmasq ? "dnsmasq running" : "") })
                    return cards
                }
                delegate: Rectangle {
                    required property var modelData
                    Layout.fillWidth: true
                    implicitHeight: cardCol.implicitHeight + 22
                    radius: 8
                    color: Style.surface
                    border.color: Style.border
                    Rectangle { x: 10; width: parent.width - 20; height: 2; color: modelData.tint; opacity: 0.7 }
                    ColumnLayout {
                        id: cardCol
                        x: 12; y: 12
                        width: parent.width - 24
                        spacing: 3
                        Text { textFormat: Text.PlainText; text: modelData.title; color: Style.muted; font.pixelSize: 11 }
                        Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: modelData.value; color: modelData.tint; font.pixelSize: 16; font.weight: Font.DemiBold; wrapMode: Text.Wrap }
                        Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: modelData.note; color: Style.faint; font.pixelSize: 11; wrapMode: Text.Wrap }
                    }
                }
            }
        }

        // Let in / blocked.
        RowLayout {
            Layout.fillWidth: true
            visible: view.fw.collected
            spacing: 10
            Repeater {
                model: [
                    { title: "Allowed in", rows: view.fw.allowed || [], tint: Style.warn, empty: "Nothing is let in explicitly." },
                    { title: "Blocked explicitly", rows: view.fw.blocked || [], tint: Style.good, empty: "No explicit blocks; the default policy handles the rest." }
                ]
                delegate: Rectangle {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    implicitHeight: listCol.implicitHeight + 22
                    radius: 8
                    color: Style.surface
                    border.color: Style.border
                    ColumnLayout {
                        id: listCol
                        x: 12; y: 10
                        width: parent.width - 24
                        spacing: 4
                        SectionTitle { text: modelData.title + " · " + modelData.rows.length }
                        Text { visible: modelData.rows.length === 0; textFormat: Text.PlainText; text: modelData.empty; color: Style.muted; font.pixelSize: 12 }
                        Repeater {
                            model: modelData.rows
                            delegate: RowLayout {
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: 8
                                Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: modelData.what; color: Style.text; font.family: Style.mono; font.pixelSize: 12; elide: Text.ElideRight }
                                Text { textFormat: Text.PlainText; text: "from " + modelData.from; color: modelData.from === "anywhere" ? Style.warn : Style.muted; font.pixelSize: 12 }
                                Text { textFormat: Text.PlainText; text: modelData.how; color: Style.faint; font.pixelSize: 11 }
                            }
                        }
                    }
                }
            }
        }

        // Every rule.
        SectionTitle { visible: view.fw.collected; text: "Every rule · " + network.firewallRules.length }
        Rectangle {
            Layout.fillWidth: true
            visible: view.fw.collected
            implicitHeight: Math.min(rulesList.contentHeight + 12, 480)
            radius: 8
            color: Style.surface
            border.color: Style.border
            ListView {
                id: rulesList
                anchors.fill: parent
                anchors.margins: 6
                clip: true
                model: network.firewallRules
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                delegate: RowLayout {
                    required property var modelData
                    width: rulesList.width - 12
                    x: 6
                    height: 22
                    spacing: 8
                    Text { textFormat: Text.PlainText; Layout.preferredWidth: 70; text: modelData.backend; color: theme.accent; font.pixelSize: 11 }
                    Badge {
                        Layout.preferredWidth: 62
                        text: modelData.action
                        tint: modelData.action === "accept" || modelData.action === "limit" ? Style.warn
                            : modelData.action === "drop" || modelData.action === "reject" ? Style.good : Style.muted
                    }
                    Text { textFormat: Text.PlainText; Layout.preferredWidth: 170; text: (modelData.table ? modelData.table + "/" : "") + (modelData.chain || modelData.direction); color: Style.muted; font.family: Style.mono; font.pixelSize: 11; elide: Text.ElideRight }
                    Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: modelData.text; color: Style.text; font.family: Style.mono; font.pixelSize: 11; elide: Text.ElideRight }
                    Text { textFormat: Text.PlainText; text: modelData.comment; color: Style.faint; font.pixelSize: 11; elide: Text.ElideRight; Layout.maximumWidth: 180 }
                }
            }
        }

        // Raw output, per tool.
        RowLayout {
            Layout.fillWidth: true
            visible: view.fw.collected
            spacing: 6
            Text { textFormat: Text.PlainText; text: "As the tools print it:"; color: Style.muted; font.pixelSize: 12 }
            Repeater {
                model: Object.keys(view.fw.raw || {}).sort()
                delegate: ActionButton {
                    required property string modelData
                    text: modelData
                    primary: view.rawShown === modelData
                    onClicked: view.rawShown = view.rawShown === modelData ? "" : modelData
                }
            }
            Item { Layout.fillWidth: true }
            ActionButton { text: "Generate DNS settings…"; onClicked: view.dnsRequested() }
        }
        CodeBlock {
            Layout.fillWidth: true
            visible: view.rawShown !== ""
            file: ({ title: view.rawShown, tool: view.rawShown, path: "", apply: "", content: (view.fw.raw || {})[view.rawShown] || "" })
        }
    }
}
