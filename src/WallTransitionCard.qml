import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Layouts

// How the desktop moves from one wallpaper to the next: swww's transitions
// (simple, fade, left/right/top/bottom, wipe, wave, grow, center, any,
// outer) and Studio's own, each with only the options it uses. The stage
// plays the pick on loop with your wallpapers, drawn by the same
// TransitionMask.qml the shell's Studio background uses, so what you see
// here is what the desktop does. Settings go to hyprskin.json through
// hyprskin; the background follows them live.
Card {
    id: card

    readonly property var cfg: ((wallpaper.status.settings || {}).transition) || ({})
    readonly property string type: cfg.type || "grow"
    readonly property int duration: Number(cfg.duration) || 900
    readonly property string easing: cfg.easing || "InOutCubic"
    readonly property string bezier: cfg.bezier || ".54,0,.34,.99"
    readonly property var wave: cfg.wave || [120, 36]
    readonly property real softness: Number(cfg.softness) || 0
    readonly property int blinds: Number(cfg.blinds) || 14
    readonly property int block: Number(cfg.block) || 48
    readonly property var angleCfg: cfg.angle

    // Every effect, and the options each one uses.
    readonly property var effects: [
        { id: "simple", name: "Simple", group: "swww", text: "An even crossfade, no easing.", opts: ["duration"] },
        { id: "fade", name: "Fade", group: "swww", text: "A crossfade on the easing curve.", opts: ["duration", "easing"] },
        { id: "left", name: "Left", group: "swww", text: "Wipes in from the left edge.", opts: ["duration", "easing", "softness"] },
        { id: "right", name: "Right", group: "swww", text: "Wipes in from the right edge.", opts: ["duration", "easing", "softness"] },
        { id: "top", name: "Top", group: "swww", text: "Wipes down from the top.", opts: ["duration", "easing", "softness"] },
        { id: "bottom", name: "Bottom", group: "swww", text: "Wipes up from the bottom.", opts: ["duration", "easing", "softness"] },
        { id: "wipe", name: "Wipe", group: "swww", text: "A straight edge at any angle.", opts: ["duration", "easing", "angle", "softness"] },
        { id: "wave", name: "Wave", group: "swww", text: "A wavy edge at any angle.", opts: ["duration", "easing", "angle", "wave", "softness"] },
        { id: "grow", name: "Grow", group: "swww", text: "A circle growing from a point.", opts: ["duration", "easing", "position", "softness"] },
        { id: "center", name: "Center", group: "swww", text: "A circle growing from the middle.", opts: ["duration", "easing", "softness"] },
        { id: "any", name: "Any", group: "swww", text: "A circle growing from a random point each time.", opts: ["duration", "easing", "softness"] },
        { id: "outer", name: "Outer", group: "swww", text: "A circle closing in on a point.", opts: ["duration", "easing", "position", "softness"] },
        { id: "slant", name: "Slant", group: "studio", text: "Omarchy's own diagonal reveal.", opts: ["duration", "easing", "softness"] },
        { id: "blinds", name: "Blinds", group: "studio", text: "Slats opening together.", opts: ["duration", "easing", "angle", "blinds", "softness"] },
        { id: "dissolve", name: "Dissolve", group: "studio", text: "Blocks appearing in random order.", opts: ["duration", "easing", "block"] },
        { id: "slide", name: "Slide", group: "studio", text: "The new wallpaper slides in over the old.", opts: ["duration", "easing", "direction"] },
        { id: "push", name: "Push", group: "studio", text: "The new wallpaper pushes the old one out.", opts: ["duration", "easing", "direction"] },
        { id: "zoom", name: "Zoom", group: "studio", text: "The old one zooms away as the new one settles.", opts: ["duration", "easing", "position"] },
        { id: "blur", name: "Blur", group: "studio", text: "The new wallpaper comes into focus.", opts: ["duration", "easing"] },
        { id: "random", name: "Random", group: "other", text: "A different effect every change.", opts: ["duration", "easing", "softness"] },
        { id: "none", name: "None", group: "other", text: "Switches at once.", opts: [] }
    ]
    readonly property var current: effects.find(e => e.id === type) || effects[8]
    function uses(opt) { return current.opts.indexOf(opt) !== -1 }
    function set(key, value) { wallpaper.setOption("transition." + key, value) }

    // ---------------------------------------------------------- the stage
    readonly property string toImage: wallpaper.status.current || ""
    readonly property string fromImage: {
        const lib = (wallpaper.library || []).map(x => x.path).filter(p => p && p !== toImage);
        return lib.length ? lib[0] : "";
    }
    // The stage's own pick for random and any, re-rolled each loop.
    property string playing: "grow"
    property real playOriginX: 0.5
    property real playOriginY: 0.5
    property real playAngle: 0
    property int seed: 0
    property real progress: 0
    property bool swapped: false

    readonly property real angle: angleCfg === "random" || angleCfg === undefined || angleCfg === "" || isNaN(Number(angleCfg))
        ? (playing === "wave" ? 45 : 0) : Number(angleCfg)
    readonly property var origins: ({ "center": [0.5, 0.5], "top-left": [0, 0], "top-right": [1, 0], "bottom-left": [0, 1],
                                      "bottom-right": [1, 1], "top": [0.5, 0], "bottom": [0.5, 1], "left": [0, 0.5], "right": [1, 0.5] })
    readonly property var stageKinds: ["simple", "fade", "left", "right", "top", "bottom", "wipe", "wave", "grow", "center",
                                       "any", "outer", "slant", "blinds", "dissolve", "slide", "push", "zoom", "blur"]

    function roll() {
        playing = type === "random" ? stageKinds[Math.floor(Math.random() * stageKinds.length)] : type;
        const pos = cfg.position || "center";
        const o = playing === "center" ? [0.5, 0.5]
                : playing === "any" || pos === "random" ? [Math.random(), Math.random()]
                : (origins[pos] || [0.5, 0.5]);
        playOriginX = o[0];
        playOriginY = o[1];
        playAngle = angleCfg === "random" ? Math.random() * 360 : angle;
        seed += 1;
    }

    function easingType(name) {
        const map = { "Linear": Easing.Linear, "InOutQuad": Easing.InOutQuad, "InOutCubic": Easing.InOutCubic,
                      "OutCubic": Easing.OutCubic, "OutQuint": Easing.OutQuint, "OutExpo": Easing.OutExpo,
                      "InOutExpo": Easing.InOutExpo, "OutBack": Easing.OutBack, "OutBounce": Easing.OutBounce,
                      "InOutSine": Easing.InOutSine, "Bezier": Easing.BezierSpline };
        return map[name] !== undefined ? map[name] : Easing.InOutCubic;
    }
    readonly property var bezierPoints: {
        let p = String(bezier).split(",").map(Number);
        if (p.length !== 4 || p.some(isNaN)) p = [0.54, 0, 0.34, 0.99];
        return [Math.max(0, Math.min(1, p[0])), p[1], Math.max(0, Math.min(1, p[2])), p[3], 1, 1];
    }

    SequentialAnimation {
        id: loop
        running: card.visible && card.type !== "none" && card.toImage !== "" && maskLoader.status === Loader.Ready
        loops: Animation.Infinite
        ScriptAction { script: { card.roll(); card.progress = 0 } }
        PauseAnimation { duration: 700 }
        NumberAnimation {
            target: card
            property: "progress"
            from: 0; to: 1
            duration: Math.max(150, card.duration)
            // The whole curve in one binding: separate bindings for its type
            // and its points write the same value and set each other off.
            easing: {
                const type = card.playing === "simple" ? Easing.Linear : card.easingType(card.easing);
                return type === Easing.BezierSpline ? { type: type, bezierCurve: card.bezierPoints } : { type: type };
            }
        }
        PauseAnimation { duration: 900 }
        ScriptAction { script: { card.swapped = !card.swapped; card.progress = 0 } }
    }

    // ------------------------------------------------------------- layout
    component OptionRow: RowLayout {
        id: orow
        property string label
        property var choices: []
        property var value
        signal picked(var value)
        Layout.fillWidth: true
        spacing: 10
        Label { Layout.preferredWidth: 120; text: orow.label; color: theme.textSoft }
        Flow {
            Layout.fillWidth: true
            spacing: 6
            Repeater {
                model: orow.choices
                Chip {
                    required property var modelData
                    text: modelData.label
                    chosen: orow.value === modelData.value
                    onClicked: orow.picked(modelData.value)
                }
            }
        }
    }

    // A wallpaper, or the theme's colours when there's no second one.
    component Shot: Item {
        id: shot
        property string path
        property color tint: theme.accent
        Rectangle {
            anchors.fill: parent
            visible: shot.path === ""
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: shot.tint }
                GradientStop { position: 1; color: theme.inset }
            }
        }
        Image {
            anchors.fill: parent
            visible: shot.path !== ""
            source: shot.path ? "file://" + shot.path : ""
            sourceSize.width: 840
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            smooth: true
        }
    }

    Layout.fillWidth: true
    implicitHeight: column.implicitHeight + 32

    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.margins: 16
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            SectionLabel { text: "Wallpaper transition" }
            Item { Layout.fillWidth: true }
            Button {
                objectName: "playTransition"
                text: "Play on desktop"
                flat: true
                focusPolicy: Qt.NoFocus
                enabled: card.type !== "none"
                onClicked: wallpaper.previewTransition()
                ToolTip.visible: hovered
                ToolTip.text: "Plays it on the real desktop, from your previous wallpaper to this one"
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 16

            // The stage: last wallpaper to this one, on loop.
            Rectangle {
                id: stage
                Layout.preferredWidth: Math.min(420, card.width * 0.42)
                Layout.preferredHeight: Layout.preferredWidth * 9 / 16
                Layout.alignment: Qt.AlignTop
                radius: 8
                color: theme.inset
                border.color: theme.border
                clip: true

                readonly property string oldPath: card.swapped ? card.toImage : card.fromImage
                readonly property string newPath: card.swapped ? card.fromImage : card.toImage
                readonly property real p: card.progress
                readonly property var dir: ({ "left": [-1, 0], "right": [1, 0], "up": [0, -1], "down": [0, 1] })[card.cfg.direction || "left"] || [-1, 0]
                readonly property bool masked: ["left", "right", "top", "bottom", "wipe", "wave", "grow", "center", "any",
                                                "outer", "slant", "blinds", "dissolve"].indexOf(card.playing) !== -1

                Item {
                    id: frame
                    anchors.fill: parent
                    anchors.margins: 1

                    Shot {
                        id: oldShot
                        width: frame.width
                        height: frame.height
                        path: stage.oldPath
                        tint: theme.textDim
                        x: card.playing === "push" ? stage.dir[0] * width * stage.p : 0
                        y: card.playing === "push" ? stage.dir[1] * height * stage.p : 0
                        scale: card.playing === "zoom" ? 1 + 0.08 * stage.p : 1
                        transformOrigin: Item.Center
                        opacity: card.playing === "zoom" ? 1 - stage.p : 1
                    }

                    Item {
                        id: incoming
                        width: frame.width
                        height: frame.height
                        readonly property bool slides: card.playing === "slide" || card.playing === "push"
                        x: slides ? -stage.dir[0] * width * (1 - stage.p) : 0
                        y: slides ? -stage.dir[1] * height * (1 - stage.p) : 0
                        scale: card.playing === "zoom" ? 1.15 - 0.15 * stage.p : 1
                        opacity: ["simple", "fade", "zoom", "blur"].indexOf(card.playing) !== -1 ? stage.p : 1
                        Shot { anchors.fill: parent; path: stage.newPath }

                        layer.enabled: stage.p > 0 && stage.p < 1 && (stage.masked || card.playing === "blur")
                        layer.smooth: true
                        layer.effect: MultiEffect {
                            maskEnabled: stage.masked && maskLoader.item !== null
                            maskSource: maskLoader.item
                            maskInverted: maskLoader.item ? maskLoader.item.inverted : false
                            maskThresholdMin: maskLoader.item ? maskLoader.item.thresholdMin : 0.5
                            maskSpreadAtMin: maskLoader.item ? maskLoader.item.spread : 0.02
                            blurEnabled: card.playing === "blur"
                            blurMax: 32
                            blur: card.playing === "blur" ? 1 - stage.p : 0
                            autoPaddingEnabled: false
                        }
                        // Before the first frame and after the last, no mask.
                        visible: stage.p > 0
                    }

                    // The desktop's own mask, from the Studio plugin.
                    Loader {
                        id: maskLoader
                        width: frame.width
                        height: frame.height
                        visible: false
                        source: wallpaper.pluginPath ? "file://" + wallpaper.pluginPath + "/TransitionMask.qml" : ""
                        onLoaded: item.visible = false
                        Binding { target: maskLoader.item; property: "kind"; value: card.playing; when: maskLoader.item !== null }
                        Binding { target: maskLoader.item; property: "progress"; value: stage.p; when: maskLoader.item !== null }
                        Binding { target: maskLoader.item; property: "angle"; value: card.playAngle; when: maskLoader.item !== null }
                        Binding { target: maskLoader.item; property: "originX"; value: card.playOriginX; when: maskLoader.item !== null }
                        Binding { target: maskLoader.item; property: "originY"; value: card.playOriginY; when: maskLoader.item !== null }
                        Binding { target: maskLoader.item; property: "waveWidth"; value: Number(card.wave[0]) || 120; when: maskLoader.item !== null }
                        Binding { target: maskLoader.item; property: "waveHeight"; value: Number(card.wave[1]) || 36; when: maskLoader.item !== null }
                        Binding { target: maskLoader.item; property: "blinds"; value: card.blinds; when: maskLoader.item !== null }
                        Binding { target: maskLoader.item; property: "blockSize"; value: card.block; when: maskLoader.item !== null }
                        Binding { target: maskLoader.item; property: "softness"; value: card.softness; when: maskLoader.item !== null }
                        Binding { target: maskLoader.item; property: "seed"; value: card.seed; when: maskLoader.item !== null }
                        // Sizes are in desktop pixels; the stage is a scaled-down desktop.
                        Binding { target: maskLoader.item; property: "scale"; value: frame.width / 1920; when: maskLoader.item !== null }
                    }
                }

                Label {
                    anchors.left: parent.left
                    anchors.bottom: parent.bottom
                    anchors.margins: 8
                    text: card.type === "random" ? "random · " + card.playing : card.current.name
                    color: "white"
                    font.pixelSize: 11
                    font.family: "monospace"
                    style: Text.Outline
                    styleColor: "#a0000000"
                }
                Label {
                    anchors.centerIn: parent
                    visible: maskLoader.status === Loader.Error || (!wallpaper.pluginPath && card.type !== "none")
                    text: "The Studio plugin isn't installed, so there's nothing to preview"
                    color: theme.textMuted
                    font.pixelSize: 11
                }
            }

            // The effects.
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                spacing: 8
                Repeater {
                    model: [{ id: "swww", name: "swww" }, { id: "studio", name: "Studio" }, { id: "other", name: "" }]
                    ColumnLayout {
                        id: group
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 4
                        Label {
                            visible: group.modelData.name !== ""
                            text: group.modelData.name
                            color: theme.textDim
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 6
                            Repeater {
                                model: card.effects.filter(e => e.group === group.modelData.id)
                                Chip {
                                    required property var modelData
                                    text: modelData.name
                                    chosen: card.type === modelData.id
                                    onClicked: card.set("type", modelData.id)
                                    ToolTip.visible: hovered
                                    ToolTip.text: modelData.text
                                    readonly property bool hovered: hoverProbe.hovered
                                    HoverHandler { id: hoverProbe }
                                }
                            }
                        }
                    }
                }
                Label {
                    Layout.fillWidth: true
                    text: card.current.text
                    color: theme.textMuted
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }
            }
        }

        // Only the options the chosen effect uses.
        SliderRow {
            visible: card.uses("duration")
            label: "Duration"
            from: 150; to: 4000; stepSize: 50
            decimals: 0
            suffix: " ms"
            value: card.duration
            onMoved: v => card.set("duration", Math.round(v))
        }
        OptionRow {
            visible: card.uses("easing")
            label: "Easing"
            value: card.easing
            choices: [{ value: "Bezier", label: "Bezier (swww)" }, { value: "InOutCubic", label: "In-out" }, { value: "OutCubic", label: "Out" },
                      { value: "OutExpo", label: "Expo" }, { value: "InOutSine", label: "Sine" }, { value: "OutBack", label: "Back" },
                      { value: "OutBounce", label: "Bounce" }, { value: "Linear", label: "Linear" }]
            onPicked: v => card.set("easing", v)
        }
        RowLayout {
            visible: card.uses("easing") && card.easing === "Bezier"
            Layout.fillWidth: true
            spacing: 10
            Label { Layout.preferredWidth: 120; text: "Curve"; color: theme.textSoft }
            CurveGraph {
                Layout.preferredWidth: 56
                Layout.preferredHeight: 40
                curve: ({ type: "bezier", points: [[card.bezierPoints[0], card.bezierPoints[1]], [card.bezierPoints[2], card.bezierPoints[3]]] })
            }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: [{ value: ".54,0,.34,.99", label: "swww" }, { value: ".25,.1,.25,1", label: "Ease" },
                            { value: ".2,.9,.1,1", label: "Snappy" }, { value: ".7,0,.3,1", label: "Slow middle" },
                            { value: ".34,1.4,.64,1", label: "Overshoot" }]
                    Chip {
                        required property var modelData
                        text: modelData.label
                        chosen: card.bezier.replace(/\s/g, "") === modelData.value
                        onClicked: card.set("bezier", modelData.value)
                    }
                }
                TextField {
                    id: bezierField
                    objectName: "bezierField"
                    width: 150
                    text: card.bezier
                    placeholderText: "x1,y1,x2,y2"
                    font.family: "monospace"
                    font.pixelSize: 12
                    validator: RegularExpressionValidator { regularExpression: /^\s*-?\d*\.?\d+\s*(,\s*-?\d*\.?\d+\s*){3}$/ }
                    onEditingFinished: if (acceptableInput) card.set("bezier", text.replace(/\s/g, ""))
                }
            }
        }
        RowLayout {
            visible: card.uses("angle")
            Layout.fillWidth: true
            spacing: 10
            SliderRow {
                Layout.fillWidth: true
                label: card.type === "blinds" ? "Slat angle" : "Angle"
                from: 0; to: 355; stepSize: 5
                decimals: 0
                suffix: "°"
                value: card.angleCfg === "random" ? 0 : card.angle
                onMoved: v => card.set("angle", Math.round(v))
            }
            Chip {
                text: "Random"
                chosen: card.angleCfg === "random"
                onClicked: card.set("angle", card.angleCfg === "random" ? 45 : "random")
            }
        }
        OptionRow {
            visible: card.uses("position")
            label: card.type === "zoom" ? "Zoom from" : "From"
            value: card.cfg.position || "center"
            choices: [{ value: "center", label: "Centre" }, { value: "top-left", label: "Top left" }, { value: "top", label: "Top" },
                      { value: "top-right", label: "Top right" }, { value: "left", label: "Left" }, { value: "right", label: "Right" },
                      { value: "bottom-left", label: "Bottom left" }, { value: "bottom", label: "Bottom" },
                      { value: "bottom-right", label: "Bottom right" }, { value: "random", label: "Random" }]
            onPicked: v => card.set("position", v)
        }
        OptionRow {
            visible: card.uses("direction")
            label: "Direction"
            value: card.cfg.direction || "left"
            choices: [{ value: "left", label: "Left" }, { value: "right", label: "Right" }, { value: "up", label: "Up" },
                      { value: "down", label: "Down" }, { value: "random", label: "Random" }]
            onPicked: v => card.set("direction", v)
        }
        SliderRow {
            visible: card.uses("wave")
            label: "Wave length"
            from: 20; to: 600; stepSize: 10
            decimals: 0
            suffix: " px"
            value: Number(card.wave[0]) || 120
            onMoved: v => card.set("wave", [Math.round(v), Number(card.wave[1]) || 36])
        }
        SliderRow {
            visible: card.uses("wave")
            label: "Wave height"
            from: 4; to: 200; stepSize: 2
            decimals: 0
            suffix: " px"
            value: Number(card.wave[1]) || 36
            onMoved: v => card.set("wave", [Number(card.wave[0]) || 120, Math.round(v)])
        }
        SliderRow {
            visible: card.uses("blinds")
            label: "Slats"
            from: 2; to: 40; stepSize: 1
            decimals: 0
            value: card.blinds
            onMoved: v => card.set("blinds", Math.round(v))
        }
        SliderRow {
            visible: card.uses("block")
            label: "Block size"
            from: 8; to: 240; stepSize: 4
            decimals: 0
            suffix: " px"
            value: card.block
            onMoved: v => card.set("block", Math.round(v))
        }
        SliderRow {
            visible: card.uses("softness")
            label: "Edge softness"
            from: 0; to: 1; stepSize: 0.05
            decimals: 2
            value: card.softness
            onMoved: v => card.set("softness", Math.round(v * 100) / 100)
        }
    }
}
