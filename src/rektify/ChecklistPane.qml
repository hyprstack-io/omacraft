import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// The combined checklist: every open finding from REKTify, Wazuh, the Arch
// security tracker, file integrity monitoring and REKTify in one list.
Item {
    id: pane
    property string currentKey: ""
    readonly property var model: hub.checklist
    readonly property var counts: hub.counts

    signal fixRequested(string checkId)
    signal restoreRequested(string key)
    signal openCheck(string checkId)
    signal planRequested()
    signal huntRequested()
    signal baselineRequested()
    signal wazuhSetupRequested()
    signal ruleRequested(var spec)
    signal networkRequested(string section)

    function select(row) {
        const key = model.keyAt(row)
        if (key) {
            currentKey = key
            list.currentIndex = row
        }
    }
    function move(step) {
        if (list.count > 0)
            select(Math.max(0, Math.min(list.count - 1, list.currentIndex + step)))
    }
    // Enter: do the obvious thing for the selected finding.
    function act() {
        const d = hub.details(currentKey)
        if (d.action === "fix" && d.fixIds.length === 1)
            fixRequested(d.fixIds[0])
        else if (d.action === "fix")
            planRequested()
        else if (d.action === "restore")
            restoreRequested(currentKey)
        else if (d.action === "baseline")
            baselineRequested()
    }
    function toggleReviewed() {
        const d = hub.details(currentKey)
        if (d.state === "open")
            hub.markReviewed(currentKey)
        else if (d.state === "reviewed")
            hub.reopen(currentKey)
    }

    Connections {
        target: hub.checklist
        function onModelReset() {
            const row = hub.checklist.indexOf(pane.currentKey)
            if (row >= 0) {
                list.currentIndex = row
                list.positionViewAtIndex(row, ListView.Contain)
            } else if (list.count > 0) {
                pane.select(Math.min(Math.max(0, list.currentIndex), list.count - 1))
            } else {
                pane.currentKey = ""
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        SourceStrip {
            Layout.fillWidth: true
            Layout.margins: 16
            Layout.bottomMargin: 10
            selected: hub.checklist.source
            onPicked: id => hub.checklist.source = id
            onSetupRequested: pane.wazuhSetupRequested()
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.bottomMargin: 6
            spacing: 4

            Repeater {
                model: [
                    { filter: "open", label: "Open", count: pane.counts.open || 0 },
                    { filter: "fixable", label: "One-click fixable", count: pane.counts.fixable || 0 },
                    { filter: "explained", label: "Reviewed & explained", count: pane.counts.notOpen || 0 },
                    { filter: "all", label: "Everything", count: pane.counts.all || 0 }
                ]
                delegate: Rectangle {
                    id: chip
                    required property var modelData
                    readonly property bool on: hub.checklist.filter === modelData.filter
                    implicitWidth: chipText.implicitWidth + 22
                    implicitHeight: 28
                    radius: 14
                    color: on ? Qt.rgba(Style.text.r, Style.text.g, Style.text.b, 0.10) : chipMouse.containsMouse ? Style.raised : "transparent"
                    border.color: on ? Style.muted : Style.border
                    Text {
                        textFormat: Text.PlainText
                        id: chipText
                        anchors.centerIn: parent
                        text: chip.modelData.label + "  " + chip.modelData.count
                        color: chip.on ? Style.text : Style.muted
                        font.pixelSize: 12
                        font.weight: chip.on ? Font.DemiBold : Font.Normal
                    }
                    MouseArea {
                        id: chipMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: hub.checklist.filter = chip.modelData.filter
                    }
                }
            }
            Rectangle {
                visible: hub.checklist.source !== ""
                implicitWidth: srcText.implicitWidth + 22
                implicitHeight: 28
                radius: 14
                readonly property color tint: Style.sourceColor(hub.checklist.source)
                color: Qt.rgba(tint.r, tint.g, tint.b, 0.14)
                border.color: Qt.rgba(tint.r, tint.g, tint.b, 0.5)
                Text {
                    textFormat: Text.PlainText
                    id: srcText
                    anchors.centerIn: parent
                    text: Style.sourceLabel(hub.checklist.source) + " only  ✕"
                    color: parent.tint
                    font.pixelSize: 12
                }
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: hub.checklist.source = "" }
            }
            Item { Layout.fillWidth: true }
            ActionButton {
                text: backend.activity === "rkhunter" ? "Hunting rootkits…" : backend.rkhunterInstalled ? "Hunt rootkits" : "Install rkhunter"
                hint: "H"
                enabled: !backend.busy
                onClicked: pane.huntRequested()
            }
            ActionButton { text: hub.loading ? "Refreshing…" : "Refresh sources"; hint: "R"; enabled: !hub.loading; onClicked: hub.refresh() }
            ActionButton {
                text: (pane.counts.fixable || 0) > 0 ? "Fix " + pane.counts.fixable + " findings…" : "Fix…"
                hint: "F"
                primary: (pane.counts.fixable || 0) > 0
                enabled: !backend.busy && (pane.counts.fixable || 0) > 0
                onClicked: pane.planRequested()
            }
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Style.border }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            ListView {
                id: list
                Layout.preferredWidth: Math.max(340, Math.min(480, pane.width * 0.38))
                Layout.fillHeight: true
                clip: true
                model: hub.checklist
                currentIndex: -1
                boundsBehavior: Flickable.StopAtBounds
                highlightMoveDuration: 0
                ScrollBar.vertical: ScrollBar {}

                delegate: Rectangle {
                    id: row
                    required property int index
                    required property string itemKey
                    required property string source
                    required property string title
                    required property string severity
                    required property string state
                    required property string summary
                    required property string action
                    required property int relatedCount
                    readonly property bool current: itemKey === pane.currentKey
                    readonly property bool quiet: state !== "open"
                    width: list.width
                    height: 66
                    color: current ? Style.raised : mouse.containsMouse ? Qt.rgba(1, 1, 1, 0.025) : "transparent"

                    Rectangle { width: 3; height: parent.height; color: row.current ? theme.accent : "transparent" }
                    // Severity as the dot, source as the coloured stripe beside it.
                    Rectangle {
                        x: 16
                        anchors.verticalCenter: parent.verticalCenter
                        width: 9; height: 9; radius: 5
                        color: row.quiet ? Style.faint : Style.severityColor(row.severity)
                    }
                    Rectangle {
                        x: 30
                        anchors.verticalCenter: parent.verticalCenter
                        width: 2; height: 30; radius: 1
                        color: Style.sourceColor(row.source)
                        opacity: row.quiet ? 0.35 : 0.8
                    }
                    ColumnLayout {
                        x: 42
                        width: parent.width - 56
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 3
                        Text {
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            text: row.title
                            color: row.quiet ? Style.muted : Style.text
                            font.pixelSize: 14
                            elide: Text.ElideRight
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Text {
                                textFormat: Text.PlainText
                                text: row.quiet ? Style.stateLabel(row.state) : row.severity
                                color: row.quiet ? Style.faint : Style.severityColor(row.severity)
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                                font.capitalization: row.quiet ? Font.MixedCase : Font.AllUppercase
                            }
                            Text { textFormat: Text.PlainText; text: Style.sourceLabel(row.source); color: Style.sourceColor(row.source); font.pixelSize: 11; opacity: 0.9 }
                            Text {
                                textFormat: Text.PlainText
                                Layout.fillWidth: true
                                text: (row.relatedCount > 0 ? "+" + row.relatedCount + " Wazuh · " : "") + row.summary
                                color: row.action !== "none" && !row.quiet ? theme.accent : Style.faint
                                font.pixelSize: 11
                                elide: Text.ElideRight
                            }
                        }
                    }
                    Rectangle { anchors.bottom: parent.bottom; x: 16; width: parent.width - 16; height: 1; color: Style.border; opacity: 0.5 }
                    MouseArea {
                        id: mouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: pane.select(row.index)
                        onDoubleClicked: { pane.select(row.index); pane.act() }
                    }
                }

                ColumnLayout {
                    anchors.centerIn: parent
                    width: parent.width - 48
                    visible: list.count === 0
                    spacing: 8
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: hub.loading ? "Reading your sources…"
                              : (pane.counts.all || 0) === 0 && !backend.audited ? "Nothing collected yet"
                              : hub.checklist.filter === "open" ? "Nothing open." : "Nothing here."
                        color: Style.text
                        font.pixelSize: 16
                    }
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        visible: !hub.loading && (pane.counts.all || 0) === 0 && !backend.audited
                        text: "Press Space to audit this machine. Wazuh, the Arch security tracker and your link and email scans join in as each source connects."
                        color: Style.muted
                        font.pixelSize: 13
                        wrapMode: Text.Wrap
                    }
                }
            }

            Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: Style.border }

            HubDetail {
                Layout.fillWidth: true
                Layout.fillHeight: true
                itemKey: pane.currentKey
                onFixRequested: id => pane.fixRequested(id)
                onRestoreRequested: key => pane.restoreRequested(key)
                onOpenCheck: id => pane.openCheck(id)
                onRuleRequested: spec => pane.ruleRequested(spec)
                onNetworkRequested: section => pane.networkRequested(section)
                onBaselineRequested: pane.baselineRequested()
            }
        }
    }
}
