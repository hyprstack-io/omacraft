import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// A walkthrough for using the network privately: Tor, proxychains4,
// torsocks, MAC randomization, the browser, and leak checks. Each step says
// what it protects against and what it doesn't; nothing runs until you press
// its button, and every system change can be undone here.
Flickable {
    id: view
    clip: true
    contentWidth: width
    contentHeight: body.implicitHeight + 40
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}

    property string chain: "strict"
    property bool proxyDns: true
    readonly property string proxyConf: privacy.configFor({ chain: chain, proxyDns: proxyDns })

    Connections {
        target: backend
        function onOperationFinished(kind, ok) { privacy.refresh() }
    }

    component Step: Rectangle {
        id: step
        property int number
        property string title
        property bool done: false
        property string state_: ""
        default property alias content: inner.data
        Layout.fillWidth: true
        implicitHeight: col.implicitHeight + 28
        radius: 8
        color: Style.surface
        border.color: done ? Qt.rgba(Style.good.r, Style.good.g, Style.good.b, 0.45) : Style.border
        ColumnLayout {
            id: col
            x: 14; y: 14
            width: parent.width - 28
            spacing: 10
            RowLayout {
                spacing: 10
                Rectangle {
                    width: 26; height: 26; radius: 13
                    color: step.done ? Style.good : Style.raised
                    border.color: step.done ? Style.good : Style.border
                    Text { anchors.centerIn: parent; text: step.done ? "✓" : step.number; color: step.done ? Style.bg : Style.muted; font.pixelSize: 13; font.weight: Font.Bold }
                }
                Text { textFormat: Text.PlainText; text: step.title; color: Style.text; font.pixelSize: 15; font.weight: Font.DemiBold }
                Text { textFormat: Text.PlainText; text: step.state_; color: step.done ? Style.good : Style.faint; font.pixelSize: 12 }
            }
            ColumnLayout {
                id: inner
                Layout.fillWidth: true
                Layout.leftMargin: 36
                spacing: 8
            }
        }
    }

    component Cmd: Rectangle {
        property alias text: cmdText.text
        Layout.fillWidth: true
        implicitHeight: cmdText.implicitHeight + 14
        radius: 5
        color: Style.bg
        border.color: Style.border
        TextEdit {
            id: cmdText
            x: 10; y: 7
            width: parent.width - 20
            readOnly: true
            selectByMouse: true
            wrapMode: TextEdit.Wrap
            textFormat: TextEdit.PlainText
            color: Style.text
            font.family: Style.mono
            font.pixelSize: 12
        }
    }

    component Note: Prose {
        Layout.fillWidth: true
        color: Style.muted
        font.pixelSize: 13
    }

    ColumnLayout {
        id: body
        x: 20; y: 16
        width: view.width - 40
        spacing: 12

        Text { textFormat: Text.PlainText; text: "Privacy on the network"; color: Style.text; font.pixelSize: 20; font.weight: Font.DemiBold }
        Note {
            text: "Your network, your internet provider and the sites you visit each see something different: where you connect from, which names you look up, which device you are. These steps hide each of those in turn. Do them in order; each says what it covers and what it leaves open. None of them makes you anonymous to a site you log in to."
        }

        Rectangle {
            visible: privacy.message !== ""
            Layout.fillWidth: true
            implicitHeight: msg.implicitHeight + 20
            radius: 6
            color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.10)
            border.color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.5)
            Prose { id: msg; x: 12; y: 10; width: parent.width - 24; text: privacy.message; color: Style.text; font.pixelSize: 13 }
        }

        // 1. Tor ---------------------------------------------------------
        Step {
            number: 1
            title: "Tor"
            done: privacy.torActive && privacy.torConfigured
            state_: !privacy.tools.tor ? "not installed" : privacy.torActive ? (privacy.torConfigured ? "running with REKTify's settings" : "running with its own settings") : "installed, off"
            Note { text: "Sends traffic through three volunteer relays, so sites see a Tor exit instead of your address and your provider sees only that you use Tor. REKTify's settings make this computer a client only (never a relay), listen on 127.0.0.1 alone, give each site its own circuit, and refuse apps that would leak DNS." }
            RowLayout {
                spacing: 8
                ActionButton { visible: !privacy.tools.tor; primary: true; text: "Install tor"; enabled: !backend.busy; onClicked: privacy.installTool("tor") }
                ActionButton { visible: privacy.tools.tor && !(privacy.torActive && privacy.torConfigured); primary: true; text: "Turn on Tor"; enabled: !backend.busy; onClicked: privacy.enableTor() }
                ActionButton { visible: privacy.torActive; text: "Turn off"; enabled: !backend.busy; onClicked: privacy.disableTor() }
                ActionButton { visible: privacy.torConfigured; text: "Undo settings"; enabled: !backend.busy; onClicked: privacy.undoTor() }
                ActionButton { visible: privacy.tools.tor; text: privacy.checking ? "Checking…" : "Check the circuit"; enabled: !privacy.checking && privacy.tools.curl; onClicked: privacy.verifyTor() }
                ActionButton { visible: !privacy.tools.nyx && privacy.tools.tor; text: "Install nyx"; enabled: !backend.busy; onClicked: privacy.installTool("nyx") }
            }
            Text {
                visible: privacy.torCheck.isTor !== undefined || privacy.torCheck.error !== undefined
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: privacy.torCheck.error ? privacy.torCheck.error
                      : privacy.torCheck.isTor ? "✓ The Tor Project sees you as a Tor exit (" + privacy.torCheck.ip + ")."
                      : "✗ Traffic reached the check, but not through Tor (" + privacy.torCheck.ip + ")."
                color: privacy.torCheck.isTor ? Style.good : Style.bad
                font.pixelSize: 13
            }
            Note { visible: privacy.tools.nyx; text: "Watch circuits and bandwidth live with nyx (it reads Tor's control port with cookie authentication):" }
            Cmd { visible: privacy.tools.nyx; text: "sudo -u tor nyx" }
        }

        // 2. proxychains4 ---------------------------------------------------
        Step {
            number: 2
            title: "proxychains4"
            done: privacy.proxychainsInstalled
            state_: !privacy.tools.proxychains ? "not installed" : privacy.proxychainsInstalled ? "config in ~/.proxychains" : "installed, using the system config"
            Note { text: "Forces one program's connections through Tor, even if it has no proxy setting. A strict chain fails closed: if Tor doesn't answer, nothing is sent around it. proxy_dns makes Tor resolve names too, so your DNS server never sees them. It works with most programs that use the C library's networking; statically linked programs (many Go tools) slip past it, so check them with step 6." }
            RowLayout {
                spacing: 16
                RadioButton { text: "Strict chain (recommended)"; checked: view.chain === "strict"; onClicked: view.chain = "strict" }
                RadioButton { text: "Dynamic chain"; checked: view.chain === "dynamic"; onClicked: view.chain = "dynamic" }
                CheckBox { text: "Resolve names through Tor"; checked: view.proxyDns; onToggled: view.proxyDns = checked }
            }
            Cmd { text: view.proxyConf.trim() }
            RowLayout {
                spacing: 8
                ActionButton { visible: !privacy.tools.proxychains; primary: true; text: "Install proxychains-ng"; enabled: !backend.busy; onClicked: privacy.installTool("proxychains-ng") }
                ActionButton {
                    primary: privacy.tools.proxychains
                    text: privacy.proxychainsInstalled ? "Save again" : "Save to ~/.proxychains"
                    onClicked: privacy.installProxychains(view.proxyConf)
                }
            }
            Note { text: "Then run any program through it:" }
            Cmd { text: "proxychains4 -q curl https://check.torproject.org/api/ip\nproxychains4 -q ssh user@host" }
        }

        // 3. torsocks -----------------------------------------------------
        Step {
            number: 3
            title: "torsocks"
            done: privacy.tools.torsocks === true
            state_: privacy.tools.torsocks ? "installed" : "not installed"
            Note { text: "Tor's own wrapper for one command. It also blocks UDP and DNS that would bypass Tor, which proxychains doesn't, but it only talks to Tor. Use it for quick, single commands; “. torsocks on” torifies the whole shell until “. torsocks off”." }
            ActionButton { visible: !privacy.tools.torsocks; primary: true; text: "Install torsocks"; enabled: !backend.busy; onClicked: privacy.installTool("torsocks") }
            Cmd { text: "torsocks curl https://check.torproject.org/api/ip\n. torsocks on     # this shell only\n. torsocks off" }
        }

        // 4. MAC address ----------------------------------------------------
        Step {
            number: 4
            title: "Hardware (MAC) address"
            done: privacy.macMode === "stable" || privacy.macMode === "random"
            state_: privacy.macMode === "stable" ? "a different address per network"
                   : privacy.macMode === "random" ? "a new address on every connection" : "your card's real address"
            Note { text: "Every network you join sees your card's address, which follows you from café to airport. Per-network keeps one made-up address for each network, so the networks you trust still recognise you; per-connection changes it every time, at the cost of captive portals forgetting you. Tor doesn't hide this: it's below Tor." }
            RowLayout {
                spacing: 8
                ActionButton { text: "Per network"; primary: privacy.macMode !== "stable"; enabled: !backend.busy && privacy.macMode !== "stable"; onClicked: privacy.setMac("stable") }
                ActionButton { text: "Per connection"; enabled: !backend.busy && privacy.macMode !== "random"; onClicked: privacy.setMac("random") }
                ActionButton { text: "Real address"; enabled: !backend.busy && privacy.macMode !== "off"; onClicked: privacy.setMac("off") }
                ActionButton { text: "Undo"; enabled: !backend.busy; onClicked: privacy.undoMac() }
            }
            Note { text: "Takes effect the next time you connect to a network." }
        }

        // 5. Browser --------------------------------------------------------
        Step {
            number: 5
            title: "The browser"
            done: privacy.tools.torbrowser === true
            state_: privacy.tools.torbrowser ? "Tor Browser launcher installed" : ""
            Note { text: "A normal browser pointed at Tor still has a fingerprint (fonts, screen size, extensions) that picks you out of every other Tor user. Tor Browser makes everyone look the same. The launcher downloads it from the Tor Project and checks its signature." }
            RowLayout {
                spacing: 8
                ActionButton { visible: !privacy.tools.torbrowser; primary: true; text: "Install torbrowser-launcher"; enabled: !backend.busy; onClicked: privacy.installTool("torbrowser-launcher") }
                ActionButton { visible: privacy.tools.torbrowser; primary: true; text: "Open Tor Browser"; onClicked: privacy.openTorBrowser() }
            }
            Note { text: "For daily browsing without Tor, Firefox's own settings help: Strict tracking protection, DNS over HTTPS with Max protection, and HTTPS-only mode." }
        }

        // 6. Leak checks ----------------------------------------------------
        Step {
            number: 6
            title: "Leak checks"
            done: privacy.torCheck.isTor === true
            state_: privacy.torCheck.isTor ? "Tor confirmed" : ""
            Note { text: "Your DNS servers see every name you look up outside Tor. These are the ones this computer uses now:" }
            Cmd { text: privacy.nameservers.length ? privacy.nameservers.join("   ") : "none found" }
            Note { text: "Check a program you torified: the address it reports should be the Tor exit from step 1, not yours. A program that ignores the proxy shows your real address here." }
            Cmd { text: "proxychains4 -q curl -s https://check.torproject.org/api/ip\ncurl -s https://check.torproject.org/api/ip     # without: your real address" }
            ActionButton { text: "Refresh"; onClicked: privacy.refresh() }
        }
    }
}
