import QtQuick
import QtQuick.Shapes

// REKTify on the bar: REKTify's beetle-R mark, and a click that opens
// REKTify's page in OmaCraft (`omacraft rektify`, which a running OmaCraft
// takes over, unfolding from its edge tab). Built only on the documented
// widget contract (bar, moduleName, settings; bar.run, showTooltip,
// hideTooltip), so it keeps working across shell updates.
Item {
    id: root

    property var bar
    property string moduleName: "omacraft.rektify"
    property var settings

    readonly property real slot: bar ? bar.barSize : 26

    implicitWidth: slot
    implicitHeight: slot

    // The mark is drawn in a 512 grid (REKTify's rektify-symbolic.svg) and
    // scaled inside a multisampled layer, so it's crisp at bar size.
    Item {
        id: mark
        anchors.centerIn: parent
        width: Math.round(parent.height * 0.72)
        height: width
        layer.enabled: true
        layer.samples: 4
        scale: mouseArea.pressed ? 0.9 : 1
        Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutQuad } }

        readonly property color ink: mouseArea.containsMouse
            ? (root.bar ? root.bar.urgent : "#e64553")
            : (root.bar ? root.bar.foreground : "#ffffff")

        Shape {
            width: 512
            height: 512
            scale: mark.width / 512
            transformOrigin: Item.TopLeft
            antialiasing: true

            ShapePath {
                fillColor: mark.ink
                strokeWidth: 0
                fillRule: ShapePath.OddEvenFill
                PathSvg { path: "M140.3 441.9V137.7H271.6A101.4 101.4 0 0 1 271.6 340.5H210.5V441.9Z M210.5 206.6V271.6H271.6A32.5 32.5 0 0 0 271.6 206.6Z M235.2 353.5H310.6L386 441.9H308Z M217 124.7A40.3 36.4 0 0 1 297.6 124.7Z" }
            }
            ShapePath {
                fillColor: "transparent"
                strokeColor: mark.ink
                // Heavier than the SVG's legs so they survive at bar size.
                strokeWidth: 34
                capStyle: ShapePath.RoundCap
                joinStyle: ShapePath.RoundJoin
                PathSvg { path: "M235.2 96.1L211.8 59.7L180.6 51.9 M279.4 96.1L302.8 59.7L334 51.9 M123.4 197.5L84.4 184.5L61 140.3 M123.4 285.9L71.4 285.9L42.8 324.9 M123.4 392.5L84.4 408.1L66.2 460.1 M386 197.5L425 184.5L448.4 140.3 M391.2 285.9L443.2 285.9L471.8 324.9 M380.8 392.5L419.8 408.1L438 460.1" }
            }
        }
    }

    MouseArea {
        id: mouseArea
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onEntered: if (root.bar) root.bar.showTooltip(root, "REKTify · security checks and link scanner")
        onExited: if (root.bar) root.bar.hideTooltip(root)
        onClicked: {
            if (!root.bar) return
            root.bar.hideTooltip(root)
            // A fixed command: nothing from outside goes into it.
            root.bar.run("omacraft rektify")
        }
    }
}
