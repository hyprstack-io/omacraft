import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// Network monitoring: OmaCraft's network watch (the sentinel plus Suricata's
// alerts, as notifications) and Suricata itself. When Suricata is missing,
// the Install button sits in the Suricata card, where its switch would be.
Flickable {
    id: view
    clip: true
    contentWidth: width
    contentHeight: body.implicitHeight + 40
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}

    property string pickedIface: ids.iface || ids.defaultIface || (ids.interfaces.length ? ids.interfaces[0] : "")
    property string filter: "all"

    Connections {
        target: backend
        function onOperationFinished(kind, ok) { if (kind.indexOf("task-") === 0) ids.refresh() }
    }

    component Toggle: Rectangle {
        id: toggle
        property bool on: false
        property bool busy: false
        signal toggled(bool value)
        implicitWidth: 46
        implicitHeight: 26
        radius: 13
        opacity: enabled ? 1 : 0.4
        color: on ? theme.accent : Style.raised
        border.color: on ? theme.accent : Style.border
        Rectangle {
            width: 20; height: 20; radius: 10
            y: 3
            x: toggle.on ? toggle.width - width - 3 : 3
            color: toggle.on ? theme.accentForeground : Style.muted
            Behavior on x { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
        }
        MouseArea {
            anchors.fill: parent
            enabled: toggle.enabled && !toggle.busy
            cursorShape: Qt.PointingHandCursor
            onClicked: toggle.toggled(!toggle.on)
        }
        Accessible.role: Accessible.CheckBox
        Accessible.checked: on
    }

    component Card: Rectangle {
        default property alias content: inner.data
        Layout.fillWidth: true
        implicitHeight: inner.implicitHeight + 28
        radius: 8
        color: Style.surface
        border.color: Style.border
        ColumnLayout {
            id: inner
            x: 14; y: 14
            width: parent.width - 28
            spacing: 10
        }
    }

    ColumnLayout {
        id: body
        x: 20; y: 16
        width: view.width - 40
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            Text { textFormat: Text.PlainText; text: "Intrusion detection"; color: Style.text; font.pixelSize: 20; font.weight: Font.DemiBold }
            Item { Layout.fillWidth: true }
            ActionButton { text: "Send a test alert"; onClicked: ids.testAlert() }
        }
        Prose {
            Layout.fillWidth: true
            color: Style.muted
            font.pixelSize: 13
            text: "Two engines watch the network. OmaCraft's own sentinel needs no administrator rights: it notices your router's address being taken over (ARP spoofing), new devices, new ports open to the network, a card switched to promiscuous mode, changed DNS servers, and port scans your firewall drops. Suricata inspects the traffic itself against the Emerging Threats rules. Both report through the network watch, which shows anything at or above the level you choose as an urgent notification."
        }

        Rectangle {
            visible: ids.message !== ""
            Layout.fillWidth: true
            implicitHeight: msg.implicitHeight + 20
            radius: 6
            color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.10)
            border.color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.5)
            Prose { id: msg; x: 12; y: 10; width: parent.width - 24; text: ids.message; color: Style.text; font.pixelSize: 13 }
        }

        // -- The network watch -------------------------------------------
        Card {
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                Toggle { on: ids.watchActive; onToggled: value => ids.setMonitoring(value) }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text { textFormat: Text.PlainText; text: "Network watch"; color: Style.text; font.pixelSize: 15; font.weight: Font.DemiBold }
                    Text {
                        textFormat: Text.PlainText
                        text: ids.watchActive ? "Watching, and starts with your session" : "Off: nothing is watching or alerting"
                        color: ids.watchActive ? Style.good : Style.muted
                        font.pixelSize: 12
                    }
                }
                Text { textFormat: Text.PlainText; text: "Notify me from"; color: Style.muted; font.pixelSize: 13 }
                ComboBox {
                    id: levelBox
                    Layout.preferredWidth: 130
                    textRole: "label"
                    valueRole: "id"
                    model: [ { id: "critical", label: "Critical" }, { id: "high", label: "High" }, { id: "medium", label: "Medium" }, { id: "low", label: "Everything" } ]
                    currentIndex: Math.max(0, ["critical", "high", "medium", "low"].indexOf(ids.settings.notifyLevel))
                    onActivated: ids.setSetting("notifyLevel", currentValue)
                }
            }
            Flow {
                Layout.fillWidth: true
                spacing: 8
                Repeater {
                    model: [
                        { key: "arp", label: "ARP spoofing" },
                        { key: "scans", label: "Port scans" },
                        { key: "listeners", label: "New open ports" },
                        { key: "promisc", label: "Promiscuous cards" },
                        { key: "network", label: "DNS / router changes" },
                        { key: "devices", label: "New devices" }
                    ]
                    delegate: CheckBox {
                        required property var modelData
                        text: modelData.label
                        checked: ids.settings[modelData.key] === true
                        onToggled: ids.setSetting(modelData.key, checked)
                    }
                }
            }
        }

        // -- Suricata -----------------------------------------------------
        Card {
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                Toggle {
                    visible: ids.suricataInstalled
                    enabled: ids.helperReady && !backend.busy && view.pickedIface !== ""
                    busy: backend.busy
                    on: ids.serviceActive
                    onToggled: value => value ? ids.enableSuricata(view.pickedIface) : ids.disableSuricata()
                }
                Rectangle {
                    visible: !ids.suricataInstalled
                    width: 46; height: 26; radius: 13
                    color: Qt.rgba(Style.warn.r, Style.warn.g, Style.warn.b, 0.15)
                    border.color: Style.warn
                    Text { anchors.centerIn: parent; text: "!"; color: Style.warn; font.pixelSize: 14; font.weight: Font.Bold }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text { textFormat: Text.PlainText; text: "Suricata"; color: Style.text; font.pixelSize: 15; font.weight: Font.DemiBold }
                    Text {
                        textFormat: Text.PlainText
                        text: ids.suricataState
                        color: !ids.suricataInstalled ? Style.warn : ids.serviceActive ? Style.good : Style.muted
                        font.pixelSize: 12
                    }
                }
                Text { visible: ids.suricataInstalled; textFormat: Text.PlainText; text: "Interface"; color: Style.muted; font.pixelSize: 13 }
                ComboBox {
                    visible: ids.suricataInstalled
                    enabled: !ids.serviceActive
                    Layout.preferredWidth: 150
                    model: ids.interfaces
                    currentIndex: Math.max(0, ids.interfaces.indexOf(view.pickedIface))
                    onActivated: view.pickedIface = currentText
                }
                ActionButton {
                    visible: !ids.suricataInstalled
                    primary: true
                    enabled: !ids.installing
                    text: ids.installing ? "Installing…" : "Install Suricata"
                    onClicked: ids.installSuricata()
                }
            }
            Prose {
                visible: !ids.suricataInstalled
                Layout.fillWidth: true
                color: Style.muted
                font.pixelSize: 13
                text: ids.aurHelper !== ""
                      ? "Suricata comes from the AUR, so it opens in a terminal with " + ids.aurHelper + " (" + ids.aurHelper + " -S --needed suricata" + "), where you can read its PKGBUILD before it builds. The sentinel works without it."
                      : "Suricata comes from the AUR and no AUR helper (yay or paru) is installed. Build it from aur.archlinux.org/packages/suricata with makepkg, then come back. The sentinel works without it."
            }
            RowLayout {
                visible: ids.suricataInstalled
                Layout.fillWidth: true
                spacing: 8
                Text {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    text: ids.rulesAt ? "Emerging Threats Open rules, " + ids.ruleCount + " loaded, updated " + ids.rulesAt
                                      : "No rules yet: turning Suricata on fetches Emerging Threats Open first."
                    color: Style.muted
                    font.pixelSize: 12
                }
                ActionButton { text: "Update rules"; enabled: ids.helperReady && ids.suricataUpdateInstalled && !backend.busy; onClicked: ids.updateRules() }
                ActionButton { text: "Undo setup"; enabled: ids.helperReady && !backend.busy && (ids.serviceEnabled || ids.iface !== ""); onClicked: ids.undoSuricata() }
            }
            Text {
                visible: ids.suricataInstalled && !ids.helperReady
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: "REKTify's helper isn't installed at /usr/lib/omacraft/rektify, so Suricata can't be switched on from here. Install OmaCraft (bin/install from a checkout)."
                color: Style.warn
                font.pixelSize: 12
            }
        }

        // -- Alerts -------------------------------------------------------
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 6
            spacing: 8
            Text { textFormat: Text.PlainText; text: "Alerts"; color: Style.text; font.pixelSize: 16; font.weight: Font.DemiBold }
            Repeater {
                model: ["critical", "high", "medium", "low"]
                delegate: Badge {
                    required property string modelData
                    text: (ids.counts[modelData] || 0) + " " + modelData
                    tint: Style.severityColor(modelData)
                    filled: view.filter === modelData
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: view.filter = view.filter === modelData ? "all" : modelData }
                }
            }
            Text { textFormat: Text.PlainText; text: "in the last day"; color: Style.faint; font.pixelSize: 12 }
            Item { Layout.fillWidth: true }
            ActionButton { text: "Clear"; enabled: ids.alerts.length > 0; onClicked: ids.clearAlerts() }
        }

        Text {
            visible: ids.alerts.length === 0
            Layout.fillWidth: true
            Layout.topMargin: 12
            horizontalAlignment: Text.AlignHCenter
            textFormat: Text.PlainText
            text: ids.watchActive ? "Nothing suspicious so far." : "Turn on the network watch to start collecting alerts."
            color: Style.faint
            font.pixelSize: 13
        }

        Repeater {
            model: ids.alerts.filter(a => view.filter === "all" || a.severity === view.filter)
            delegate: Rectangle {
                required property var modelData
                Layout.fillWidth: true
                implicitHeight: row.implicitHeight + 20
                radius: 6
                color: Style.surface
                border.color: Style.border
                Rectangle { width: 3; height: parent.height - 12; y: 6; x: 0; radius: 2; color: Style.severityColor(modelData.severity) }
                ColumnLayout {
                    id: row
                    x: 14; y: 10
                    width: parent.width - 28
                    spacing: 3
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Badge { text: modelData.severity; tint: Style.severityColor(modelData.severity) }
                        Text { Layout.fillWidth: true; elide: Text.ElideRight; textFormat: Text.PlainText; text: modelData.title; color: Style.text; font.pixelSize: 13; font.weight: Font.DemiBold }
                        Text { textFormat: Text.PlainText; text: modelData.engine + " · " + modelData.when; color: Style.faint; font.pixelSize: 11; font.family: Style.mono }
                    }
                    Text {
                        visible: modelData.detail !== ""
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        textFormat: Text.PlainText
                        text: modelData.detail
                        color: Style.muted
                        font.pixelSize: 12
                    }
                    Text {
                        visible: modelData.src !== ""
                        textFormat: Text.PlainText
                        text: modelData.src + (modelData.dst ? "  →  " + modelData.dst : "")
                        color: Style.faint
                        font.pixelSize: 11
                        font.family: Style.mono
                    }
                }
            }
        }
    }
}
