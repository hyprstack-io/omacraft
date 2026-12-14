import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "."

// The whole REKTify app as one Item: Main.qml shows it in REKTify's own
// window, and OmaCraft hosts the same file on its REKTify page (embedded).
Item {
    id: win

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.background: Style.bg

    // embedded: inside another app's window. Shortcuts then only reach this
    // window, only while the page is showing (active), and Q doesn't quit.
    property bool embedded: false
    property bool active: true
    readonly property int shortcutContext: embedded ? Qt.WindowShortcut : Qt.ApplicationShortcut

    Rectangle { anchors.fill: parent; color: Style.bg }

    property string view: "report"   // report, checklist, findings, lynis, links, network
    // A host (OmaCraft) can put its own settings button beside Audit.
    property string setupLabel: ""
    signal setupRequested()
    property alias netSection: networkPane.section
    property string currentId: ""
    property string lastRevertedId: ""
    property bool auditing: false
    readonly property bool dialogOpen: fixDialog.visible || fixAllDialog.visible || logDialog.visible || quitDialog.visible
                                       || planDialog.visible || restoreDialog.visible || baselineDialog.visible
                                       || wazuhSetupDialog.visible
    readonly property bool keysEnabled: active && !dialogOpen && !help.visible
    // Typing in a text field mustn't trigger single-key shortcuts.
    readonly property var focusItem: Window.activeFocusItem
    readonly property bool letterKeys: keysEnabled && !(focusItem && focusItem.hasOwnProperty("selectByMouse") && focusItem.hasOwnProperty("placeholderText"))
    readonly property bool hubView: view === "checklist" || view === "links" || view === "report"
    readonly property var counts: hubView ? hub.counts : backend.counts

    function select(row) {
        const id = backend.findings.idAt(row)
        if (id) {
            currentId = id
            list.currentIndex = row
        }
    }
    function move(step) {
        if (list.count > 0)
            select(Math.max(0, Math.min(list.count - 1, list.currentIndex + step)))
    }
    function openCheck(id) {
        view = "findings"
        if (backend.findings.indexOf(id) < 0)
            backend.findings.filter = "all"
        currentId = id
        list.currentIndex = backend.findings.indexOf(id)
    }
    // For REKTIFY_DIALOG=rules screenshots.
    function demoRules() {
        view = "network"
        networkPane.prefillRule({ proto: "tcp", port: 5432 })
        networkPane.generateRules()
    }
    function openWazuhSetup() {
        wazuhSetupDialog.open()
    }
    function openFixAll() {
        if (backend.busy)
            return
        if (hubView)
            planDialog.open()
        else if (backend.audited)
            fixAllDialog.open()
    }
    // H: scan for rootkits, or install rkhunter first.
    function huntRootkits() {
        if (backend.busy)
            return
        if (!backend.rkhunterInstalled) {
            logDialog.heading = "Installing rkhunter"
            backend.installRkhunter()
            logDialog.open()
            return
        }
        view = "checklist"
        backend.runRkhunter()
    }
    function auditAll(privileged) {
        backend.runAudit(privileged)
        hub.refresh()
    }
    function askRestore(key) {
        const d = hub.details(key)
        if (d.action !== "restore" || backend.busy)
            return
        restoreDialog.path = d.path
        restoreDialog.open()
    }
    function askFix(id) {
        const d = backend.details(id)
        if (!d.hasFix || backend.busy)
            return
        fixDialog.checkId = id
        fixDialog.open()
    }
    function revert(id) {
        if (backend.busy || !backend.details(id).hasBackup)
            return
        lastRevertedId = id
        logDialog.heading = "Reverted"
        backend.revertFix(id)
        logDialog.open()
    }

    // The list resets whenever results arrive; keep the same check selected.
    Connections {
        target: backend.findings
        function onModelReset() {
            const row = backend.findings.indexOf(win.currentId)
            if (row >= 0) {
                list.currentIndex = row
                list.positionViewAtIndex(row, ListView.Contain)
            }
            else if (list.count > 0)
                win.select(0)
            else
                win.currentId = ""
        }
    }
    Connections {
        target: backend
        function onBusyChanged() {
            // A fresh audit starts at the worst finding.
            if (backend.busy) {
                win.auditing = backend.activity === "audit"
            } else if (win.auditing) {
                win.auditing = false
                backend.findings.filter = "attention"
                win.select(0)
                list.positionViewAtBeginning()
            }
            if (backend.busy && ["fix", "restore", "baseline"].includes(backend.activity) && !logDialog.visible) {
                logDialog.heading = backend.activity === "fix" ? "Fix log" : backend.activity === "restore" ? "Restore log" : "rkhunter baseline"
                logDialog.open()
            }
        }
        function onOperationFinished(kind, success) {
            if (kind === "fix")
                logDialog.heading = success ? "Fix applied" : "Some fixes failed"
            else if (kind === "revert")
                logDialog.heading = success ? "Fix reverted" : "Revert failed"
            else if (kind === "install")
                logDialog.heading = success ? "Lynis installed" : "Install failed"
            else if (kind === "install-rkhunter")
                logDialog.heading = success ? "rkhunter installed · press H to scan" : "Install failed"
            else if (kind === "baseline")
                logDialog.heading = success ? "Baseline recorded" : "Baseline not updated"
            else if (kind === "restore")
                logDialog.heading = success ? "Files restored" : "Some files weren't restored"
        }
    }

    Shortcut { sequence: "?"; context: win.shortcutContext; enabled: win.active; onActivated: help.visible = !help.visible }
    Shortcut {
        sequence: "Q"; context: win.shortcutContext; enabled: !win.embedded && !win.dialogOpen && win.letterKeys
        onActivated: backend.busy ? quitDialog.open() : Qt.quit()
    }
    Shortcut { sequence: "Space"; context: win.shortcutContext; enabled: win.letterKeys && !backend.busy; onActivated: win.auditAll(true) }
    Shortcut { sequence: "Shift+Space"; context: win.shortcutContext; enabled: win.letterKeys && !backend.busy; onActivated: win.auditAll(false) }
    Shortcut { sequences: ["J", "Down"]; context: win.shortcutContext; enabled: win.keysEnabled && win.view === "findings"; onActivated: win.move(1) }
    Shortcut { sequences: ["K", "Up"]; context: win.shortcutContext; enabled: win.keysEnabled && win.view === "findings"; onActivated: win.move(-1) }
    Shortcut { sequences: ["J", "Down"]; context: win.shortcutContext; enabled: win.keysEnabled && win.view === "checklist"; onActivated: checklistPane.move(1) }
    Shortcut { sequences: ["K", "Up"]; context: win.shortcutContext; enabled: win.keysEnabled && win.view === "checklist"; onActivated: checklistPane.move(-1) }
    Shortcut { sequences: ["Return", "Enter"]; context: win.shortcutContext; enabled: win.keysEnabled && win.view === "findings"; onActivated: win.askFix(win.currentId) }
    Shortcut { sequences: ["Return", "Enter"]; context: win.shortcutContext; enabled: win.keysEnabled && win.view === "checklist"; onActivated: checklistPane.act() }
    Shortcut {
        sequence: "F"; context: win.shortcutContext; enabled: win.letterKeys && !backend.busy && (backend.audited || win.hubView)
        onActivated: win.openFixAll()
    }
    Shortcut { sequence: "C"; context: win.shortcutContext; enabled: win.letterKeys; onActivated: win.view = "checklist" }
    Shortcut { sequence: "N"; context: win.shortcutContext; enabled: win.letterKeys; onActivated: win.view = "network" }
    Shortcut { sequence: "P"; context: win.shortcutContext; enabled: win.letterKeys; onActivated: win.view = "report" }
    Shortcut { sequence: "G"; context: win.shortcutContext; enabled: win.letterKeys && !report.running && win.view === "report"; onActivated: reportView.generate(false) }
    Shortcut { sequence: "S"; context: win.shortcutContext; enabled: win.letterKeys; onActivated: { win.view = "links"; linksPane.focusUrl() } }
    Shortcut { sequence: "R"; context: win.shortcutContext; enabled: win.letterKeys && !hub.loading; onActivated: hub.refresh() }
    Shortcut { sequence: "M"; context: win.shortcutContext; enabled: win.keysEnabled && win.view === "checklist"; onActivated: checklistPane.toggleReviewed() }
    Shortcut { sequences: [StandardKey.Undo]; context: win.shortcutContext; enabled: win.keysEnabled; onActivated: win.revert(win.currentId) }
    Shortcut {
        sequences: [StandardKey.Redo]; context: win.shortcutContext; enabled: win.keysEnabled && win.lastRevertedId !== ""
        onActivated: win.askFix(win.lastRevertedId)
    }
    Shortcut { sequence: "1"; context: win.shortcutContext; enabled: win.letterKeys; onActivated: { win.view = "findings"; backend.findings.filter = "attention" } }
    Shortcut { sequence: "2"; context: win.shortcutContext; enabled: win.letterKeys; onActivated: { win.view = "findings"; backend.findings.filter = "passed" } }
    Shortcut { sequence: "3"; context: win.shortcutContext; enabled: win.letterKeys; onActivated: { win.view = "findings"; backend.findings.filter = "other" } }
    Shortcut { sequence: "4"; context: win.shortcutContext; enabled: win.letterKeys; onActivated: { win.view = "findings"; backend.findings.filter = "all" } }
    Shortcut { sequence: "T"; context: win.shortcutContext; enabled: win.letterKeys; onActivated: win.view = win.view === "findings" ? "lynis" : "findings" }
    Shortcut {
        sequence: "L"; context: win.shortcutContext; enabled: win.letterKeys && !backend.busy
        onActivated: { win.view = "lynis"; backend.runLynis(true) }
    }
    Shortcut {
        sequence: "I"; context: win.shortcutContext; enabled: win.letterKeys && !backend.busy && !backend.lynisInstalled
        onActivated: { logDialog.heading = "Installing Lynis"; backend.installLynis(); logDialog.open() }
    }
    Shortcut { sequence: "H"; context: win.shortcutContext; enabled: win.letterKeys && !backend.busy; onActivated: win.huntRootkits() }
    Shortcut { sequence: "Shift+T"; context: win.shortcutContext; enabled: win.letterKeys; onActivated: theme.followOmarchy = !theme.followOmarchy }
    Shortcut { sequence: "E"; context: win.shortcutContext; enabled: win.letterKeys && backend.audited; onActivated: backend.exportReport() }
    Shortcut { sequence: "Escape"; context: win.shortcutContext; enabled: win.keysEnabled; onActivated: report.running ? report.stop() : backend.cancel() }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Header: score, counts, and the main actions.
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 104
            color: Style.surface

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 24
                anchors.rightMargin: 20
                spacing: 20

                ScoreRing { score: backend.score; tint: theme.accent }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 160
                    spacing: 4
                    Text { text: "REKTify"; color: Style.text; font.pixelSize: 22; font.weight: Font.Bold }
                    Text {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        text: win.view === "report"
                              ? (report.hasReport ? "System and network report · " + report.report.posture + " posture · " + report.report.date
                                                  : "System and network report · not generated yet")
                              : win.hubView
                              ? "One checklist: hardening, Wazuh, CVEs, rootkits, links and email"
                              : backend.audited
                              ? "Audited " + backend.auditedAt + (backend.privileged ? "" : " · without administrator rights")
                              : backend.checkCount + " checks modeled on Lynis and Wazuh SCA · not audited yet"
                        color: Style.muted
                        font.pixelSize: 13
                    }
                    Text {
                        visible: backend.fromSourceTree && !win.embedded
                        text: "Running from the source tree"
                        color: Style.faint
                        font.pixelSize: 11
                    }
                }

                Repeater {
                    model: [
                        { key: "critical", label: "Critical" },
                        { key: "high", label: "High" },
                        { key: "medium", label: "Medium" },
                        { key: "low", label: "Low" },
                        { key: "pass", label: "Passed" }
                    ]
                    delegate: ColumnLayout {
                        required property var modelData
                        visible: win.hubView ? modelData.key !== "pass" : backend.audited
                        spacing: 0
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: win.counts[modelData.key] || 0
                            color: (win.counts[modelData.key] || 0) === 0 ? Style.faint
                                   : modelData.key === "pass" ? Style.good : Style.severityColor(modelData.key)
                            font.pixelSize: 22
                            font.weight: Font.Bold
                        }
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: modelData.label
                            color: Style.muted
                            font.pixelSize: 11
                        }
                    }
                }

                Item { implicitWidth: 8 }

                ActionButton {
                    text: backend.audited ? "Audit again" : "Audit"
                    hint: "Space"
                    primary: !backend.audited || (win.counts.fixable || 0) === 0
                    enabled: !backend.busy
                    onClicked: win.auditAll(true)
                }
                ActionButton {
                    visible: win.setupLabel !== ""
                    text: win.setupLabel
                    onClicked: win.setupRequested()
                }
                ActionButton {
                    visible: backend.audited || win.hubView
                    text: (win.counts.fixable || 0) > 0 ? "Fix " + win.counts.fixable + "…" : "Fix…"
                    hint: "F"
                    primary: (win.counts.fixable || 0) > 0
                    enabled: !backend.busy
                    onClicked: win.openFixAll()
                }
                ActionButton { text: "Export"; hint: "E"; visible: backend.audited; onClicked: backend.exportReport() }
                ActionButton { text: "?"; onClicked: help.visible = true }
            }
        }

        ProgressBar {
            Layout.fillWidth: true
            visible: backend.busy
            indeterminate: backend.progress === 0 || backend.activity === "lynis"
            value: backend.progress
        }

        // Errors and notices from the backend.
        Rectangle {
            Layout.fillWidth: true
            visible: backend.message !== ""
            implicitHeight: messageText.implicitHeight + 20
            color: backend.messageIsError ? Qt.rgba(1, 0.36, 0.42, 0.14) : Qt.rgba(1, 1, 1, 0.05)
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 24
                anchors.rightMargin: 12
                Text {
                    id: messageText
                    Layout.fillWidth: true
                    text: backend.message
                    color: backend.messageIsError ? Style.bad : Style.text
                    wrapMode: Text.Wrap
                    font.pixelSize: 13
                }
                ActionButton {
                    text: "✕"
                    onClicked: backend.dismissMessage()
                    background: Item {}
                }
            }
        }

        // Findings / Lynis switcher with the filters.
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 48
            color: Style.bg
            border.color: Style.border
            border.width: 0

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                spacing: 4

                TabButton {
                    text: "Report" + (report.running ? "  …" : "")
                    checked: win.view === "report"
                    checkable: false
                    width: implicitWidth
                    onClicked: win.view = "report"
                }
                TabButton {
                    text: "Checklist" + ((hub.counts.open || 0) > 0 ? "  " + hub.counts.open : "")
                    checked: win.view === "checklist"
                    checkable: false
                    width: implicitWidth
                    onClicked: win.view = "checklist"
                }
                Rectangle { implicitWidth: 1; implicitHeight: 22; color: Style.border; Layout.leftMargin: 6; Layout.rightMargin: 6 }
                Text { text: "Hardening"; color: Style.faint; font.pixelSize: 11; font.capitalization: Font.AllUppercase; font.letterSpacing: 0.6; rightPadding: 2 }
                Repeater {
                    model: [
                        { view: "findings", filter: "attention", label: "Needs attention", count: (backend.counts.fail || 0) + (backend.counts.error || 0) + (backend.counts.root || 0) },
                        { view: "findings", filter: "passed", label: "Passed", count: backend.counts.pass || 0 },
                        { view: "findings", filter: "other", label: "Other", count: (backend.counts.na || 0) + (backend.counts.pending || 0) },
                        { view: "findings", filter: "all", label: "All", count: backend.checkCount },
                        { view: "lynis", filter: "", label: "Lynis", count: -1 }
                    ]
                    delegate: TabButton {
                        required property var modelData
                        required property int index
                        readonly property bool active: win.view === modelData.view && (modelData.view === "lynis" || backend.findings.filter === modelData.filter)
                        text: modelData.label + (modelData.count >= 0 && backend.audited ? "  " + modelData.count : "")
                        checked: active
                        checkable: false
                        width: implicitWidth
                        onClicked: {
                            win.view = modelData.view
                            if (modelData.filter)
                                backend.findings.filter = modelData.filter
                        }
                    }
                }
                Rectangle { implicitWidth: 1; implicitHeight: 22; color: Style.border; Layout.leftMargin: 6; Layout.rightMargin: 6 }
                TabButton {
                    text: "Links && Email"
                    checked: win.view === "links"
                    checkable: false
                    width: implicitWidth
                    onClicked: win.view = "links"
                }
                TabButton {
                    text: "Network"
                    checked: win.view === "network"
                    checkable: false
                    width: implicitWidth
                    onClicked: win.view = "network"
                }
                Item { Layout.fillWidth: true }
                Text {
                    visible: backend.busy
                    Layout.maximumWidth: 460
                    text: backend.statusText
                    color: Style.muted
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Style.border }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: ({ findings: 0, lynis: 1, checklist: 2, links: 3, network: 4, report: 5 })[win.view]

            Item {
                // Before the first audit there is nothing to list yet.
                ColumnLayout {
                    anchors.centerIn: parent
                    width: Math.min(560, parent.width - 64)
                    visible: !backend.audited && !backend.busy
                    spacing: 14
                    Text {
                        Layout.fillWidth: true
                        text: "Check this system's security"
                        color: Style.text
                        font.pixelSize: 26
                        font.weight: Font.DemiBold
                        horizontalAlignment: Text.AlignHCenter
                    }
                    Prose {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        color: Style.muted
                        text: "REKTify inspects the kernel, network, accounts, SSH, firewall, packages, files, and logging against controls drawn from Lynis and the CIS benchmarks Wazuh audits with. Each finding comes with step-by-step instructions, and most can be fixed for you once you approve.\n\nThe audit only reads. Nothing changes until you apply a fix."
                    }
                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 10
                        ActionButton { text: "Audit"; hint: "Space"; primary: true; onClicked: backend.runAudit(true) }
                        ActionButton { text: "Without admin rights"; hint: "Shift+Space"; onClicked: backend.runAudit(false) }
                    }
                }

                RowLayout {
                    anchors.fill: parent
                    spacing: 0
                    visible: backend.audited || backend.busy

                    ListView {
                        id: list
                        Layout.preferredWidth: Math.max(340, Math.min(460, win.width * 0.36))
                        Layout.fillHeight: true
                        clip: true
                        model: backend.findings
                        currentIndex: -1
                        boundsBehavior: Flickable.StopAtBounds
                        highlightMoveDuration: 0
                        ScrollBar.vertical: ScrollBar {}

                        delegate: Rectangle {
                            id: row
                            required property int index
                            required property string checkId
                            required property string title
                            required property string category
                            required property string severity
                            required property string status
                            required property bool hasFix
                            readonly property bool current: checkId === win.currentId
                            width: list.width
                            height: 62
                            color: current ? Style.raised : mouse.containsMouse ? Qt.rgba(1, 1, 1, 0.025) : "transparent"

                            Rectangle {
                                width: 3; height: parent.height
                                color: row.current ? theme.accent : "transparent"
                            }
                            Rectangle {
                                x: 18
                                anchors.verticalCenter: parent.verticalCenter
                                width: 9; height: 9; radius: 5
                                color: Style.statusColor(row.status, row.severity)
                            }
                            ColumnLayout {
                                x: 38
                                width: parent.width - 52
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 3
                                Text {
                                    Layout.fillWidth: true
                                    text: row.title
                                    color: row.status === "na" ? Style.muted : Style.text
                                    font.pixelSize: 14
                                    elide: Text.ElideRight
                                }
                                RowLayout {
                                    spacing: 8
                                    Text {
                                        text: row.status === "fail" ? row.severity : Style.statusLabel(row.status)
                                        color: Style.statusColor(row.status, row.severity)
                                        font.pixelSize: 11
                                        font.weight: Font.DemiBold
                                        font.capitalization: row.status === "fail" ? Font.AllUppercase : Font.MixedCase
                                    }
                                    Text { text: row.category; color: Style.faint; font.pixelSize: 11 }
                                    Text {
                                        visible: row.hasFix && row.status === "fail"
                                        text: "· auto-fix"
                                        color: theme.accent
                                        font.pixelSize: 11
                                    }
                                }
                            }
                            Rectangle { anchors.bottom: parent.bottom; x: 16; width: parent.width - 16; height: 1; color: Style.border; opacity: 0.5 }
                            MouseArea {
                                id: mouse
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: win.select(row.index)
                                onDoubleClicked: win.askFix(row.checkId)
                            }
                        }

                        Text {
                            anchors.centerIn: parent
                            visible: list.count === 0 && backend.audited
                            text: backend.findings.filter === "attention" ? "Nothing needs attention. 🎉" : "Nothing here."
                            color: Style.muted
                            font.pixelSize: 15
                        }
                    }

                    Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: Style.border }

                    DetailPane {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        checkId: win.currentId
                        onApplyRequested: id => win.askFix(id)
                        onRevertRequested: id => win.revert(id)
                    }
                }
            }

            LynisPane {
                onOpenCheck: id => win.openCheck(id)
            }

            ChecklistPane {
                id: checklistPane
                onFixRequested: id => win.askFix(id)
                onRestoreRequested: key => win.askRestore(key)
                onOpenCheck: id => win.openCheck(id)
                onPlanRequested: win.openFixAll()
                onHuntRequested: win.huntRootkits()
                onBaselineRequested: if (!backend.busy) baselineDialog.open()
                onWazuhSetupRequested: wazuhSetupDialog.open()
                onRuleRequested: spec => { win.view = "network"; networkPane.prefillRule(spec) }
                onNetworkRequested: section => { win.view = "network"; networkPane.section = section }
            }

            LinksPane { id: linksPane }

            NetworkPane { id: networkPane; shown: win.view === "network" }

            ReportView {
                id: reportView
                onOpenChecklist: win.view = "checklist"
                onOpenScan: { win.view = "network"; networkPane.section = "scan" }
            }
        }
    }

    FixDialog { id: fixDialog }
    FixAllDialog { id: fixAllDialog }
    LogDialog { id: logDialog }
    PlanDialog { id: planDialog }

    AppDialog {
        id: restoreDialog
        property string path
        title: "Restore this file from its package?"
        width: Math.min(640, Overlay.overlay ? Overlay.overlay.width - 80 : 640)
        actions: [
            ActionButton { text: "Cancel"; hint: "Esc"; onClicked: restoreDialog.reject() },
            ActionButton {
                text: "Restore as root"
                primary: true
                onClicked: { restoreDialog.close(); backend.restoreFiles([restoreDialog.path]) }
            }
        ]
        Text { Layout.fillWidth: true; text: restoreDialog.path; color: Style.text; font.family: Style.mono; font.pixelSize: 13; wrapMode: Text.WrapAnywhere }
        Prose {
            Layout.fillWidth: true
            color: Style.muted
            text: "REKTify finds the package that owns this file and reinstalls it at the version you have now, from pacman's cache or, if that exact version is still there, the mirrors. It never upgrades the package on its own. The changed file is kept in /var/lib/rektify/restored/ so you can look at it later."
        }
    }

    WazuhSetupDialog { id: wazuhSetupDialog }

    AppDialog {
        id: baselineDialog
        title: "Record rkhunter's baseline?"
        width: 560
        actions: [
            ActionButton { text: "Cancel"; hint: "Esc"; onClicked: baselineDialog.reject() },
            ActionButton {
                text: "Record as root"
                primary: true
                onClicked: { baselineDialog.close(); backend.updateRkhunterBaseline() }
            }
        ]
        Prose {
            Layout.fillWidth: true
            color: Style.muted
            text: "rkhunter --propupd records how every system binary it watches looks right now, and later scans warn when one changes. Anything already tampered with becomes part of the baseline, so do this right after a system upgrade, on a machine you trust, and after checking that the binaries flagged so far match their packages (the checklist says when pacman confirms them).\n\nThe previous baseline is kept in /var/lib/rektify/rkhunter/."
        }
    }

    AppDialog {
        id: quitDialog
        title: "Quit while the helper is running?"
        width: 500
        actions: [
            ActionButton { text: "Keep open"; hint: "Esc"; onClicked: quitDialog.reject() },
            ActionButton { text: "Quit"; primary: true; onClicked: Qt.quit() }
        ]
        Prose {
            Layout.fillWidth: true
            color: Style.muted
            text: "A " + (backend.activity || "task") + " is still running as root. It keeps going in the background, and a fix it is applying still finishes or rolls back, but you won't see the result here."
        }
    }

    HelpOverlay {
        id: help
        anchors.fill: parent
        visible: false
    }
}
