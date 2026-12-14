import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// Live traffic: throughput per interface, what TCP/UDP/ICMP are doing, the
// connections open right now, and packet captures through tcpdump.
Flickable {
    id: view
    clip: true
    contentWidth: width
    contentHeight: body.implicitHeight + 40
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}

    readonly property var presets: [
        { id: "all", label: "Everything" }, { id: "tcp", label: "TCP" }, { id: "udp", label: "UDP" },
        { id: "dns", label: "DNS (53, 5353, 853)" }, { id: "http", label: "HTTP (80, 8080)" },
        { id: "tls", label: "TLS / QUIC (443)" }, { id: "ftp", label: "FTP (20, 21)" },
        { id: "icmp", label: "ICMP / ping" }, { id: "arp", label: "ARP" }, { id: "plaintext", label: "Unencrypted only" }
    ]

    ColumnLayout {
        id: body
        x: 20; y: 16
        width: view.width - 40
        spacing: 14

        // Throughput per interface.
        Flow {
            Layout.fillWidth: true
            spacing: 10
            Repeater {
                model: network.interfaces
                delegate: Rectangle {
                    required property var modelData
                    width: 250; height: 104
                    radius: 8
                    color: Style.surface
                    border.color: Style.border
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 4
                        RowLayout {
                            Layout.fillWidth: true
                            Text { textFormat: Text.PlainText; text: modelData.name; color: Style.text; font.pixelSize: 13; font.weight: Font.DemiBold; font.family: Style.mono }
                            Item { Layout.fillWidth: true }
                            Text { textFormat: Text.PlainText; text: "↓ " + Style.rate(modelData.rx); color: theme.accent; font.pixelSize: 12; font.family: Style.mono }
                            Text { textFormat: Text.PlainText; text: "↑ " + Style.rate(modelData.tx); color: "#8ec07c"; font.pixelSize: 12; font.family: Style.mono }
                        }
                        Sparkline {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            series: [modelData.rxHistory, modelData.txHistory]
                        }
                        Text {
                            textFormat: Text.PlainText
                            text: "since boot: ↓ " + Style.bytes(modelData.rxTotal) + "  ↑ " + Style.bytes(modelData.txTotal)
                            color: Style.faint
                            font.pixelSize: 11
                        }
                    }
                }
            }
        }

        // Protocol counters.
        GridLayout {
            Layout.fillWidth: true
            columns: Math.max(2, Math.floor(body.width / 180))
            columnSpacing: 10
            rowSpacing: 10
            Repeater {
                model: [
                    { label: "TCP segments in / out", value: Style.perSecond(network.counters.tcpIn) + " / " + Style.perSecond(network.counters.tcpOut), unit: "per second" },
                    { label: "UDP datagrams in / out", value: Style.perSecond(network.counters.udpIn) + " / " + Style.perSecond(network.counters.udpOut), unit: "per second" },
                    { label: "New TCP connections", value: Style.perSecond(network.counters.opens), unit: "per second" },
                    { label: "TCP connections open", value: String(network.counters.established || 0), unit: "right now" },
                    { label: "Retransmitted segments", value: Style.perSecond(network.counters.retransmits), unit: "per second", warn: (network.counters.retransmits || 0) > 20 },
                    { label: "Refused / failed opens", value: Style.perSecond(network.counters.failedOpens), unit: "per second", warn: (network.counters.failedOpens || 0) > 5 },
                    { label: "UDP to closed ports", value: Style.perSecond(network.counters.udpNoPorts), unit: "per second", warn: (network.counters.udpNoPorts || 0) > 20 },
                    { label: "ICMP in / out", value: Style.perSecond(network.counters.icmpIn) + " / " + Style.perSecond(network.counters.icmpOut), unit: "per second" }
                ]
                delegate: Rectangle {
                    required property var modelData
                    Layout.fillWidth: true
                    implicitHeight: 70
                    radius: 8
                    color: Style.surface
                    border.color: modelData.warn ? Qt.rgba(Style.warn.r, Style.warn.g, Style.warn.b, 0.6) : Style.border
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 2
                        Text { textFormat: Text.PlainText; text: modelData.label; color: Style.muted; font.pixelSize: 11 }
                        Text { textFormat: Text.PlainText; text: modelData.value; color: modelData.warn ? Style.warn : Style.text; font.pixelSize: 18; font.weight: Font.DemiBold; font.family: Style.mono }
                        Text { textFormat: Text.PlainText; text: modelData.unit; color: Style.faint; font.pixelSize: 10 }
                    }
                }
            }
        }

        // Connections.
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 6
            SectionTitle { text: "Open connections · " + network.connections.length }
            Item { Layout.fillWidth: true }
            Text {
                textFormat: Text.PlainText
                visible: !network.socketsComplete
                text: "Other users' processes show as ?"
                color: Style.faint
                font.pixelSize: 12
            }
            ActionButton { text: "Show every process (admin)"; enabled: !backend.busy; onClicked: network.listAllListeners() }
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: connCol.implicitHeight + 12
            radius: 8
            color: Style.surface
            border.color: Style.border
            Column {
                id: connCol
                x: 12; y: 6
                width: parent.width - 24
                Text {
                    visible: network.connections.length === 0
                    textFormat: Text.PlainText
                    text: "No connections leave this computer right now."
                    color: Style.muted
                    font.pixelSize: 13
                    topPadding: 8; bottomPadding: 8
                }
                Repeater {
                    model: network.connections.slice(0, 60)
                    delegate: RowLayout {
                        required property var modelData
                        width: connCol.width
                        height: 26
                        spacing: 10
                        Text { textFormat: Text.PlainText; Layout.preferredWidth: 150; text: modelData.process || "?"; color: Style.text; font.pixelSize: 12; elide: Text.ElideRight }
                        Text { textFormat: Text.PlainText; Layout.preferredWidth: 36; text: modelData.proto.toUpperCase(); color: Style.faint; font.pixelSize: 11; font.family: Style.mono }
                        Text { textFormat: Text.PlainText; Layout.preferredWidth: 22; text: modelData.inbound ? "←" : "→"; color: Style.faint; font.pixelSize: 12 }
                        Text {
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            text: (modelData.remote.indexOf(":") >= 0 ? "[" + modelData.remote + "]" : modelData.remote) + ":" + modelData.remotePort
                            color: Style.text
                            font.family: Style.mono
                            font.pixelSize: 12
                            elide: Text.ElideMiddle
                        }
                        Badge { visible: !!modelData.service; text: modelData.service; tint: modelData.plaintext ? Style.bad : Style.muted }
                        Badge { visible: modelData.plaintext; text: "unencrypted"; tint: Style.bad; filled: true }
                        Badge { visible: modelData.private; text: "local network"; tint: Style.good }
                    }
                }
            }
        }

        // Packet capture.
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 10
            SectionTitle { text: "Packet capture" }
            Item { Layout.fillWidth: true }
            Text {
                textFormat: Text.PlainText
                text: network.packets.total > 0 ? network.packets.count + " shown of " + network.packets.total + " packets" : ""
                color: Style.muted
                font.pixelSize: 12
            }
        }
        Prose {
            Layout.fillWidth: true
            color: Style.muted
            font.pixelSize: 13
            text: "Records a summary of every packet this computer sends and receives on one interface, like Wireshark's packet list: who talked to whom, over what, and how much. Only headers are kept, the card stays out of promiscuous mode, and the capture stops on its own. It needs administrator rights and tcpdump."
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            ComboBox { id: ifaceBox; model: network.captureInterfaces; Layout.preferredWidth: 160 }
            ComboBox { id: presetBox; model: view.presets; textRole: "label"; valueRole: "id"; Layout.preferredWidth: 210 }
            ComboBox {
                id: secsBox
                model: [10, 30, 60, 120]
                displayText: currentValue + " seconds"
                currentIndex: 1
                Layout.preferredWidth: 140
            }
            ActionButton {
                visible: !!network.tools.tcpdump
                primary: true
                text: network.capturing ? "Capturing…" : "Capture (admin)"
                enabled: !backend.busy
                onClicked: network.capture(ifaceBox.currentText, presetBox.currentValue, secsBox.currentValue)
            }
            ActionButton {
                visible: !network.tools.tcpdump
                primary: true
                text: "Install tcpdump (admin)"
                enabled: !backend.busy
                onClicked: backend.installTool("tcpdump")
            }
            ActionButton { text: "Clear"; enabled: network.packets.total > 0 && !network.capturing; onClicked: network.clearPackets() }
            Item { Layout.fillWidth: true }
        }

        // Protocol filter chips with counts.
        Flow {
            Layout.fillWidth: true
            spacing: 6
            visible: network.packets.total > 0
            Repeater {
                model: {
                    const counts = network.protocolCounts
                    const list = [{ id: "", label: "All", count: network.packets.total }]
                    if (counts.plaintext > 0)
                        list.push({ id: "plaintext", label: "Unencrypted", count: counts.plaintext })
                    for (const k in counts)
                        if (k !== "plaintext")
                            list.push({ id: k, label: k, count: counts[k] })
                    return list.sort((a, b) => (a.id === "" ? -1 : b.id === "" ? 1 : b.count - a.count))
                }
                delegate: Rectangle {
                    required property var modelData
                    readonly property bool on: network.packets.filter === modelData.id
                    readonly property color tint: modelData.id === "plaintext" ? Style.bad : modelData.id === "" ? Style.text : Style.protoColor(modelData.id)
                    implicitWidth: chipText.implicitWidth + 20
                    implicitHeight: 26
                    radius: 13
                    color: on ? Qt.rgba(tint.r, tint.g, tint.b, 0.18) : "transparent"
                    border.color: on ? tint : Style.border
                    Text {
                        id: chipText
                        textFormat: Text.PlainText
                        anchors.centerIn: parent
                        text: modelData.label + "  " + modelData.count
                        color: parent.on ? parent.tint : Style.muted
                        font.pixelSize: 12
                    }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: network.packets.filter = modelData.id }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 440
            radius: 8
            color: Style.surface
            border.color: Style.border
            visible: network.packets.total > 0 || network.capturing

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 1
                spacing: 0
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 12
                    Layout.rightMargin: 12
                    implicitHeight: 30
                    spacing: 10
                    Repeater {
                        model: [{ t: "Time", w: 70 }, { t: "Protocol", w: 76 }, { t: "Source", w: 210 }, { t: "Destination", w: 210 }, { t: "Bytes", w: 50 }, { t: "Info", w: -1 }]
                        delegate: Text {
                            required property var modelData
                            textFormat: Text.PlainText
                            Layout.preferredWidth: modelData.w > 0 ? modelData.w : -1
                            Layout.fillWidth: modelData.w < 0
                            text: modelData.t
                            color: Style.muted
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                        }
                    }
                }
                Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Style.border }
                ListView {
                    id: packets
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: network.packets
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}
                    // Follow new packets while the capture runs.
                    onCountChanged: if (network.capturing) positionViewAtEnd()
                    delegate: Rectangle {
                        required property int index
                        required property string time
                        required property string proto
                        required property string src
                        required property string dst
                        required property int length
                        required property string info
                        required property bool plaintext
                        width: packets.width
                        height: 22
                        color: plaintext ? Qt.rgba(Style.bad.r, Style.bad.g, Style.bad.b, 0.07) : index % 2 ? Qt.rgba(1, 1, 1, 0.015) : "transparent"
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            spacing: 10
                            Text { textFormat: Text.PlainText; Layout.preferredWidth: 70; text: time; color: Style.faint; font.family: Style.mono; font.pixelSize: 11 }
                            Text { textFormat: Text.PlainText; Layout.preferredWidth: 76; text: proto; color: Style.protoColor(proto); font.family: Style.mono; font.pixelSize: 11; font.weight: Font.DemiBold }
                            Text { textFormat: Text.PlainText; Layout.preferredWidth: 210; text: src; color: Style.text; font.family: Style.mono; font.pixelSize: 11; elide: Text.ElideMiddle }
                            Text { textFormat: Text.PlainText; Layout.preferredWidth: 210; text: dst; color: Style.text; font.family: Style.mono; font.pixelSize: 11; elide: Text.ElideMiddle }
                            Text { textFormat: Text.PlainText; Layout.preferredWidth: 50; text: length; color: Style.muted; font.family: Style.mono; font.pixelSize: 11; horizontalAlignment: Text.AlignRight }
                            Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: info; color: Style.muted; font.family: Style.mono; font.pixelSize: 11; elide: Text.ElideRight }
                        }
                    }
                    Text {
                        anchors.centerIn: parent
                        visible: packets.count === 0
                        textFormat: Text.PlainText
                        text: network.capturing ? "Waiting for packets…" : "No packets match this filter."
                        color: Style.faint
                        font.pixelSize: 13
                    }
                }
            }
        }
    }
}
