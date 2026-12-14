import QtQuick
import QtQuick.Layouts
import "."

// One card per source feeding the checklist: whether it's connected, what it
// last said, and how many open findings it adds. Clicking a card shows only
// that source; clicking it again shows all of them.
RowLayout {
    id: strip
    property string selected: ""
    signal picked(string id)
    // A Wazuh card that isn't connected yet opens the setup steps instead.
    signal setupRequested()

    spacing: 8

    Repeater {
        model: hub.sources
        delegate: Rectangle {
            id: card
            required property var modelData
            readonly property bool active: strip.selected === modelData.id
            readonly property color tint: Style.sourceColor(modelData.id)
            readonly property color stateColor: modelData.state === "ready" ? Style.good
                                               : modelData.state === "error" ? Style.bad
                                               : modelData.state === "loading" ? theme.accent
                                               : modelData.state === "off" ? Style.faint : Style.muted

            Layout.fillWidth: true
            Layout.preferredWidth: 1
            implicitHeight: 78
            radius: 8
            color: active ? Qt.rgba(tint.r, tint.g, tint.b, 0.10) : mouse.containsMouse ? Style.raised : Style.surface
            border.width: 1
            border.color: active ? Qt.rgba(tint.r, tint.g, tint.b, 0.65) : Style.border

            // The source's colour as a thin bar along the top edge.
            Rectangle {
                x: 10; y: 0
                width: parent.width - 20; height: 2
                radius: 1
                color: card.tint
                opacity: card.active ? 1 : 0.55
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                anchors.topMargin: 12
                spacing: 4

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 7
                    Rectangle {
                        implicitWidth: 7; implicitHeight: 7; radius: 4
                        color: card.stateColor
                        SequentialAnimation on opacity {
                            running: card.modelData.state === "loading"
                            loops: Animation.Infinite
                            alwaysRunToEnd: true
                            NumberAnimation { to: 0.25; duration: 520; easing.type: Easing.InOutSine }
                            NumberAnimation { to: 1; duration: 520; easing.type: Easing.InOutSine }
                        }
                    }
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        text: card.modelData.name
                        color: Style.text
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }
                    Text {
                        textFormat: Text.PlainText
                        visible: card.modelData.open > 0
                        text: card.modelData.open
                        color: card.tint
                        font.pixelSize: 17
                        font.weight: Font.Bold
                    }
                }
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    text: card.modelData.detail + (card.modelData.when ? " · " + card.modelData.when : "")
                    color: card.modelData.state === "error" ? Style.bad : Style.muted
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
            }

            MouseArea {
                id: mouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: (card.modelData.id === "wazuh" || card.modelData.id === "fim") && card.modelData.state === "off"
                           ? strip.setupRequested() : strip.picked(card.active ? "" : card.modelData.id)
            }
        }
    }
}
