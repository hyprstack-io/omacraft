import QtQuick
import "."

// The hardening score as a ring that fills toward 100.
Item {
    id: ring
    property int score: -1
    property color tint: "#b8bb26"
    property string caption: "score"

    implicitWidth: 74
    implicitHeight: 74

    onScoreChanged: canvas.requestPaint()
    onTintChanged: canvas.requestPaint()

    Canvas {
        id: canvas
        anchors.fill: parent
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const r = width / 2 - 5
            ctx.lineWidth = 6
            ctx.lineCap = "round"
            ctx.strokeStyle = Style.border
            ctx.beginPath()
            ctx.arc(width / 2, height / 2, r, 0, 2 * Math.PI)
            ctx.stroke()
            if (ring.score > 0) {
                ctx.strokeStyle = ring.tint
                ctx.beginPath()
                ctx.arc(width / 2, height / 2, r, -Math.PI / 2, -Math.PI / 2 + 2 * Math.PI * ring.score / 100)
                ctx.stroke()
            }
        }
    }

    Column {
        anchors.centerIn: parent
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: ring.score < 0 ? "–" : ring.score
            color: Style.text
            font.pixelSize: 22
            font.weight: Font.Bold
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: ring.caption
            color: Style.muted
            font.pixelSize: 9
            font.capitalization: Font.AllUppercase
            font.letterSpacing: 0.6
        }
    }
}
