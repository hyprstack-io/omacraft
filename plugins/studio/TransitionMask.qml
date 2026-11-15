import QtQuick
import QtQuick.Effects
import QtQuick.Shapes

// The reveal mask behind Studio's wallpaper transitions: white where the
// incoming wallpaper shows. Pure QtQuick (no Quickshell), so OmaCraft loads
// this same file for its preview stage and both draw the same effect.
//
// The consumer feeds it to a MultiEffect as maskSource and binds
// maskThresholdMin / maskSpreadAtMin / maskInverted to the properties below.
//
// Kinds (swww's names where swww has the effect):
//   wipe      a straight edge travelling at `angle`
//   left right top bottom   wipes from that edge
//   wave      a wavy edge travelling at `angle` (waveWidth x waveHeight px)
//   grow      a circle from (originX, originY); center and any are grow from
//             the middle and from a random point (the caller picks it)
//   outer     a circle closing on the origin
//   slant     Omarchy's own diagonal reveal
//   blinds    `blinds` slats opening together, across `angle`
//   dissolve  blocks of `blockSize` px appearing in random order
Item {
    id: mask

    property string kind: "grow"
    property real progress: 0
    // Direction of travel in degrees: 0 left to right, 90 bottom to top.
    property real angle: 0
    property real originX: 0.5
    property real originY: 0.5
    property real waveWidth: 120
    property real waveHeight: 36
    property int blinds: 14
    property real blockSize: 48
    // 0 a hard edge, 1 a wide feathered one.
    property real softness: 0
    // A new seed shuffles the dissolve order.
    property int seed: 0
    // Preview stages are small; sizes in px scale by this.
    property real scale: 1

    readonly property bool inverted: kind === "outer"
    readonly property bool usesThreshold: kind === "dissolve"
    // Dissolve shows a block once the progress passes its random value.
    readonly property real thresholdMin: usesThreshold ? Math.min(1, Math.max(0, 1 - progress)) : 0.5
    readonly property real spread: usesThreshold ? 0.02 : Math.min(1, 0.02 + softness * 1.2)

    readonly property real cx: width * originX
    readonly property real cy: height * originY
    readonly property real farthest: Math.sqrt(Math.pow(Math.max(cx, width - cx), 2)
                                               + Math.pow(Math.max(cy, height - cy), 2)) + 4
    readonly property real diagonal: Math.sqrt(width * width + height * height) + 8
    // Feathering eats into the edge, so the moving edge overshoots by it.
    readonly property real feather: softness * 240 * scale

    readonly property real travelAngle: {
        switch (kind) {
        case "left": return 0
        case "right": return 180
        case "top": return 270
        case "bottom": return 90
        default: return angle
        }
    }
    readonly property bool linear: ["wipe", "left", "right", "top", "bottom", "wave"].indexOf(kind) !== -1

    readonly property bool feathered: softness > 0 && !usesThreshold

    layer.enabled: true
    layer.smooth: true

    // Softness blurs the shapes' edges, so the threshold reads a ramp. The
    // blur is a child drawn inside the mask (not the mask's own
    // layer.effect), so a consumer's maskSource sees the blurred result.
    // The blur's reach: shapes are drawn this far past every edge, so a
    // circle or wipe running off screen doesn't fade where the screen ends.
    readonly property real pad: feathered ? Math.ceil(64 * (1.5 + 3 * softness)) : 0

    MultiEffect {
        x: -mask.pad
        y: -mask.pad
        width: mask.width + 2 * mask.pad
        height: mask.height + 2 * mask.pad
        visible: mask.feathered
        source: shapes
        blurEnabled: true
        blur: 1
        blurMax: Math.round(12 + 52 * Math.sqrt(mask.softness) * Math.max(0.25, mask.scale))
        // Past blurMax's 64 px, the multiplier widens the feather further.
        blurMultiplier: 0.5 + 3 * mask.softness
        autoPaddingEnabled: false
    }

    Item {
        id: shapes
        x: -mask.pad
        y: -mask.pad
        width: mask.width + 2 * mask.pad
        height: mask.height + 2 * mask.pad
        visible: !mask.feathered
        layer.enabled: mask.feathered

        // The screen's own area inside the padding; every shape below is
        // laid out in it.
        Item {
            id: screenArea
            x: mask.pad
            y: mask.pad
            width: mask.width
            height: mask.height

            // Straight and wavy edges: a square as big as the diagonal, turned to
            // the travel angle, with the revealed part growing from its back edge.
            Item {
                id: turned
                visible: mask.linear
                width: mask.diagonal
                height: mask.diagonal
                x: (mask.width - width) / 2
                y: (mask.height - height) / 2
                rotation: -mask.travelAngle
                transformOrigin: Item.Center

                readonly property real amplitude: mask.kind === "wave" ? mask.waveHeight * mask.scale : 0
                // Where the edge is, from -amplitude - feather (nothing) to the far
                // side plus amplitude + feather (everything).
                readonly property real edge: -amplitude - mask.feather
                    + (width + 2 * (amplitude + mask.feather)) * mask.progress

                Rectangle {
                    visible: mask.kind !== "wave"
                    color: "white"
                    width: Math.max(0, turned.edge)
                    height: parent.height
                }

                Shape {
                    visible: mask.kind === "wave"
                    anchors.fill: parent
                    preferredRendererType: Shape.CurveRenderer
                    ShapePath {
                        fillColor: "white"
                        strokeColor: "transparent"
                        PathPolyline {
                            path: {
                                const out = [Qt.point(-2, -2)]
                                const length = Math.max(8, mask.waveWidth * mask.scale)
                                const steps = Math.ceil(turned.height / (length / 12))
                                for (let i = 0; i <= steps; i++) {
                                    const y = turned.height * i / steps
                                    out.push(Qt.point(turned.edge + turned.amplitude * Math.sin(2 * Math.PI * y / length), y))
                                }
                                out.push(Qt.point(-2, turned.height + 2))
                                return out
                            }
                        }
                    }
                }
            }

            // Grow / center / any / outer: a circle from the origin.
            Rectangle {
                visible: ["grow", "center", "any", "outer"].indexOf(mask.kind) !== -1
                color: "white"
                readonly property real r: Math.max(0, (mask.farthest + mask.feather)
                                                   * (mask.kind === "outer" ? 1 - mask.progress : mask.progress))
                width: r * 2
                height: r * 2
                radius: r
                x: mask.cx - r
                y: mask.cy - r
                antialiasing: true
            }

            // Slant: the stock Omarchy reveal.
            Shape {
                id: slantShape
                anchors.fill: parent
                visible: mask.kind === "slant"
                preferredRendererType: Shape.CurveRenderer
                readonly property real slant: -0.18
                readonly property real centerTop: width / 2 - slant * height / 2
                readonly property real centerBottom: width / 2 + slant * height / 2
                readonly property real spread: (width / 2 + Math.abs(slant) * height / 2 + 4 + mask.feather) * mask.progress
                ShapePath {
                    fillColor: "white"
                    strokeColor: "transparent"
                    startX: slantShape.centerTop - slantShape.spread; startY: 0
                    PathLine { x: slantShape.centerTop + slantShape.spread; y: 0 }
                    PathLine { x: slantShape.centerBottom + slantShape.spread; y: mask.height }
                    PathLine { x: slantShape.centerBottom - slantShape.spread; y: mask.height }
                    PathLine { x: slantShape.centerTop - slantShape.spread; y: 0 }
                }
            }

            // Blinds: slats opening together, across the travel angle.
            Item {
                visible: mask.kind === "blinds"
                width: mask.diagonal
                height: mask.diagonal
                x: (mask.width - width) / 2
                y: (mask.height - height) / 2
                rotation: -mask.angle
                Repeater {
                    model: mask.kind === "blinds" ? Math.max(2, mask.blinds) : 0
                    Rectangle {
                        required property int index
                        readonly property real slat: mask.diagonal / Math.max(2, mask.blinds)
                        color: "white"
                        x: index * slat
                        width: Math.ceil(slat * mask.progress) + 1
                        height: mask.diagonal
                    }
                }
            }

            // Dissolve: blocks of random opacity, revealed as the threshold falls past them.
            Canvas {
                id: noise
                anchors.fill: parent
                visible: mask.kind === "dissolve"
                renderStrategy: Canvas.Cooperative
                readonly property real block: Math.max(2, mask.blockSize * mask.scale)
                onBlockChanged: requestPaint()
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()
                onVisibleChanged: if (visible) requestPaint()
                Connections {
                    target: mask
                    function onSeedChanged() { noise.requestPaint() }
                }
                onPaint: {
                    // The mask reads alpha: each block is white at a random opacity.
                    const ctx = getContext("2d")
                    ctx.clearRect(0, 0, width, height)
                    // A small seeded generator so the same seed gives the same order.
                    let s = (mask.seed * 2654435761 + 12345) >>> 0
                    const rand = () => { s = (s * 1664525 + 1013904223) >>> 0; return s / 4294967296 }
                    for (let y = 0; y < height; y += block) {
                        for (let x = 0; x < width; x += block) {
                            ctx.fillStyle = "rgba(255,255,255," + (0.01 + rand() * 0.97).toFixed(3) + ")"
                            ctx.fillRect(x, y, block + 1, block + 1)
                        }
                    }
                }
            }
        }
    }
}
