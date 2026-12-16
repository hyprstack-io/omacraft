import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import Omacraft

// REKTify Setup: whether REKTify is here to run, where its icon lives (the
// omacraft.rektify bar widget, the side dock), its accent, and REKTify for
// Firefox. It has no sidebar entry: the Setup button in the REKTify page's
// header opens it, and Open REKTify (O) goes back.
Item {
    id: page

    property bool active: false
    property bool keysFree: false
    signal openPage(string name)

    readonly property string pluginId: "omacraft.rektify"
    readonly property string command: "omacraft rektify"
    readonly property var info: plugins.plugins.find(p => p.id === pluginId) || ({})
    readonly property bool pluginInstalled: info.installed === true
    readonly property bool pluginOn: info.enabled === true
    readonly property var lanes: ["left", "center", "right"]
    readonly property bool onBar: lanes.some(l => (bar.layout[l] || []).some(e => e.id === pluginId))
    readonly property bool dockInstalled: plugins.isInstalled("omacraft.agentdock")
    readonly property bool onDock: (dock.dock || []).some(i => i.type === "cmd" && i.command === command)

    readonly property bool dialogOpen: false
    readonly property var shortcuts: [
        { keys: "O", action: "Open REKTify" },
        { keys: "B", action: "Put the icon on the bar, or take it off" },
        { keys: "D", action: "Put the icon on the side dock, or take it off" }
    ]

    function setOnBar(on) {
        if (on) {
            if (!page.pluginOn)
                plugins.setEnabled(page.pluginId, true);
            // The start of the right side, by the tray, like HyprVYZR's folder.
            if (!page.onBar)
                bar.addWidget(page.pluginId, "right", 0);
            return;
        }
        // From the end of each lane, so the indices stay put.
        for (const lane of page.lanes) {
            const entries = bar.layout[lane] || [];
            for (let i = entries.length - 1; i >= 0; i--)
                if (entries[i].id === page.pluginId)
                    bar.removeWidget(lane, i);
        }
    }
    function setOnDock(on) {
        if (on) {
            if (!page.onDock)
                dock.addCommand("REKTify", "\u{f0565}", page.command);
            return;
        }
        const items = dock.dock || [];
        for (let i = items.length - 1; i >= 0; i--)
            if (items[i].type === "cmd" && items[i].command === page.command)
                dock.removeItem(i);
    }

    readonly property bool keys: active && keysFree
    Shortcut { sequence: "O"; context: Qt.ApplicationShortcut; enabled: page.keys; onActivated: page.openPage("rektify") }
    Shortcut { sequence: "B"; context: Qt.ApplicationShortcut; enabled: page.keys && page.pluginInstalled; onActivated: page.setOnBar(!page.onBar) }
    Shortcut { sequence: "D"; context: Qt.ApplicationShortcut; enabled: page.keys && page.dockInstalled; onActivated: page.setOnDock(!page.onDock) }

    // Only asked whether the package is here; it builds nothing until active.
    RektifyHost { id: probe; visible: false }

    ScrollView {
        id: scroll
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: scroll.availableWidth
            spacing: 16

            Item { implicitHeight: 8 }

            PageHeader {
                Layout.leftMargin: 28
                Layout.rightMargin: 28
                title: "REKTify Setup"
                subtitle: "REKTify runs on its own page in OmaCraft. Give it an icon on the bar or the side dock, if you like."
                glyph: "\u{f0565}"
                AccentButton { text: "Open REKTify"; onClicked: page.openPage("rektify") }
            }

            MessageBar {
                Layout.leftMargin: 28
                Layout.rightMargin: 28
                Layout.fillWidth: true
                error: bar.error || dock.error || ""
                onDismissed: { bar.dismissMessages(); dock.dismissMessages(); }
            }

            // ------------------------------------------------ the package
            Card {
                Layout.leftMargin: 28
                Layout.rightMargin: 28
                Layout.fillWidth: true
                implicitHeight: pkgCol.implicitHeight + 32
                ColumnLayout {
                    id: pkgCol
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 8
                    SectionLabel { text: "REKTify" }
                    RowLayout {
                        spacing: 10
                        Rectangle {
                            width: 9; height: 9; radius: 5
                            color: probe.installed ? theme.success : theme.danger
                        }
                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            color: theme.text
                            text: probe.installed
                                  ? "REKTify's administrator helper and link scanner are installed with OmaCraft, under OmaCraft's polkit policy."
                                  : "REKTify's helper isn't installed yet (not found: " + probe.missing + "). Install OmaCraft (bin/install from a checkout) to add it."
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: theme.textMuted
                        font.pixelSize: 12
                        text: "Audits only read. Nothing on the system changes until you approve a fix, and each fix can be reverted. "
                              + "REKTify's own window (the rektify command) keeps working beside this page and shares its state."
                    }
                }
            }

            // ------------------------------------------------ the icon
            NotInstalled {
                Layout.leftMargin: 28
                Layout.rightMargin: 28
                visible: !page.pluginInstalled
                pluginId: page.pluginId
                what: "REKTify's bar icon is the omacraft.rektify plugin: a shield that opens REKTify in OmaCraft."
            }

            Card {
                Layout.leftMargin: 28
                Layout.rightMargin: 28
                Layout.fillWidth: true
                implicitHeight: placeCol.implicitHeight + 32
                ColumnLayout {
                    id: placeCol
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 12
                    SectionLabel { text: "Where REKTify's icon lives" }
                    SwitchRow {
                        label: "On the bar"
                        hint: page.pluginInstalled
                              ? "REKTify's shield at the start of the bar's right side. Clicking it opens REKTify here. Move it on the Main Bar page."
                              : "Install the bar icon above first."
                        checked: page.onBar
                        enabled: page.pluginInstalled
                        onToggled: on => page.setOnBar(on)
                    }
                    SwitchRow {
                        label: "On the side dock"
                        hint: page.dockInstalled ? "A REKTify icon on the dock that opens REKTify here." : "Install the Side Dock to put REKTify on it."
                        checked: page.onDock
                        enabled: page.dockInstalled
                        onToggled: on => page.setOnDock(on)
                    }
                }
            }

            // ------------------------------------------------ the look
            Card {
                Layout.leftMargin: 28
                Layout.rightMargin: 28
                Layout.fillWidth: true
                implicitHeight: lookCol.implicitHeight + 32
                ColumnLayout {
                    id: lookCol
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 12
                    SectionLabel { text: "Look" }
                    SwitchRow {
                        label: "Omarchy theme accent"
                        hint: "Off: REKTify's own Gruvbox green. On: the accent of the Omarchy theme in use, following every change. Shift+T on the REKTify page flips it too."
                        checked: probe.followOmarchy
                        onToggled: on => probe.followOmarchy = on
                    }
                }
            }

            // ------------------------------------------------ Firefox
            Card {
                Layout.leftMargin: 28
                Layout.rightMargin: 28
                Layout.fillWidth: true
                implicitHeight: ffCol.implicitHeight + 32
                ColumnLayout {
                    id: ffCol
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 8
                    SectionLabel { text: "REKTify for Firefox" }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: theme.text
                        text: "A REKTify button beside Firefox's address bar opens a search field: type or paste a link and REKTify scans it before anything loads, "
                              + "then shows the report. The last 10 scans stay listed, each opening into its full report. It can also hold every page until it's been scanned."
                    }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: theme.textMuted
                        font.pixelSize: 12
                        text: "It uses the same scanner as this page, on this machine. Install it from ~/Projects/rektify-ff with ./install.sh."
                    }
                }
            }

            Item { implicitHeight: 24 }
        }
    }
}
