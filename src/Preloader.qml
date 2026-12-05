import QtQuick
import QtQuick.Effects

// OmaCraft's preloader: the OMA cube pops up in the middle of the window over
// a light dimming of whatever is underneath, with a loading bar and a short
// line saying what's happening. It shows at launch, when a different page
// opens, and when something is applied or saved.
//
// run(label, minimumMs, ready) shows it (or carries on if it's already up).
// The bar runs to the end over minimumMs; when ready is given, it also waits
// for ready() to be true, holding just short of the end until then, and gives
// up after maxMs so it can never get stuck over the window.
Item {
    id: pre

    // Off in tests and screenshots, which load pages without a person watching.
    property bool allowed: true
    property int maxMs: 4000

    // "", "in" while it works, "out" while it fades.
    property string phase: ""
    readonly property bool showing: phase !== ""
    property real progress: 0
    property string label: ""

    property double startedAt: 0
    property int minimumMs: 600
    property var ready: null

    readonly property color accent: Qt.color(theme.accent)
    // The house gradient: the accent to a neighbour hue, as the borders run.
    readonly property color accent2: Qt.hsla((accent.hslHue + 50 / 360) % 1, Math.max(0.35, accent.hslSaturation),
                                             accent.hslLightness, 1)
    readonly property real s: Math.max(0.8, Math.min(1.4, Math.min(width, height) / 720))

    anchors.fill: parent
    visible: phase !== ""

    function run(text, minimum, readyCheck) {
        if (!allowed)
            return;
        label = text || "";
        minimumMs = Math.max(250, minimum || 600);
        ready = readyCheck || null;
        startedAt = Date.now();
        if (phase === "in") {
            // Already up: start the bar again rather than popping a second time.
            progress = Math.min(progress, 0.12);
        } else {
            outro.stop();
            progress = 0;
            phase = "in";
            intro.restart();
        }
        ticker.start();
    }

    function finish() {
        ticker.stop();
        progress = 1;
        phase = "out";
        outro.restart();
    }

    Timer {
        id: ticker
        interval: 16
        repeat: true
        onTriggered: {
            const elapsed = Date.now() - pre.startedAt;
            const done = !pre.ready || pre.ready() === true;
            const t = Math.min(1, elapsed / pre.minimumMs);
            // Eased towards the end; held at 90% while what it waits for isn't ready.
            const eased = 1 - Math.pow(1 - t, 3);
            const target = done ? eased : Math.min(eased, 0.9);
            pre.progress = Math.max(pre.progress, target);
            if ((t >= 1 && done) || elapsed > pre.maxMs)
                pre.finish();
        }
    }

    // --- the dimming ---
    Rectangle {
        id: veil
        anchors.fill: parent
        color: Qt.rgba(0, 0, 0, theme.dark ? 0.36 : 0.2)
        opacity: 0
    }
    // It covers the window while it's up: clicks and scrolling wait for it.
    MouseArea {
        anchors.fill: parent
        enabled: pre.phase === "in"
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons
        onWheel: wheel => wheel.accepted = true
    }

    Item {
        id: stage
        anchors.centerIn: parent
        width: 220 * pre.s
        height: logoBox.height + 64 * pre.s
        opacity: 0

        // A soft glow in the accent behind the cube, breathing while it works.
        Item {
            id: halo
            anchors.centerIn: logoBox
            width: logoBox.width * 1.6
            height: width
            layer.enabled: true
            layer.effect: MultiEffect {
                blurEnabled: true
                blur: 1
                blurMax: 64
            }
            Rectangle {
                anchors.centerIn: parent
                width: parent.width * 0.6
                height: width
                radius: width / 2
                color: Qt.rgba(pre.accent.r, pre.accent.g, pre.accent.b, theme.dark ? 0.34 : 0.26)
            }
            SequentialAnimation on scale {
                running: pre.phase === "in"
                loops: Animation.Infinite
                NumberAnimation { from: 0.9; to: 1.08; duration: 900; easing.type: Easing.InOutSine }
                NumberAnimation { from: 1.08; to: 0.9; duration: 900; easing.type: Easing.InOutSine }
            }
        }

        // The cube: the logo's shape filled with the accent gradient, with a
        // band of light sweeping across it while it works.
        Item {
            id: logoBox
            anchors.horizontalCenter: parent.horizontalCenter
            y: 0
            width: 156 * pre.s
            height: width
            transformOrigin: Item.Center

            Image {
                id: logoMask
                anchors.fill: parent
                source: "qrc:/oma-cube.png"
                sourceSize: Qt.size(Math.ceil(width * 2 * Screen.devicePixelRatio), Math.ceil(height * 2 * Screen.devicePixelRatio))
                fillMode: Image.PreserveAspectFit
                smooth: true
                mipmap: true
                visible: false
                layer.enabled: true
                layer.smooth: true
                layer.textureSize: Qt.size(width * 2 * Screen.devicePixelRatio, height * 2 * Screen.devicePixelRatio)
            }

            Item {
                id: fill
                anchors.fill: parent
                visible: false
                layer.enabled: true
                layer.smooth: true
                layer.textureSize: Qt.size(width * 2 * Screen.devicePixelRatio, height * 2 * Screen.devicePixelRatio)
                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: pre.accent }
                        GradientStop { position: 1; color: pre.accent2 }
                    }
                }
                Rectangle {
                    id: sweep
                    width: parent.width * 0.34
                    height: parent.height * 2
                    y: -parent.height / 2
                    rotation: 20
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: Qt.rgba(1, 1, 1, 0) }
                        GradientStop { position: 0.5; color: Qt.rgba(1, 1, 1, 0.55) }
                        GradientStop { position: 1; color: Qt.rgba(1, 1, 1, 0) }
                    }
                    NumberAnimation on x {
                        running: pre.phase === "in"
                        loops: Animation.Infinite
                        from: -fill.width * 0.6
                        to: fill.width * 1.3
                        duration: 1100
                        easing.type: Easing.InOutQuad
                    }
                }
            }

            MultiEffect {
                anchors.fill: parent
                source: fill
                maskEnabled: true
                maskSource: logoMask
                // Cut at the logo's half-alpha line, eased over its soft edge.
                maskThresholdMin: 0.35
                maskSpreadAtMin: 0.3
            }
        }

        // The loading bar, in the same gradient, with a bright head.
        Rectangle {
            id: track
            anchors.horizontalCenter: parent.horizontalCenter
            y: logoBox.height + 26 * pre.s
            width: 184 * pre.s
            height: Math.max(3, Math.round(4 * pre.s))
            radius: height / 2
            color: Qt.rgba(1, 1, 1, theme.dark ? 0.12 : 0.0)
            border.width: theme.dark ? 0 : 1
            border.color: Qt.rgba(0, 0, 0, 0.18)

            Rectangle {
                height: parent.height
                width: Math.max(parent.height, parent.width * pre.progress)
                radius: parent.radius
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: pre.accent }
                    GradientStop { position: 1; color: pre.accent2 }
                }
                Rectangle {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.height * 3
                    height: parent.height * 3
                    radius: width / 2
                    color: Qt.rgba(1, 1, 1, 0.5)
                    opacity: pre.progress < 1 ? 0.6 : 0
                    layer.enabled: true
                    layer.effect: MultiEffect { blurEnabled: true; blur: 0.8; blurMax: 16 }
                }
            }
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            y: track.y + track.height + 12 * pre.s
            text: pre.label
            color: theme.dark ? Qt.rgba(1, 1, 1, 0.82) : Qt.rgba(0, 0, 0, 0.72)
            font.pixelSize: Math.round(12 * pre.s)
            font.letterSpacing: 0.4
            textFormat: Text.PlainText
            style: Text.Outline
            styleColor: Qt.rgba(0, 0, 0, theme.dark ? 0.25 : 0)
        }
    }

    // Pops up: the veil comes over, the cube springs up from small with a
    // little overshoot and settles.
    ParallelAnimation {
        id: intro
        NumberAnimation { target: veil; property: "opacity"; from: veil.opacity; to: 1; duration: 160; easing.type: Easing.OutQuad }
        NumberAnimation { target: stage; property: "opacity"; from: 0; to: 1; duration: 140; easing.type: Easing.OutQuad }
        NumberAnimation { target: logoBox; property: "scale"; from: 0.45; to: 1; duration: 420; easing.type: Easing.OutBack; easing.overshoot: 2.2 }
        NumberAnimation { target: logoBox; property: "y"; from: 18 * pre.s; to: 0; duration: 420; easing.type: Easing.OutCubic }
    }
    // And goes: the cube lifts a touch as everything fades.
    SequentialAnimation {
        id: outro
        PauseAnimation { duration: 90 }
        ParallelAnimation {
            NumberAnimation { target: stage; property: "opacity"; to: 0; duration: 220; easing.type: Easing.InQuad }
            NumberAnimation { target: logoBox; property: "scale"; to: 1.08; duration: 220; easing.type: Easing.InQuad }
            NumberAnimation { target: veil; property: "opacity"; to: 0; duration: 260; easing.type: Easing.InQuad }
        }
        ScriptAction { script: pre.phase = "" }
    }
}
