import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import Omacraft

// REKTify, the whole app, inside OmaCraft: the security checklist, hardening
// checks and fixes, Lynis, Wazuh, CVEs, rootkits, the link and email-header
// scanner and the network section, with REKTify's own tabs and keys. The view
// is REKTify's RektifyView.qml (src/rektify/); RektifyHost gives
// it REKTify's objects. Root work goes through REKTify's helper in /usr/lib/omacraft/rektify.
Item {
    id: page

    property bool active: false
    property bool keysFree: false
    signal openPage(string name)

    // REKTify's letter keys, ?, Esc and Enter are its own while it's showing,
    // so the window's stand down (as they do for the Dotfile Generator).
    readonly property bool capturesKeys: host.view !== null
    readonly property var views: ["report", "checklist", "findings", "lynis", "links", "network"]

    // `omacraft rektify links` opens on that tab; a Network tab
    // (`omacraft rektify ids`) opens Network on it.
    readonly property var netSections: ["traffic", "ports", "scan", "firewall", "rules", "isolation", "privacy", "ids"]
    Connections {
        target: host
        function onViewChanged() {
            if (!host.view)
                return;
            if (page.views.indexOf(startTab) >= 0) {
                host.view.view = startTab;
            } else if (page.netSections.indexOf(startTab) >= 0) {
                host.view.view = "network";
                host.view.netSection = startTab;
            }
            // REKTify Setup has no sidebar entry: its button sits beside Audit.
            host.view.setupLabel = "Setup";
        }
    }
    Connections {
        target: host.view
        ignoreUnknownSignals: true
        function onSetupRequested() { page.openPage("rektify-setup") }
    }

    RektifyHost {
        id: host
        anchors.fill: parent
        active: page.active
        visible: host.installed && host.error === ""
    }

    // Without the installed helper there's nothing to run.
    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(560, parent.width - 64)
        visible: !host.installed || host.error !== ""
        spacing: 14

        Label {
            Layout.alignment: Qt.AlignHCenter
            text: "\u{f0565}"
            color: theme.accent
            font.family: "JetBrainsMono Nerd Font"
            font.pixelSize: 54
        }
        Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: host.installed ? "REKTify didn't start" : "REKTify isn't installed"
            color: theme.text
            font.pixelSize: 22
            font.weight: Font.DemiBold
        }
        Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            color: theme.textMuted
            text: host.installed
                  ? host.error
                  : "This page is REKTify: hardening checks with fixes you approve, Wazuh, CVEs, rootkits, the link and "
                    + "email-header scanner and the network section. It runs REKTify's own administrator helper and "
                    + "scanner, which OmaCraft installs in /usr/lib/omacraft/rektify. Not found: " + host.missing + ". "
                    + "From a checkout, run bin/install once."
        }
        Rectangle {
            visible: !host.installed
            Layout.alignment: Qt.AlignHCenter
            implicitWidth: installCmd.implicitWidth + 28
            implicitHeight: installCmd.implicitHeight + 16
            radius: 6
            color: theme.card
            border.color: theme.border
            Label {
                id: installCmd
                anchors.centerIn: parent
                text: "bin/install    (or: yay -S omacraft)"
                color: theme.text
                font.family: "JetBrains Mono"
                font.pixelSize: 14
            }
        }
        AccentButton {
            Layout.alignment: Qt.AlignHCenter
            text: "REKTify Setup"
            onClicked: page.openPage("rektify-setup")
        }
    }
}
