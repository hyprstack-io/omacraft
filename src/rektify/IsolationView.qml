import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// Lock an app into a sandbox: pick it, choose what it may touch, and get a
// Firejail profile, a bubblewrap launcher, an AppArmor profile and an SELinux
// module for it.
Item {
    id: view

    property var app: null
    property var output: ({})
    property string shownTool: "firejail"
    property string status: ""
    // Starts closed: nothing allowed, no folders. REKTify's suggestion for
    // the app shows beside each choice and as placeholder text; you set it.
    property var opts: ({ network: false, gui: true, audio: false, gpu: true, dbus: false, home: "none", writable: "", readable: "" })
    property var sugg: ({})
    function mark(key, value) { return view.sugg[key] === value ? "  · suggested" : "" }

    readonly property var t: isolation.tools
    readonly property var filtered: isolation.apps.filter(a => search.text === "" || a.name.toLowerCase().indexOf(search.text.toLowerCase()) >= 0
                                                               || a.exec.indexOf(search.text) >= 0)

    function pick(a) {
        app = a
        output = {}
        status = ""
        sugg = isolation.suggestion(a.name || "", a.slug || "", a.categories || "")
        opts = { network: false, gui: true, audio: false, gpu: true, dbus: false, home: "none", writable: "", readable: "" }
    }
    function setOpt(key, value) {
        const c = Object.assign({}, opts)
        c[key] = value
        opts = c
    }
    function generate() {
        if (!app)
            return
        output = isolation.generate(Object.assign({ name: app.slug, exec: app.exec }, opts))
        status = ""
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // Apps.
        ColumnLayout {
            // Layouts fill by default; this column stays a sidebar.
            Layout.fillWidth: false
            Layout.preferredWidth: 320
            Layout.maximumWidth: 320
            Layout.fillHeight: true
            Layout.margins: 16
            spacing: 8

            Text { textFormat: Text.PlainText; text: "App isolation"; color: Style.text; font.pixelSize: 20; font.weight: Font.DemiBold }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Badge { text: "firejail " + (view.t.firejail ? "✓" : "missing"); tint: view.t.firejail ? Style.good : Style.faint }
                Badge { text: "bubblewrap " + (view.t.bwrap ? "✓" : "missing"); tint: view.t.bwrap ? Style.good : Style.faint }
                Badge { text: "AppArmor " + (view.t.apparmorEnabled ? "on" : view.t.apparmorTools ? "off in kernel" : "missing"); tint: view.t.apparmorEnabled ? Style.good : Style.warn }
                Badge { text: "SELinux " + (view.t.selinuxEnabled ? (view.t.selinuxEnforcing ? "enforcing" : "permissive") : "not enabled"); tint: view.t.selinuxEnabled ? Style.good : Style.faint }
            }
            TextField { id: search; Layout.fillWidth: true; placeholderText: "Find an app…" }
            ListView {
                id: apps
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: view.filtered
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                delegate: Rectangle {
                    required property var modelData
                    readonly property bool current: view.app && view.app.exec === modelData.exec
                    width: apps.width
                    height: 48
                    radius: 6
                    color: current ? Style.raised : mouse.containsMouse ? Qt.rgba(1, 1, 1, 0.03) : "transparent"
                    Rectangle { width: 3; height: parent.height - 12; y: 6; radius: 2; color: parent.current ? theme.accent : "transparent" }
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 8
                        spacing: 1
                        Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: modelData.name; color: Style.text; font.pixelSize: 13; elide: Text.ElideRight; Layout.topMargin: 6 }
                        RowLayout {
                            spacing: 4
                            Text { textFormat: Text.PlainText; text: modelData.exec; color: Style.faint; font.family: Style.mono; font.pixelSize: 10; elide: Text.ElideMiddle; Layout.maximumWidth: 180 }
                            Badge { visible: modelData.launchedWithFirejail; text: "jailed"; tint: Style.good }
                            Badge { visible: modelData.firejailMine || modelData.bwrapMine || modelData.apparmorMine; text: "profile"; tint: theme.accent }
                            Badge { visible: modelData.firejailShipped && !modelData.firejailMine; text: "firejail ready"; tint: Style.muted }
                        }
                    }
                    MouseArea { id: mouse; anchors.fill: parent; hoverEnabled: true; onClicked: view.pick(parent.modelData) }
                }
            }
        }
        Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: Style.border }

        // Options and output.
        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: width
            contentHeight: detail.implicitHeight + 40
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            Text {
                visible: !view.app
                anchors.centerIn: parent
                width: parent.width - 80
                textFormat: Text.PlainText
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: "Pick an app to confine it. A sandbox limits what a program can see and do even if it's exploited or malicious: no network for a document viewer, no home folder for a browser beyond Downloads, no access to your SSH keys for anything."
                color: Style.muted
                font.pixelSize: 14
            }

            ColumnLayout {
                id: detail
                visible: !!view.app
                x: 24; y: 18
                width: parent.width - 48
                spacing: 12

                RowLayout {
                    Layout.fillWidth: true
                    Text { textFormat: Text.PlainText; text: view.app ? view.app.name : ""; color: Style.text; font.pixelSize: 22; font.weight: Font.DemiBold }
                    Text { textFormat: Text.PlainText; text: view.app ? view.app.exec : ""; color: Style.faint; font.family: Style.mono; font.pixelSize: 12 }
                }
                Prose {
                    Layout.fillWidth: true
                    visible: !!view.app && view.app.firejailShipped
                    color: Style.muted
                    font.pixelSize: 13
                    text: "Firejail already ships a tuned profile for this app. The quickest sandbox is to start it as firejail " + (view.app ? view.app.exec.split("/").pop() : "") + ", or run sudo firecfg to do that for every app with a profile. Generate your own below to tighten it further."
                }

                Rectangle {
                    visible: !!view.sugg.reason
                    Layout.fillWidth: true
                    implicitHeight: suggText.implicitHeight + 16
                    radius: 6
                    color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.08)
                    border.color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.35)
                    Text {
                        id: suggText
                        x: 10; y: 8
                        width: parent.width - 20
                        wrapMode: Text.Wrap
                        textFormat: Text.PlainText
                        text: "Suggested for " + (view.app ? view.app.name : "this app") + ": " + (view.sugg.reason || "") + " The marks below show it; nothing is set until you choose."
                        color: Style.muted
                        font.pixelSize: 12
                    }
                }
                SectionTitle { text: "What it may use" }
                Flow {
                    Layout.fillWidth: true
                    spacing: 4
                    CheckBox { text: "Network" + view.mark("network", true); checked: view.opts.network; onToggled: view.setOpt("network", checked) }
                    CheckBox { text: "Windows (Wayland/X11)" + view.mark("gui", true); checked: view.opts.gui; onToggled: view.setOpt("gui", checked) }
                    CheckBox { text: "Sound" + view.mark("audio", true); checked: view.opts.audio; onToggled: view.setOpt("audio", checked) }
                    CheckBox { text: "GPU" + view.mark("gpu", true); checked: view.opts.gpu; onToggled: view.setOpt("gpu", checked) }
                    CheckBox { text: "Session D-Bus" + view.mark("dbus", true); checked: view.opts.dbus; onToggled: view.setOpt("dbus", checked) }
                }
                SectionTitle { text: "Your home folder" }
                RowLayout {
                    spacing: 4
                    RadioButton { text: "Hidden (empty home)" + view.mark("home", "none"); checked: view.opts.home === "none"; onClicked: view.setOpt("home", "none") }
                    RadioButton { text: "Read-only" + view.mark("home", "readonly"); checked: view.opts.home === "readonly"; onClicked: view.setOpt("home", "readonly") }
                    RadioButton { text: "Full access" + view.mark("home", "full"); checked: view.opts.home === "full"; onClicked: view.setOpt("home", "full") }
                }
                GridLayout {
                    Layout.fillWidth: true
                    columns: 2
                    columnSpacing: 12
                    rowSpacing: 6
                    Text { textFormat: Text.PlainText; text: "May write"; color: Style.muted; font.pixelSize: 13 }
                    TextField {
                        Layout.fillWidth: true
                        text: view.opts.writable
                        placeholderText: view.sugg.writable ? "suggested: " + view.sugg.writable : view.sugg.reason ? "suggested: nothing" : "~/Downloads ~/Documents/work"
                        font.family: Style.mono
                        onTextEdited: view.opts.writable = text
                    }
                    Text { textFormat: Text.PlainText; text: "May read"; color: Style.muted; font.pixelSize: 13 }
                    TextField {
                        Layout.fillWidth: true
                        text: view.opts.readable
                        placeholderText: view.sugg.readable ? "suggested: " + view.sugg.readable : view.sugg.reason ? "suggested: nothing" : "~/Pictures /srv/shared"
                        font.family: Style.mono
                        onTextEdited: view.opts.readable = text
                    }
                }
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: "~/.ssh, ~/.gnupg and your keyrings stay out of reach in every profile, unless home access is full."
                    color: Style.faint
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                RowLayout {
                    spacing: 10
                    ActionButton { primary: true; text: "Generate profiles"; onClicked: view.generate() }
                    Text { textFormat: Text.PlainText; visible: !!view.output.error; text: view.output.error || ""; color: Style.bad; font.pixelSize: 13 }
                    Text { textFormat: Text.PlainText; visible: view.status !== ""; text: view.status; color: view.status.startsWith("Saved") ? Style.good : Style.bad; font.pixelSize: 13 }
                }

                RowLayout {
                    visible: (view.output.files || []).length > 0
                    spacing: 6
                    Repeater {
                        model: view.output.files || []
                        delegate: TabButton {
                            required property var modelData
                            readonly property string note: modelData.tool === "firejail" ? (view.t.firejail ? "" : " · not installed")
                                                          : modelData.tool === "bubblewrap" ? (view.t.bwrap ? "" : " · not installed")
                                                          : modelData.tool === "apparmor" ? (view.t.apparmorEnabled ? " · active here" : " · off here")
                                                          : (view.t.selinuxEnabled ? "" : " · not enabled here")
                            text: modelData.title + note
                            checked: view.shownTool === modelData.tool
                            checkable: false
                            width: implicitWidth
                            onClicked: view.shownTool = modelData.tool
                        }
                    }
                }
                Repeater {
                    model: (view.output.files || []).filter(f => f.tool === view.shownTool)
                    delegate: CodeBlock {
                        required property var modelData
                        Layout.fillWidth: true
                        file: modelData
                        installable: modelData.path.startsWith("~/")
                        onInstall: (path, content) => {
                            const err = isolation.install(path, content)
                            view.status = err === "" ? "Saved " + path : err
                        }
                    }
                }
            }
        }
    }
}
