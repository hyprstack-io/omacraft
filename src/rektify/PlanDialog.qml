import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// The one-click fix: every fix the checklist's open findings need, once each,
// with the findings it resolves. Fixes that can affect things you use, and
// file restores, start unticked.
AppDialog {
    id: dialog
    property var items: []
    property var chosen: ({})
    readonly property var chosenItems: items.filter(i => chosen[i.kind + ":" + i.id])

    title: "Fix everything that can be fixed"
    width: Math.min(820, Overlay.overlay ? Overlay.overlay.width - 80 : 820)
    height: Math.min(700, Overlay.overlay ? Overlay.overlay.height - 80 : 700)

    onAboutToShow: {
        items = hub.plan()
        const c = {}
        for (const item of items)
            c[item.kind + ":" + item.id] = item.chosen
        chosen = c
    }

    function toggle(item) {
        const c = Object.assign({}, chosen)
        const k = item.kind + ":" + item.id
        c[k] = !c[k]
        chosen = c
    }
    function apply() {
        const picked = chosenItems
        close()
        hub.applyPlan(picked.filter(i => i.kind === "fix").map(i => i.id),
                      picked.filter(i => i.kind === "restore").map(i => i.id),
                      picked.some(i => i.kind === "baseline"))
    }

    actions: [
        ActionButton { text: "Cancel"; hint: "Esc"; onClicked: dialog.reject() },
        ActionButton {
            primary: true
            enabled: dialog.chosenItems.length > 0 && !backend.busy
            text: dialog.chosenItems.length === 1 ? "Apply 1 change as root" : "Apply " + dialog.chosenItems.length + " changes as root"
            onClicked: dialog.apply()
        }
    ]

    Text {
        textFormat: Text.PlainText
        Layout.fillWidth: true
        text: dialog.items.length === 0
              ? "No open finding has an automated fix right now. The rest have step-by-step instructions."
              : "One authorization runs them all, in order, as root. Every configuration fix backs up what it changes and can be reverted on its own. Changes marked ⚠ can affect things you use, so they start unticked."
        color: Style.muted
        font.pixelSize: 13
        wrapMode: Text.Wrap
    }

    ListView {
        id: list
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        model: dialog.items
        spacing: 2
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        delegate: Rectangle {
            id: row
            required property var modelData
            readonly property bool on: !!dialog.chosen[modelData.kind + ":" + modelData.id]
            readonly property var findings: modelData.findings || []
            width: list.width - 10
            implicitHeight: col.implicitHeight + 18
            radius: 6
            color: mouse.containsMouse ? Style.surface : "transparent"

            CheckBox {
                id: box
                x: 2
                anchors.verticalCenter: parent.verticalCenter
                checked: row.on
                onClicked: dialog.toggle(row.modelData)
            }
            ColumnLayout {
                id: col
                anchors.left: box.right
                anchors.right: parent.right
                anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                spacing: 3
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Badge { text: row.modelData.severity; tint: Style.severityColor(row.modelData.severity) }
                    Badge { visible: row.modelData.kind === "restore"; text: "file"; tint: Style.sourceColor("fim") }
                    Badge { visible: row.modelData.kind === "baseline"; text: "rkhunter"; tint: Style.sourceColor("rkhunter") }
                    Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: row.modelData.title; color: Style.text; font.pixelSize: 14; elide: Text.ElideRight }
                    Text {
                        textFormat: Text.PlainText
                        visible: row.findings.length > 1
                        text: "resolves " + row.findings.length
                        color: theme.accent
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                }
                Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: row.modelData.summary; color: Style.muted; font.pixelSize: 12; wrapMode: Text.Wrap }
                Text {
                    textFormat: Text.PlainText
                    visible: row.findings.length > 0 && row.modelData.kind === "fix"
                    Layout.fillWidth: true
                    text: "For: " + row.findings.slice(0, 4).join(" · ") + (row.findings.length > 4 ? " · and " + (row.findings.length - 4) + " more" : "")
                    color: Style.faint
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
                Text {
                    textFormat: Text.PlainText
                    visible: !!row.modelData.caution
                    Layout.fillWidth: true
                    text: "⚠  " + row.modelData.caution
                    color: Style.warn
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
            }
            MouseArea {
                id: mouse
                anchors.fill: parent
                anchors.leftMargin: box.width
                hoverEnabled: true
                onClicked: dialog.toggle(row.modelData)
            }
        }
    }
}
