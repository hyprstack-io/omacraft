import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// Pick several fixes to run in one go. Fixes that can break something people
// rely on start unticked.
AppDialog {
    id: dialog
    property var items: []
    property var chosen: ({})
    readonly property var chosenIds: items.map(i => i.id).filter(id => chosen[id])

    title: "Fix failing checks"
    width: Math.min(780, Overlay.overlay ? Overlay.overlay.width - 80 : 780)
    height: Math.min(660, Overlay.overlay ? Overlay.overlay.height - 80 : 660)

    onAboutToShow: {
        items = backend.fixableFailures()
        const c = {}
        for (const item of items)
            c[item.id] = !item.caution
        chosen = c
    }

    function toggle(id) {
        const c = Object.assign({}, chosen)
        c[id] = !c[id]
        chosen = c
    }
    function apply() {
        const ids = chosenIds
        close()
        if (ids.length > 0)
            backend.applyFixes(ids)
    }

    actions: [
        ActionButton { text: "Cancel"; hint: "Esc"; onClicked: dialog.reject() },
        ActionButton {
            primary: true
            enabled: dialog.chosenIds.length > 0
            text: dialog.chosenIds.length === 1 ? "Apply 1 fix as root" : "Apply " + dialog.chosenIds.length + " fixes as root"
            onClicked: dialog.apply()
        }
    ]

    Text {
        Layout.fillWidth: true
        text: dialog.items.length === 0
              ? "No failing check has an automated fix. The rest have step-by-step instructions instead."
              : "Each fix runs as root after one authorization, backs up what it changes, and can be reverted on its own with Ctrl+Z. Fixes marked ⚠ can affect things you use, so they start unticked."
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
            readonly property bool on: !!dialog.chosen[modelData.id]
            width: list.width - 10
            implicitHeight: col.implicitHeight + 18
            radius: 6
            color: mouse.containsMouse ? Style.surface : "transparent"

            CheckBox {
                id: box
                x: 2
                anchors.verticalCenter: parent.verticalCenter
                checked: row.on
                onClicked: dialog.toggle(row.modelData.id)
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
                    Text { Layout.fillWidth: true; text: row.modelData.title; color: Style.text; font.pixelSize: 14; elide: Text.ElideRight }
                }
                Text { Layout.fillWidth: true; text: row.modelData.summary; color: Style.muted; font.pixelSize: 12; wrapMode: Text.Wrap }
                Text {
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
                onClicked: dialog.toggle(row.modelData.id)
            }
        }
    }
}
