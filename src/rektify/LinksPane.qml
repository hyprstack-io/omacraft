import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// REKTify's scanners inside REKTify: check a link before opening it, or a
// message's headers before trusting it. Risky results join the checklist.
Item {
    id: pane
    readonly property var rk: hub.rektify
    readonly property var scan: rk.lastScan
    readonly property var mail: rk.lastEmail
    readonly property bool hasScan: !!scan.hostname
    readonly property bool hasMail: !!(mail.securityIndicators)

    function focusUrl() { urlField.forceActiveFocus(); urlField.selectAll() }

    function riskColor(level) {
        switch (level) {
        case "SAFE": return Style.good
        case "LOW": return Style.severityColor("low")
        case "MODERATE": case "SUSPICIOUS": return Style.severityColor("medium")
        case "HIGH": return Style.severityColor("high")
        default: return Style.severityColor("critical")
        }
    }
    function bySeverity(list) {
        const rank = { critical: 0, high: 1, medium: 2, low: 3, info: 4 }
        return (list || []).slice().sort((a, b) => (rank[a.severity] ?? 5) - (rank[b.severity] ?? 5))
    }
    function authColor(status) {
        return status === "PASS" ? Style.good : status === "NONE" || status === "NEUTRAL" ? Style.muted : Style.bad
    }

    // Not installed: say how to get it rather than showing dead controls.
    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(560, parent.width - 64)
        visible: !pane.rk.available
        spacing: 12
        Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: "The link scanner isn't available"; color: Style.text; font.pixelSize: 22; font.weight: Font.DemiBold; horizontalAlignment: Text.AlignHCenter }
        Prose { Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; color: Style.muted; text: pane.rk.error }
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 20
        visible: pane.rk.available

        // -- Links ----------------------------------------------------------
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: 1
            spacing: 12

            SectionTitle { text: "Check a link" }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                TextField {
                    id: urlField
                    Layout.fillWidth: true
                    placeholderText: "https://example.com/login"
                    color: Style.text
                    font.family: Style.mono
                    font.pixelSize: 13
                    selectByMouse: true
                    inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase
                    onAccepted: pane.rk.scanUrl(text)
                }
                ActionButton { text: "Scan"; hint: "Enter"; primary: true; enabled: !pane.rk.busy && urlField.text.trim() !== ""; onClicked: pane.rk.scanUrl(urlField.text) }
            }
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                text: "The site is contacted directly from this machine, never opened in a browser. Private and local addresses are refused."
                color: Style.faint
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: 8
                color: Style.surface
                border.color: pane.hasScan ? Qt.rgba(pane.riskColor(pane.scan.riskLevel).r, pane.riskColor(pane.scan.riskLevel).g, pane.riskColor(pane.scan.riskLevel).b, 0.45) : Style.border

                Text {
                    textFormat: Text.PlainText
                    anchors.centerIn: parent
                    visible: !pane.hasScan
                    text: pane.rk.busy && pane.rk.activity.startsWith("Scanning") ? pane.rk.activity + "…" : "Paste a link you were sent before you click it."
                    color: Style.muted
                    font.pixelSize: 14
                    width: parent.width - 48
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WrapAnywhere
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 18
                    visible: pane.hasScan
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 16
                        ScoreRing { score: pane.scan.overallScore || 0; tint: pane.riskColor(pane.scan.riskLevel) }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 3
                            Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: pane.scan.hostname || ""; color: Style.text; font.pixelSize: 18; font.weight: Font.DemiBold; elide: Text.ElideMiddle }
                            RowLayout {
                                spacing: 6
                                Badge { text: "grade " + (pane.scan.grade || ""); tint: pane.riskColor(pane.scan.riskLevel); filled: true }
                                Badge { text: pane.scan.riskLevel || ""; tint: pane.riskColor(pane.scan.riskLevel) }
                            }
                            Text {
                                textFormat: Text.PlainText
                                Layout.fillWidth: true
                                text: pane.scan.riskLevel === "SAFE" || pane.scan.overallScore >= 85
                                      ? "Looks fine. Nothing was added to the checklist."
                                      : "Added to the checklist under Links & email."
                                color: Style.muted
                                font.pixelSize: 12
                            }
                        }
                    }
                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 6
                        model: pane.bySeverity(pane.scan.threats)
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar {}
                        delegate: ColumnLayout {
                            required property var modelData
                            width: ListView.view.width - 10
                            spacing: 2
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Badge { text: modelData.severity; tint: Style.severityColor(modelData.severity) }
                                Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: modelData.title; color: Style.text; font.pixelSize: 13; elide: Text.ElideRight }
                            }
                            Text {
                                textFormat: Text.PlainText
                                Layout.fillWidth: true
                                text: (modelData.remediation || {}).userAction || modelData.description || ""
                                color: Style.muted
                                font.pixelSize: 12
                                wrapMode: Text.Wrap
                                maximumLineCount: 3
                                elide: Text.ElideRight
                            }
                        }
                    }
                }
            }
        }

        Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: Style.border }

        // -- Email headers ---------------------------------------------------
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: 1
            spacing: 12

            SectionTitle { text: "Check an email's headers" }
            ScrollView {
                Layout.fillWidth: true
                Layout.preferredHeight: 150
                background: Rectangle { color: Style.bg; radius: 6; border.color: headers.activeFocus ? theme.accent : Style.border }
                TextArea {
                    id: headers
                    placeholderText: "Paste the full headers (in most mail apps: Show original / View source)"
                    color: Style.text
                    font.family: Style.mono
                    font.pixelSize: 12
                    wrapMode: TextEdit.WrapAnywhere
                    selectByMouse: true
                    background: null
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: "Checks SPF, DKIM and DMARC, the relay path, and sender spoofing. Headers are analysed on this machine."
                    color: Style.faint
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
                ActionButton { text: "Check headers"; primary: true; enabled: !pane.rk.busy && headers.text.trim() !== ""; onClicked: pane.rk.analyzeHeaders(headers.text) }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: 8
                color: Style.surface
                readonly property color risk: pane.riskColor(pane.hasMail ? pane.mail.securityIndicators.threatLevel : "")
                border.color: pane.hasMail ? Qt.rgba(risk.r, risk.g, risk.b, 0.45) : Style.border

                Text {
                    textFormat: Text.PlainText
                    anchors.centerIn: parent
                    visible: !pane.hasMail
                    text: pane.rk.busy && pane.rk.activity.startsWith("Checking") ? pane.rk.activity + "…" : "Not sure an email is genuine? Its headers show who really sent it."
                    color: Style.muted
                    font.pixelSize: 14
                    width: parent.width - 48
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                }

                ColumnLayout {
                    id: mailCol
                    anchors.fill: parent
                    anchors.margins: 18
                    visible: pane.hasMail
                    spacing: 10
                    readonly property var ind: pane.hasMail ? pane.mail.securityIndicators : ({})
                    readonly property var auth: pane.hasMail ? pane.mail.authResults : ({})
                    readonly property var sum: pane.hasMail ? pane.mail.summary : ({})

                    Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: mailCol.sum.subject || mailCol.sum.fromAddress || ""; color: Style.text; font.pixelSize: 16; font.weight: Font.DemiBold; elide: Text.ElideRight }
                    Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: "From " + (mailCol.sum.fromDisplayName ? mailCol.sum.fromDisplayName + " " : "") + "<" + (mailCol.sum.fromAddress || "?") + ">"; color: Style.muted; font.pixelSize: 12; elide: Text.ElideRight }
                    RowLayout {
                        spacing: 6
                        Badge { text: (mailCol.ind.threatLevel || "").replace("_", " "); tint: pane.riskColor(mailCol.ind.threatLevel); filled: true }
                        Repeater {
                            model: ["spf", "dkim", "dmarc"]
                            delegate: Badge {
                                required property string modelData
                                readonly property var r: (pane.mail.authResults || {})[modelData] || {}
                                text: modelData + " " + (r.status || "?")
                                tint: pane.authColor(r.status)
                            }
                        }
                        Text { textFormat: Text.PlainText; text: "risk " + (mailCol.ind.riskScore || 0) + "/100"; color: Style.muted; font.pixelSize: 12 }
                    }
                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 6
                        model: pane.bySeverity(mailCol.ind.flags)
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar {}
                        delegate: ColumnLayout {
                            required property var modelData
                            width: ListView.view.width - 10
                            spacing: 2
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Badge { text: modelData.severity; tint: Style.severityColor(modelData.severity) }
                                Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: modelData.title; color: Style.text; font.pixelSize: 13; elide: Text.ElideRight }
                            }
                            Text {
                                textFormat: Text.PlainText
                                Layout.fillWidth: true
                                text: (modelData.remediation || {}).recipientAction || modelData.description || ""
                                color: Style.muted
                                font.pixelSize: 12
                                wrapMode: Text.Wrap
                                maximumLineCount: 3
                                elide: Text.ElideRight
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: pane.rk.error
                    visible: pane.rk.error !== ""
                    color: Style.bad
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
                Item { Layout.fillWidth: pane.rk.error === "" }
            }
        }
    }
}
