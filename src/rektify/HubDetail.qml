import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "."

// One checklist entry in full: what was found, by which tools, why it
// matters, and what REKTify can do about it.
Flickable {
    id: pane
    property string itemKey
    readonly property var d: (hub.revision, itemKey ? hub.details(itemKey) : ({}))
    readonly property color tint: Style.sourceColor(d.source)

    signal fixRequested(string checkId)
    signal restoreRequested(string key)
    signal openCheck(string checkId)
    signal baselineRequested()
    signal ruleRequested(var spec)
    signal networkRequested(string section)

    onItemKeyChanged: contentY = 0

    clip: true
    contentWidth: width
    contentHeight: body.implicitHeight + 48
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}

    ColumnLayout {
        id: body
        visible: !!pane.d.key
        x: 28
        y: 24
        width: pane.width - 56
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            Badge { text: pane.d.state === "open" ? (pane.d.severity || "") : Style.stateLabel(pane.d.state)
                    tint: pane.d.state === "open" ? Style.severityColor(pane.d.severity) : Style.muted }
            Badge { text: Style.sourceLabel(pane.d.source); tint: pane.tint }
            Badge { visible: !!pane.d.category && pane.d.category !== Style.sourceLabel(pane.d.source); text: pane.d.category || ""; tint: Style.muted }
            Item { Layout.fillWidth: true }
            Text {
                textFormat: Text.PlainText
                text: pane.d.when ? (pane.d.state === "reviewed" ? "reviewed " : "") + pane.d.when : ""
                color: Style.faint
                font.pixelSize: 12
            }
        }

        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            text: pane.d.title || ""
            color: Style.text
            font.pixelSize: 22
            font.weight: Font.DemiBold
            wrapMode: Text.WrapAnywhere
        }
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            text: pane.d.summary || ""
            color: pane.d.action !== "none" && pane.d.state === "open" ? theme.accent : Style.muted
            font.pixelSize: 13
            wrapMode: Text.Wrap
        }

        // Why Wazuh's verdict differs from REKTify's, or why this isn't a gap.
        Rectangle {
            visible: !!pane.d.note
            Layout.fillWidth: true
            implicitHeight: noteColumn.implicitHeight + 24
            radius: 8
            color: Qt.rgba(pane.tint.r, pane.tint.g, pane.tint.b, 0.08)
            border.color: Qt.rgba(pane.tint.r, pane.tint.g, pane.tint.b, 0.35)
            Rectangle { width: 3; height: parent.height - 16; y: 8; x: 0; radius: 2; color: pane.tint }
            ColumnLayout {
                id: noteColumn
                x: 16; y: 12
                width: parent.width - 30
                spacing: 4
                Text {
                    textFormat: Text.PlainText
                    text: pane.d.state === "explained" ? "Why this isn't a gap here" : "What this means here"
                    color: pane.tint
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                }
                Prose { Layout.fillWidth: true; textFormat: TextEdit.RichText; text: Style.rich(pane.d.note || "", theme.accent) }
            }
        }

        Prose { Layout.fillWidth: true; visible: !!pane.d.description; text: pane.d.description || ""; color: Style.muted }

        SectionTitle { text: "Why it matters"; visible: !!pane.d.rationale }
        Prose { Layout.fillWidth: true; visible: !!pane.d.rationale; text: pane.d.rationale || "" }

        SectionTitle { text: "What was found"; visible: !!pane.d.evidence }
        Rectangle {
            visible: !!pane.d.evidence
            Layout.fillWidth: true
            implicitHeight: evidence.implicitHeight + 20
            radius: 6
            color: Style.surface
            border.color: Style.border
            Prose {
                id: evidence
                x: 12; y: 10
                width: parent.width - 24
                text: pane.d.evidence || ""
                font.family: Style.mono
                font.pixelSize: 12
                wrapMode: Text.WrapAnywhere
            }
        }

        // The same problem as Wazuh's assessment words it.
        SectionTitle { text: "Also reported by Wazuh"; visible: (pane.d.related || []).length > 0 }
        Repeater {
            model: pane.d.related || []
            delegate: ColumnLayout {
                required property var modelData
                Layout.fillWidth: true
                spacing: 2
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Rectangle { implicitWidth: 6; implicitHeight: 6; radius: 3; color: Style.sourceColor("wazuh") }
                    Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: modelData.title; color: Style.text; font.pixelSize: 13; wrapMode: Text.Wrap }
                    Text { textFormat: Text.PlainText; text: modelData.relation; color: Style.sourceColor("wazuh"); font.pixelSize: 11 }
                }
                Text {
                    textFormat: Text.PlainText
                    visible: !!modelData.note
                    Layout.fillWidth: true
                    Layout.leftMargin: 14
                    text: modelData.note
                    color: Style.muted
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
            }
        }

        SectionTitle { text: "What to do"; visible: (pane.d.remediation || []).length > 0 }
        Repeater {
            model: pane.d.remediation || []
            delegate: RowLayout {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: 12
                Rectangle {
                    Layout.alignment: Qt.AlignTop
                    implicitWidth: 24; implicitHeight: 24; radius: 12
                    color: Qt.rgba(Material.accent.r, Material.accent.g, Material.accent.b, 0.16)
                    Text { textFormat: Text.PlainText; anchors.centerIn: parent; text: index + 1; color: theme.accent; font.pixelSize: 12; font.weight: Font.Bold }
                }
                Prose { Layout.fillWidth: true; textFormat: TextEdit.RichText; text: Style.rich(modelData, theme.accent) }
            }
        }

        // What REKTify can do about it.
        Rectangle {
            visible: pane.d.state === "open" && pane.d.action !== "none"
            Layout.fillWidth: true
            Layout.topMargin: 8
            implicitHeight: actColumn.implicitHeight + 28
            radius: 8
            color: Style.surface
            border.color: Qt.rgba(Material.accent.r, Material.accent.g, Material.accent.b, 0.5)

            ColumnLayout {
                id: actColumn
                x: 16; y: 14
                width: parent.width - 32
                spacing: 10

                Text {
                    textFormat: Text.PlainText
                    text: pane.d.action === "restore" ? "Respond to the change" : pane.d.action === "baseline" ? "Record a baseline" : "Automated fix"
                    color: Style.text
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                }
                Repeater {
                    model: pane.d.action === "fix" ? (pane.d.fixes || []) : []
                    delegate: ColumnLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 6
                        Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: modelData.title; color: Style.text; font.pixelSize: 13; font.weight: Font.DemiBold; wrapMode: Text.Wrap }
                        Prose { Layout.fillWidth: true; text: modelData.summary || ""; color: Style.muted; font.pixelSize: 13 }
                        Text {
                            textFormat: Text.PlainText
                            visible: !!modelData.caution
                            Layout.fillWidth: true
                            text: "⚠  " + (modelData.caution || "")
                            color: Style.warn
                            font.pixelSize: 12
                            wrapMode: Text.Wrap
                        }
                        ActionButton {
                            text: "Review and apply"
                            hint: (pane.d.fixes || []).length === 1 ? "Enter" : ""
                            primary: true
                            enabled: !backend.busy
                            onClicked: pane.fixRequested(modelData.id)
                        }
                    }
                }
                Prose {
                    visible: pane.d.action === "restore"
                    Layout.fillWidth: true
                    color: Style.muted
                    font.pixelSize: 13
                    text: "Restore reinstalls the package that owns this file at the version you have, so the file is back as it shipped. The changed copy is kept in /var/lib/rektify/restored/. Accept it instead if the change was yours or came from an upgrade; it shows up again only if the file changes again."
                }
                Prose {
                    visible: pane.d.action === "baseline"
                    Layout.fillWidth: true
                    color: Style.muted
                    font.pixelSize: 13
                    text: "rkhunter --propupd records the hash, size and permissions of every system binary it watches, so the next scan can tell when one changes. Do this on a system you trust as it is now. The previous baseline, if any, is kept in /var/lib/rektify/rkhunter/."
                }
                ActionButton {
                    visible: pane.d.action === "baseline"
                    text: "Review and record"
                    hint: "Enter"
                    primary: true
                    enabled: !backend.busy
                    onClicked: pane.baselineRequested()
                }
                RowLayout {
                    visible: pane.d.action === "restore"
                    spacing: 8
                    ActionButton { text: "Restore from package"; hint: "Enter"; primary: true; enabled: !backend.busy; onClicked: pane.restoreRequested(pane.d.key) }
                    ActionButton { text: "Accept the change"; onClicked: hub.acceptFile(pane.d.key) }
                }
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: "Runs as root through pkexec after you authorize it; nothing changes before that."
                    color: Style.faint
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
            }
        }

        Flow {
            Layout.fillWidth: true
            Layout.topMargin: 4
            spacing: 8
            ActionButton {
                visible: pane.d.state === "open"
                text: "Mark reviewed"
                hint: "M"
                onClicked: hub.markReviewed(pane.d.key)
            }
            ActionButton {
                visible: pane.d.state === "reviewed"
                text: "Reopen"
                hint: "M"
                onClicked: hub.reopen(pane.d.key)
            }
            ActionButton {
                visible: pane.d.source === "link"
                text: "Dismiss"
                onClicked: hub.dismiss(pane.d.key)
            }
            ActionButton {
                visible: !!pane.d.checkId && pane.d.source !== "hardening"
                text: "Open hardening check " + (pane.d.checkId || "")
                onClicked: pane.openCheck(pane.d.checkId)
            }
            ActionButton {
                visible: pane.d.source === "hardening"
                text: "Show script and evidence"
                onClicked: pane.openCheck(pane.d.checkId)
            }
            ActionButton {
                // Once you've checked the binaries, stop rkhunter warning about them.
                visible: pane.d.source === "rkhunter" && pane.d.category === "Changed binaries" && pane.d.action !== "baseline"
                text: "Update rkhunter's baseline…"
                enabled: !backend.busy
                onClicked: pane.baselineRequested()
            }
            ActionButton {
                visible: pane.d.source === "network" && !!pane.d.extra && (!!pane.d.extra.port || !!pane.d.extra.dns)
                text: pane.d.extra && pane.d.extra.dns ? "Generate DNS settings" : "Make a firewall rule"
                primary: pane.d.state === "open"
                onClicked: pane.ruleRequested(pane.d.extra)
            }
            ActionButton {
                visible: pane.d.source === "network"
                text: pane.d.key && pane.d.key.indexOf("network:lan:") === 0 ? "Open the port scan" : "Open the network view"
                onClicked: pane.networkRequested(pane.d.key.indexOf("network:lan:") === 0 ? "scan"
                                                 : pane.d.key.indexOf("network:listen:") === 0 ? "ports"
                                                 : pane.d.key.indexOf("network:plain:") === 0 ? "traffic" : "firewall")
            }
            ActionButton {
                visible: !!pane.d.link
                text: "Read the advisory ↗"
                onClicked: Qt.openUrlExternally(pane.d.link)
            }
        }

        SectionTitle { text: "References"; visible: (pane.d.refs || []).length > 0 }
        Text {
            textFormat: Text.PlainText
            visible: (pane.d.refs || []).length > 0
            Layout.fillWidth: true
            text: (pane.d.refs || []).join("  ·  ")
            color: Style.muted
            font.family: Style.mono
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }
    }

    Text {
        textFormat: Text.PlainText
        anchors.centerIn: parent
        visible: !pane.d.key
        text: "Pick a finding to see what to do about it."
        color: Style.faint
        font.pixelSize: 14
    }
}
