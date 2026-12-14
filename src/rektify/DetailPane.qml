import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "."

// Everything about one check: what was found, why it matters, and how to fix
// it by hand or automatically.
Flickable {
    id: pane
    property string checkId
    // Re-read whenever results change, so a re-check after a fix shows up.
    readonly property var d: (backend.revision, checkId ? backend.details(checkId) : ({}))
    property bool showScript: false

    signal applyRequested(string id)
    signal revertRequested(string id)

    onCheckIdChanged: { showScript = false; contentY = 0 }

    clip: true
    contentWidth: width
    contentHeight: body.implicitHeight + 48
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}

    ColumnLayout {
        id: body
        visible: !!pane.d.id
        x: 28
        y: 24
        width: pane.width - 56
        spacing: 12

        RowLayout {
            spacing: 6
            Badge { text: pane.d.severity || ""; tint: Style.severityColor(pane.d.severity) }
            Badge { text: Style.statusLabel(pane.d.status); tint: Style.statusColor(pane.d.status, pane.d.severity) }
            Badge { text: pane.d.category || ""; tint: Style.muted }
            Item { Layout.fillWidth: true }
            Text { text: pane.d.id || ""; color: Style.faint; font.family: Style.mono; font.pixelSize: 12 }
        }

        Text {
            Layout.fillWidth: true
            text: pane.d.title || ""
            color: Style.text
            font.pixelSize: 22
            font.weight: Font.DemiBold
            wrapMode: Text.Wrap
        }

        Prose { Layout.fillWidth: true; text: pane.d.description || ""; color: Style.muted }

        SectionTitle { text: "Why it matters" }
        Prose { Layout.fillWidth: true; text: pane.d.rationale || "" }

        SectionTitle { text: "What REKTify found"; visible: !!pane.d.evidence }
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

        // Lynis flagged the same thing in its last run.
        Repeater {
            model: pane.d.lynisMatches || []
            delegate: Text {
                required property var modelData
                Layout.fillWidth: true
                text: "Lynis " + modelData.kind + " " + modelData.test + ": " + modelData.text
                color: modelData.kind === "warning" ? Style.warn : Style.muted
                font.pixelSize: 13
                wrapMode: Text.Wrap
            }
        }

        SectionTitle { text: pane.d.status === "pass" ? "How it was hardened" : "How to fix it, step by step" }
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
                    Text { anchors.centerIn: parent; text: index + 1; color: theme.accent; font.pixelSize: 12; font.weight: Font.Bold }
                }
                Prose {
                    Layout.fillWidth: true
                    textFormat: TextEdit.RichText
                    text: Style.rich(modelData, theme.accent)
                }
            }
        }

        // The automated fix, with exactly what it will run.
        Rectangle {
            visible: !!pane.d.hasFix
            Layout.fillWidth: true
            Layout.topMargin: 8
            implicitHeight: fixColumn.implicitHeight + 28
            radius: 8
            color: Style.surface
            border.color: pane.d.status === "fail" ? Qt.rgba(Material.accent.r, Material.accent.g, Material.accent.b, 0.5) : Style.border

            ColumnLayout {
                id: fixColumn
                x: 16; y: 14
                width: parent.width - 32
                spacing: 10

                Text { text: "Automated fix"; color: Style.text; font.pixelSize: 15; font.weight: Font.DemiBold }
                Prose { Layout.fillWidth: true; text: pane.d.fixSummary || "Runs this check's fix script as root."; color: Style.muted }
                Text {
                    visible: !!pane.d.fixCaution
                    Layout.fillWidth: true
                    text: "⚠  " + (pane.d.fixCaution || "")
                    color: Style.warn
                    font.pixelSize: 13
                    wrapMode: Text.Wrap
                }
                Text {
                    Layout.fillWidth: true
                    text: "Runs as root through pkexec after you authorize it. Every file it changes is backed up first, and Ctrl+Z reverts it."
                    color: Style.faint
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                RowLayout {
                    spacing: 8
                    ActionButton {
                        text: pane.d.status === "fail" ? "Apply fix" : "Apply again"
                        hint: pane.d.status === "fail" ? "Enter" : ""
                        primary: pane.d.status === "fail"
                        enabled: !backend.busy
                        onClicked: pane.applyRequested(pane.d.id)
                    }
                    ActionButton {
                        visible: !!pane.d.hasBackup
                        text: "Revert"
                        hint: "Ctrl+Z"
                        enabled: !backend.busy
                        onClicked: pane.revertRequested(pane.d.id)
                    }
                    ActionButton {
                        text: pane.showScript ? "Hide script" : "Show what will run"
                        onClicked: pane.showScript = !pane.showScript
                    }
                }

                Rectangle {
                    visible: pane.showScript
                    Layout.fillWidth: true
                    implicitHeight: script.implicitHeight + 20
                    radius: 6
                    color: Style.bg
                    border.color: Style.border
                    Prose {
                        id: script
                        x: 12; y: 10
                        width: parent.width - 24
                        text: pane.d.fixScript || ""
                        font.family: Style.mono
                        font.pixelSize: 12
                        color: Style.muted
                        wrapMode: Text.WrapAnywhere
                    }
                }
            }
        }

        SectionTitle {
            text: "References"
            visible: (pane.d.lynis || []).length + (pane.d.cis || []).length > 0
        }
        Flow {
            Layout.fillWidth: true
            spacing: 8
            Repeater {
                model: pane.d.lynis || []
                delegate: ActionButton {
                    required property var modelData
                    text: "Lynis " + modelData.test + " ↗"
                    onClicked: Qt.openUrlExternally(modelData.url)
                }
            }
        }
        Repeater {
            model: pane.d.cis || []
            delegate: Text {
                required property var modelData
                Layout.fillWidth: true
                text: "Wazuh SCA / CIS: " + modelData
                color: Style.muted
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
        }
    }
}
