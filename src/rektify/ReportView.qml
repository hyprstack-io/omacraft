import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// The system and network security report: REKTify's first page. It runs the
// scans (report.run), then shows the result as a document: posture, the
// executive summary and findings table, what's done right, the device
// inventory, each finding in detail, a phased hardening plan and the scan's
// limits. Export writes the same report as PDF or HTML.
Flickable {
    id: view
    clip: true
    contentWidth: width
    contentHeight: page.implicitHeight + 64
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}

    signal openChecklist()
    signal openScan()

    readonly property var r: report.report
    readonly property bool has: report.hasReport
    readonly property int pageWidth: Math.min(960, width - 48)

    function sevColor(s) {
        if (s === "lowmed")
            return Style.good
        if (s === "low")
            return "#8ec07c"
        return Style.severityColor(s)
    }
    function levelColor(l) {
        return l === "good" ? Style.good : l === "low" ? "#8ec07c" : Style.severityColor(l)
    }
    function generate(privileged) {
        contentY = 0
        report.run(privileged)
    }

    // A small filled pill, like the printed report's severity tags.
    component Pill: Rectangle {
        property string sev
        property string label
        implicitWidth: pillText.implicitWidth + 16
        implicitHeight: 20
        radius: 10
        color: view.sevColor(sev)
        Text {
            id: pillText
            anchors.centerIn: parent
            textFormat: Text.PlainText
            text: parent.label
            color: Style.bg
            font.pixelSize: 10
            font.weight: Font.Bold
            font.letterSpacing: 0.6
        }
    }

    component SectionHead: ColumnLayout {
        property string text
        Layout.fillWidth: true
        Layout.topMargin: 22
        spacing: 6
        Text { textFormat: Text.PlainText; text: parent.text; color: Style.text; font.pixelSize: 21; font.weight: Font.Bold }
        Rectangle { Layout.fillWidth: true; implicitHeight: 3; color: Style.text; opacity: 0.85 }
    }

    component Cap: Text {
        textFormat: Text.PlainText
        color: Style.muted
        font.pixelSize: 11
        font.letterSpacing: 1.4
        font.capitalization: Font.AllUppercase
    }

    component Code: Rectangle {
        property string code
        Layout.fillWidth: true
        implicitHeight: Math.max(codeText.implicitHeight + 24, 48)
        radius: 8
        color: Style.bg
        border.color: Style.border
        TextEdit { id: clip; visible: false }
        TextEdit {
            id: codeText
            x: 14
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - 90
            textFormat: TextEdit.PlainText
            readOnly: true
            selectByMouse: true
            wrapMode: TextEdit.Wrap
            text: parent.code
            color: Style.text
            selectionColor: theme.accent
            selectedTextColor: theme.accentForeground
            font.family: Style.mono
            font.pixelSize: 12
        }
        ActionButton {
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 7
            text: "Copy"
            onClicked: { clip.text = parent.code; clip.selectAll(); clip.copy(); text = "Copied" }
        }
    }

    ColumnLayout {
        id: page
        x: Math.round((view.width - view.pageWidth) / 2)
        y: 24
        width: view.pageWidth
        spacing: 12

        // -- Actions, progress and messages -------------------------------------
        RowLayout {
            Layout.fillWidth: true
            visible: view.has || report.running
            spacing: 8
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: report.running ? report.phase
                      : "Generated " + new Date(view.r.generatedAt || Date.now()).toLocaleString(Qt.locale(), "d MMM yyyy, HH:mm")
                        + (view.r.privileged ? " · with administrator checks" : " · without administrator rights")
                color: Style.muted
                font.pixelSize: 13
                elide: Text.ElideRight
            }
            ActionButton { visible: report.running; text: "Stop"; hint: "Esc"; onClicked: report.stop() }
            ActionButton { visible: !report.running; text: "Run again"; hint: "G"; primary: true; onClicked: view.generate(false) }
            ActionButton { visible: !report.running; text: "With admin checks"; enabled: !backend.busy; onClicked: view.generate(true) }
            ActionButton { visible: !report.running && view.has; text: "Export PDF"; onClicked: report.exportPdf() }
            ActionButton { visible: !report.running && view.has; text: "HTML"; onClicked: report.exportHtml() }
        }

        Rectangle {
            Layout.fillWidth: true
            visible: report.error !== "" || report.message !== ""
            implicitHeight: msg.implicitHeight + 20
            radius: 6
            color: report.error ? Qt.rgba(Style.bad.r, Style.bad.g, Style.bad.b, 0.14) : Qt.rgba(1, 1, 1, 0.05)
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 6
                Text {
                    id: msg
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    text: report.error || report.message
                    color: report.error ? Style.bad : Style.text
                    wrapMode: Text.Wrap
                    font.pixelSize: 13
                }
                ActionButton {
                    text: "✕"
                    onClicked: report.dismissMessage()
                    background: Item {}
                }
            }
        }

        // The steps, while it runs.
        Rectangle {
            Layout.fillWidth: true
            visible: report.running
            implicitHeight: stepCol.implicitHeight + 28
            radius: 10
            color: Style.surface
            border.color: Style.border
            ColumnLayout {
                id: stepCol
                x: 18; y: 14
                width: parent.width - 36
                spacing: 8
                ProgressBar {
                    Layout.fillWidth: true
                    from: 0
                    to: Math.max(1, report.steps.length)
                    value: report.steps.filter(s => s.state !== "pending" && s.state !== "running").length
                }
                Repeater {
                    model: report.steps
                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 10
                        Item {
                            implicitWidth: 18; implicitHeight: 18
                            Rectangle {
                                anchors.fill: parent
                                radius: 9
                                color: "transparent"
                                border.width: 2
                                border.color: modelData.state === "done" ? Style.good : modelData.state === "failed" ? Style.bad
                                            : modelData.state === "running" ? theme.accent : Style.border
                                RotationAnimator on rotation {
                                    running: modelData.state === "running"
                                    from: 0; to: 360; duration: 1100; loops: Animation.Infinite
                                }
                                Rectangle {
                                    visible: modelData.state === "running"
                                    width: 6; height: 6; radius: 3
                                    x: 6; y: -2
                                    color: theme.accent
                                }
                            }
                            Text {
                                anchors.centerIn: parent
                                visible: modelData.state === "done" || modelData.state === "failed" || modelData.state === "skipped"
                                text: modelData.state === "done" ? "✓" : modelData.state === "failed" ? "!" : "–"
                                color: modelData.state === "done" ? Style.good : modelData.state === "failed" ? Style.bad : Style.faint
                                font.pixelSize: 11
                                font.weight: Font.Bold
                            }
                        }
                        Text {
                            textFormat: Text.PlainText
                            text: modelData.label
                            color: modelData.state === "pending" || modelData.state === "skipped" ? Style.faint : Style.text
                            font.pixelSize: 13
                            font.weight: modelData.state === "running" ? Font.DemiBold : Font.Normal
                        }
                        Text {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: modelData.note
                            color: Style.muted
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }

        // -- Before the first report -----------------------------------------------
        ColumnLayout {
            Layout.fillWidth: true
            Layout.topMargin: 40
            visible: !view.has && !report.running
            spacing: 14
            Text {
                Layout.alignment: Qt.AlignHCenter
                textFormat: Text.PlainText
                text: "SECURITY ASSESSMENT"
                color: theme.accent
                font.pixelSize: 12
                font.letterSpacing: 4
            }
            Text {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                textFormat: Text.PlainText
                text: "How safe are this computer and your network?"
                color: Style.text
                font.pixelSize: 26
                font.weight: Font.Bold
                wrapMode: Text.Wrap
            }
            Prose {
                Layout.fillWidth: true
                Layout.maximumWidth: 640
                Layout.alignment: Qt.AlignHCenter
                horizontalAlignment: Text.AlignHCenter
                color: Style.muted
                text: "REKTify checks this computer (firewall, open ports, SSH, Docker, Wi-Fi, hardening), finds every device on your network, "
                      + "asks each one what it offers with nmap's safe scripts, and writes it up: the risks in order, what's already right, "
                      + "and a step-by-step plan. It only scans your own private network, and takes a few minutes."
            }
            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                Layout.topMargin: 6
                spacing: 10
                ActionButton { text: "Generate report"; hint: "G"; primary: true; onClicked: view.generate(false) }
                ActionButton { text: "With admin checks"; enabled: !backend.busy; onClicked: view.generate(true) }
            }
            Text {
                Layout.alignment: Qt.AlignHCenter
                textFormat: Text.PlainText
                text: "With admin checks also reads the firewall's rules and runs the full hardening audit (asks for your password)."
                color: Style.faint
                font.pixelSize: 12
            }
            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                visible: !report.nmapInstalled
                spacing: 10
                Text { textFormat: Text.PlainText; text: "nmap isn't installed, so devices can be found but not scanned."; color: Style.warn; font.pixelSize: 13 }
                ActionButton { text: "Install nmap (admin)"; enabled: !backend.busy; onClicked: backend.installTool("nmap") }
            }
        }

        // -- The report ------------------------------------------------------------
        ColumnLayout {
            Layout.fillWidth: true
            visible: view.has
            opacity: report.running ? 0.45 : 1
            spacing: 12

            // Banner.
            Rectangle {
                id: bannerRect
                Layout.fillWidth: true
                implicitHeight: banner.implicitHeight + 48
                radius: 12
                color: Style.surface
                border.color: Style.border
                clip: true
                // The accent glow in the corner, like the printed report's banner.
                Canvas {
                    id: glow
                    anchors.fill: parent
                    anchors.margins: 1
                    readonly property color tint: theme.accent
                    onTintChanged: requestPaint()
                    onWidthChanged: requestPaint()
                    onHeightChanged: requestPaint()
                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.reset()
                        const cx = width - 90, cy = height / 2, r = Math.max(240, height * 1.8)
                        const g = ctx.createRadialGradient(cx, cy, 0, cx, cy, r)
                        g.addColorStop(0, Qt.rgba(tint.r, tint.g, tint.b, 0.34))
                        g.addColorStop(0.45, Qt.rgba(tint.r, tint.g, tint.b, 0.10))
                        g.addColorStop(1, Qt.rgba(tint.r, tint.g, tint.b, 0))
                        ctx.fillStyle = g
                        ctx.fillRect(0, 0, width, height)
                    }
                }
                ColumnLayout {
                    id: banner
                    x: 32; y: 24
                    width: parent.width - 64
                    spacing: 6
                    Cap { text: "Security assessment · confidential"; color: Style.muted; font.letterSpacing: 3 }
                    Text { textFormat: Text.PlainText; text: view.r.title || ""; color: Style.text; font.pixelSize: 32; font.weight: Font.Bold }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 22
                        Repeater {
                            model: [["Date", view.r.date], ["Subnet", view.r.subnet], ["Scanned from", view.r.scannedFrom]]
                            delegate: Text {
                                required property var modelData
                                textFormat: Text.StyledText
                                text: "<b>" + modelData[0] + "</b>&nbsp; " + String(modelData[1] || "").replace(/&/g, "&amp;").replace(/</g, "&lt;")
                                color: Style.muted
                                font.pixelSize: 14
                            }
                        }
                    }
                }
            }

            // Stat cards.
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                Repeater {
                    model: [
                        { cap: "Overall posture", value: view.r.posture || "", color: view.levelColor(view.r.level) },
                        { cap: "Devices found", value: String(view.r.deviceCount || 0), color: Style.text },
                        { cap: "High-priority issues", value: String((view.r.critical || 0) + (view.r.high || 0)),
                          color: (view.r.critical || 0) + (view.r.high || 0) > 0 ? Style.severityColor("high") : Style.text },
                        { cap: "Medium / low", value: (view.r.medium || 0) + "  /  " + (view.r.low || 0), color: Style.text }
                    ]
                    delegate: Rectangle {
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        implicitHeight: 92
                        radius: 10
                        color: Style.surface
                        border.color: Style.border
                        ColumnLayout {
                            x: 16; y: 14
                            width: parent.width - 32
                            spacing: 6
                            Cap { text: modelData.cap }
                            Text { textFormat: Text.PlainText; text: modelData.value; color: modelData.color; font.pixelSize: 28; font.weight: Font.Bold }
                        }
                    }
                }
            }

            // 1 · Executive summary.
            SectionHead { text: "1 · Executive summary" }
            Text {
                Layout.fillWidth: true
                textFormat: Text.StyledText   // our own <b> around escaped text
                text: view.r.summary || ""
                color: Style.text
                font.pixelSize: 15
                lineHeight: 1.35
                wrapMode: Text.Wrap
            }

            ColumnLayout {
                Layout.fillWidth: true
                visible: (view.r.findings || []).length > 0
                spacing: 0
                RowLayout {
                    Layout.fillWidth: true
                    Layout.bottomMargin: 6
                    spacing: 12
                    Cap { Layout.preferredWidth: 34; Layout.minimumWidth: 34; Layout.maximumWidth: 34; text: "#" }
                    Cap { Layout.fillWidth: true; text: "Finding" }
                    Cap { Layout.preferredWidth: 220; Layout.minimumWidth: 220; Layout.maximumWidth: 220; text: "Device" }
                    Cap { Layout.preferredWidth: 90; Layout.minimumWidth: 90; Layout.maximumWidth: 90; text: "Severity" }
                }
                Rectangle { Layout.fillWidth: true; implicitHeight: 2; color: Style.text; opacity: 0.8 }
                Repeater {
                    model: view.r.findings || []
                    delegate: Rectangle {
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        implicitHeight: Math.max(40, rowLayout.implicitHeight + 16)
                        color: rowMouse.containsMouse ? Style.raised : index % 2 ? Qt.rgba(1, 1, 1, 0.025) : "transparent"
                        RowLayout {
                            id: rowLayout
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            spacing: 12
                            Text { Layout.preferredWidth: 26; Layout.minimumWidth: 26; Layout.maximumWidth: 26; textFormat: Text.PlainText; text: modelData.id; color: Style.muted; font.pixelSize: 13 }
                            Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: modelData.title; color: Style.text; font.pixelSize: 13; wrapMode: Text.Wrap }
                            Text { Layout.preferredWidth: 220; Layout.minimumWidth: 220; Layout.maximumWidth: 220; textFormat: Text.PlainText; text: modelData.device; color: Style.text; font.pixelSize: 13; wrapMode: Text.Wrap }
                            Item {
                                Layout.preferredWidth: 90
                                Layout.minimumWidth: 90
                                Layout.maximumWidth: 90
                                implicitHeight: 20
                                Pill { sev: modelData.severity; label: modelData.severityLabel }
                            }
                        }
                        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Style.border }
                        MouseArea {
                            id: rowMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                const card = detailRepeater.itemAt(index)
                                if (card)
                                    view.contentY = Math.min(card.mapToItem(page, 0, 0).y + page.y - 16, view.contentHeight - view.height)
                            }
                        }
                    }
                }
            }

            // What's already done right.
            Rectangle {
                Layout.fillWidth: true
                Layout.topMargin: 6
                visible: (view.r.good || []).length > 0
                implicitHeight: goodCol.implicitHeight + 28
                radius: 8
                color: Qt.rgba(Style.good.r, Style.good.g, Style.good.b, 0.08)
                border.color: Qt.rgba(Style.good.r, Style.good.g, Style.good.b, 0.25)
                Rectangle { width: 4; height: parent.height; radius: 2; color: Style.good }
                ColumnLayout {
                    id: goodCol
                    x: 22; y: 14
                    width: parent.width - 40
                    spacing: 6
                    Text { textFormat: Text.PlainText; text: "✓ What's already done right"; color: Style.good; font.pixelSize: 16; font.weight: Font.Bold }
                    Repeater {
                        model: view.r.good || []
                        delegate: Text {
                            required property var modelData
                            Layout.fillWidth: true
                            textFormat: Text.StyledText
                            text: "•&nbsp; <b>" + modelData.label.replace(/&/g, "&amp;").replace(/</g, "&lt;") + ":</b> "
                                  + modelData.text.replace(/&/g, "&amp;").replace(/</g, "&lt;")
                            color: Style.text
                            font.pixelSize: 14
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }

            // 2 · Device inventory.
            SectionHead { text: "2 · Device inventory" }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                RowLayout {
                    Layout.fillWidth: true
                    Layout.bottomMargin: 6
                    spacing: 12
                    Cap { Layout.preferredWidth: 110; Layout.minimumWidth: 110; Layout.maximumWidth: 110; text: "IP" }
                    Cap { Layout.preferredWidth: 230; Layout.minimumWidth: 230; Layout.maximumWidth: 230; text: "Device" }
                    Cap { Layout.preferredWidth: 180; Layout.minimumWidth: 180; Layout.maximumWidth: 180; text: "Vendor (MAC)" }
                    Cap { Layout.fillWidth: true; text: "Open TCP ports" }
                }
                Rectangle { Layout.fillWidth: true; implicitHeight: 2; color: Style.text; opacity: 0.8 }
                Repeater {
                    model: view.r.devices || []
                    delegate: Rectangle {
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        implicitHeight: devRow.implicitHeight + 16
                        color: index % 2 ? Qt.rgba(1, 1, 1, 0.025) : "transparent"
                        RowLayout {
                            id: devRow
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            spacing: 12
                            Text { Layout.preferredWidth: 102; Layout.minimumWidth: 102; Layout.maximumWidth: 102; textFormat: Text.PlainText; text: modelData.short; color: Style.text; font.family: Style.mono; font.pixelSize: 13 }
                            ColumnLayout {
                                Layout.preferredWidth: 230
                                Layout.minimumWidth: 230
                                Layout.maximumWidth: 230
                                spacing: 1
                                Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: modelData.device; color: Style.text; font.pixelSize: 13; font.weight: modelData.unknown ? Font.Bold : Font.Normal; wrapMode: Text.Wrap }
                                Text { Layout.fillWidth: true; visible: modelData.name !== "" && modelData.name !== modelData.device; textFormat: Text.PlainText; text: modelData.name; color: Style.faint; font.pixelSize: 11; elide: Text.ElideRight }
                            }
                            ColumnLayout {
                                Layout.preferredWidth: 180
                                Layout.minimumWidth: 180
                                Layout.maximumWidth: 180
                                spacing: 1
                                Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: modelData.vendor; color: Style.text; font.pixelSize: 13; wrapMode: Text.Wrap }
                                Text { visible: modelData.mac !== ""; textFormat: Text.PlainText; text: modelData.mac; color: Style.faint; font.family: Style.mono; font.pixelSize: 11 }
                            }
                            Text {
                                Layout.fillWidth: true
                                textFormat: Text.StyledText
                                // Risky ports in the severity colour, the rest plain.
                                text: {
                                    let t = modelData.ports.replace(/&/g, "&amp;").replace(/</g, "&lt;")
                                    for (const p of modelData.hot)
                                        t = t.replace(new RegExp("\\b" + p + "\\b"), "<font color='" + Style.severityColor("high") + "'><b>" + p + "</b></font>")
                                    return t
                                }
                                color: Style.text
                                font.family: Style.mono
                                font.pixelSize: 12
                                wrapMode: Text.Wrap
                            }
                        }
                        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Style.border }
                    }
                }
            }

            // 3 · Findings in detail.
            SectionHead { visible: (view.r.findings || []).length > 0; text: "3 · Findings in detail" }
            Repeater {
                id: detailRepeater
                model: view.r.findings || []
                delegate: Rectangle {
                    id: card
                    required property var modelData
                    Layout.fillWidth: true
                    implicitHeight: cardCol.implicitHeight + 28
                    radius: 8
                    color: Style.surface
                    border.color: Style.border
                    Rectangle { width: 5; height: parent.height; radius: 2; color: view.sevColor(card.modelData.severity) }
                    ColumnLayout {
                        id: cardCol
                        x: 22; y: 14
                        width: parent.width - 40
                        spacing: 8
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Text { textFormat: Text.PlainText; text: card.modelData.id; color: Style.muted; font.pixelSize: 17 }
                            Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: card.modelData.title; color: Style.text; font.pixelSize: 17; font.weight: Font.Bold; wrapMode: Text.Wrap }
                            Pill { sev: card.modelData.severity; label: card.modelData.severityLabel }
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: card.modelData.meta !== ""
                            textFormat: Text.PlainText
                            text: card.modelData.meta
                            color: Style.faint
                            font.family: Style.mono
                            font.pixelSize: 12
                            wrapMode: Text.Wrap
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: card.modelData.evidence !== ""
                            textFormat: Text.StyledText
                            text: "<b>Evidence:</b> " + card.modelData.evidence.replace(/&/g, "&amp;").replace(/</g, "&lt;")
                            color: Style.text
                            font.pixelSize: 14
                            lineHeight: 1.3
                            wrapMode: Text.Wrap
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: card.modelData.why !== ""
                            textFormat: Text.StyledText
                            text: "<b>Why it matters:</b> " + card.modelData.why.replace(/&/g, "&amp;").replace(/</g, "&lt;")
                            color: Style.text
                            font.pixelSize: 14
                            lineHeight: 1.3
                            wrapMode: Text.Wrap
                        }
                        Repeater {
                            model: card.modelData.bullets
                            delegate: Text {
                                required property var modelData
                                Layout.fillWidth: true
                                textFormat: Text.PlainText
                                text: "•  " + modelData
                                color: Style.text
                                font.pixelSize: 13
                                wrapMode: Text.Wrap
                            }
                        }
                        ActionButton {
                            visible: card.modelData.checklist
                            text: "Open on the Checklist"
                            onClicked: view.openChecklist()
                        }
                    }
                }
            }

            // 4 · Hardening plan.
            SectionHead { text: "4 · Step-by-step hardening plan" }
            Text { textFormat: Text.PlainText; text: "Work through these in order. Each phase builds on the one before."; color: Style.muted; font.pixelSize: 13 }
            Repeater {
                model: view.r.plan || []
                delegate: ColumnLayout {
                    id: phaseCol
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.topMargin: 10
                    spacing: 0
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 42
                        radius: 8
                        color: Style.raised
                        border.color: Style.border
                        Row {
                            anchors.verticalCenter: parent.verticalCenter
                            x: 16
                            spacing: 10
                            Text { textFormat: Text.PlainText; text: "Phase " + phaseCol.modelData.phase + " · " + phaseCol.modelData.name; color: Style.text; font.pixelSize: 16; font.weight: Font.Bold }
                            Text { anchors.baseline: parent.children[0].baseline; textFormat: Text.PlainText; text: phaseCol.modelData.time; color: Style.muted; font.pixelSize: 13 }
                        }
                    }
                    Repeater {
                        model: phaseCol.modelData.steps
                        delegate: ColumnLayout {
                            id: stepItem
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.topMargin: 14
                            spacing: 8
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 10
                                Rectangle {
                                    implicitWidth: 28; implicitHeight: 28; radius: 14
                                    color: theme.accent
                                    Text { anchors.centerIn: parent; textFormat: Text.PlainText; text: stepItem.modelData.number; color: theme.accentForeground; font.pixelSize: 13; font.weight: Font.Bold }
                                }
                                Text { textFormat: Text.PlainText; text: stepItem.modelData.title; color: Style.text; font.pixelSize: 15; font.weight: Font.Bold }
                                Repeater {
                                    model: stepItem.modelData.refs
                                    delegate: Rectangle {
                                        required property var modelData
                                        implicitWidth: refText.implicitWidth + 10
                                        implicitHeight: 18
                                        radius: 4
                                        color: "transparent"
                                        border.color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.6)
                                        Text { id: refText; anchors.centerIn: parent; textFormat: Text.PlainText; text: modelData; color: theme.accent; font.pixelSize: 10; font.weight: Font.Bold }
                                    }
                                }
                                Pill { visible: stepItem.modelData.biggest; sev: "high"; label: "BIGGEST WIN" }
                                Item { Layout.fillWidth: true }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.leftMargin: 38
                                spacing: 6
                                Prose {
                                    Layout.fillWidth: true
                                    visible: stepItem.modelData.body !== ""
                                    text: stepItem.modelData.body
                                    color: Style.text
                                }
                                Repeater {
                                    model: stepItem.modelData.steps
                                    delegate: Text {
                                        required property var modelData
                                        required property int index
                                        Layout.fillWidth: true
                                        textFormat: Text.PlainText
                                        text: (index + 1) + ".  " + modelData
                                        color: Style.text
                                        font.pixelSize: 14
                                        wrapMode: Text.Wrap
                                    }
                                }
                                Repeater {
                                    model: stepItem.modelData.bullets
                                    delegate: Text {
                                        required property var modelData
                                        Layout.fillWidth: true
                                        textFormat: Text.PlainText
                                        text: "•  " + modelData
                                        color: Style.text
                                        font.pixelSize: 14
                                        wrapMode: Text.Wrap
                                    }
                                }
                                Code { visible: stepItem.modelData.code !== ""; code: stepItem.modelData.code }
                                Text {
                                    Layout.fillWidth: true
                                    visible: stepItem.modelData.codeNote !== ""
                                    textFormat: Text.PlainText
                                    text: stepItem.modelData.codeNote
                                    color: Style.muted
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                }
                                Rectangle {
                                    Layout.fillWidth: true
                                    visible: stepItem.modelData.callout !== ""
                                    implicitHeight: calloutText.implicitHeight + 24
                                    radius: 8
                                    color: Qt.rgba(Style.warn.r, Style.warn.g, Style.warn.b, 0.1)
                                    border.color: Qt.rgba(Style.warn.r, Style.warn.g, Style.warn.b, 0.35)
                                    Text {
                                        id: calloutText
                                        x: 14; y: 12
                                        width: parent.width - 28
                                        textFormat: Text.PlainText
                                        text: stepItem.modelData.callout
                                        color: Style.text
                                        font.pixelSize: 13
                                        wrapMode: Text.Wrap
                                    }
                                }
                                ActionButton {
                                    visible: stepItem.modelData.key === "watch"
                                    text: "Open the New-device watch"
                                    onClicked: view.openScan()
                                }
                            }
                            Rectangle { Layout.fillWidth: true; Layout.topMargin: 6; implicitHeight: 1; color: Style.border; opacity: 0.6 }
                        }
                    }
                }
            }

            // 5 · Scope and limitations.
            SectionHead { text: "5 · Scope and limitations" }
            Repeater {
                model: view.r.limitations || []
                delegate: Text {
                    required property var modelData
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    text: "•  " + modelData
                    color: Style.muted
                    font.pixelSize: 13
                    wrapMode: Text.Wrap
                }
            }
            Rectangle { Layout.fillWidth: true; Layout.topMargin: 12; implicitHeight: 1; color: Style.border }
            Text {
                textFormat: Text.PlainText
                text: (view.r.title || "") + " · " + (view.r.date || "") + " · Contains internal network details. Keep private."
                color: Style.faint
                font.pixelSize: 12
            }
        }
    }
}
