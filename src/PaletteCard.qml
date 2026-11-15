import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// How the wallpaper's colours become the scheme: which scheme reads them,
// light or dark, style, contrast and accent. One card, shown both on the
// Wallpapers page (Colours) and the Plugin Suite page, so either changes it.
Card {
    id: card

    readonly property var paletteCfg: (wallpaper.status.settings || {}).palette || ({})
    readonly property var colors: wallpaper.status.palette || ({})
    readonly property var tools: wallpaper.status.tools || ({})

    // A row of chips for one setting.
    component ChipRow: RowLayout {
        id: row
        property string label
        property var choices: []        // [{ value, label }]
        property var value
        signal picked(var value)
        Layout.fillWidth: true
        spacing: 10
        Label { Layout.preferredWidth: 96; text: row.label; color: theme.textSoft; font.pixelSize: 12 }
        Flow {
            Layout.fillWidth: true
            spacing: 6
            Repeater {
                model: row.choices
                Chip {
                    required property var modelData
                    text: modelData.label
                    chosen: row.value === modelData.value
                    onClicked: row.picked(modelData.value)
                }
            }
        }
    }

    // A grid of scheme cards; one for the schemes that read the image's own
    // colours, one for those that arrange hues around its accent.
    component SchemeGrid: GridLayout {
        id: grid
        property var schemes: []
        Layout.fillWidth: true
        columns: Math.max(2, Math.floor(width / 230))
        rowSpacing: 8
        columnSpacing: 8
        Repeater {
            model: grid.schemes
            delegate: Rectangle {
                id: scheme
                required property var modelData
                readonly property bool chosen: (card.paletteCfg.scheme || "material") === modelData.id
                readonly property bool hasTool: modelData.tool !== ""
                readonly property bool installed: hasTool && (card.tools[modelData.id] || "") !== ""
                readonly property color tone: Qt.color(theme.accent)
                Layout.fillWidth: true
                Layout.fillHeight: true
                implicitHeight: schemeText.implicitHeight + 24
                radius: 9
                color: chosen ? Qt.rgba(tone.r, tone.g, tone.b, 0.14) : shover.hovered ? theme.hover : theme.inset
                border.color: chosen ? theme.accent : theme.border
                border.width: chosen ? 2 : 1
                ColumnLayout {
                    id: schemeText
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 12
                    spacing: 4
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: scheme.modelData.name; color: scheme.chosen ? theme.accent : theme.text; font.weight: Font.DemiBold }
                        Item { Layout.fillWidth: true }
                        Label {
                            visible: scheme.hasTool
                            text: scheme.installed ? (card.paletteCfg.engine === "builtin" ? "built-in" : "uses " + scheme.modelData.tool) : "built-in"
                            color: scheme.installed ? theme.accent : theme.textDim
                            font.pixelSize: 10
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        text: scheme.modelData.text
                        color: theme.textMuted
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                    }
                    Label {
                        visible: scheme.hasTool && !scheme.installed
                        text: "<a href='#'>Install " + scheme.modelData.tool + "</a> to use the real thing"
                        color: theme.textMuted
                        linkColor: theme.accent
                        font.pixelSize: 11
                        onLinkActivated: wallpaper.installTool(scheme.modelData.id)
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                    }
                }
                HoverHandler { id: shover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: wallpaper.setOption("palette.scheme", scheme.modelData.id, true) }
            }
        }
    }

    Layout.fillWidth: true
    implicitHeight: schemeColumn.implicitHeight + 32
    ColumnLayout {
        id: schemeColumn
        anchors.fill: parent
        anchors.margins: 16
        spacing: 12
        RowLayout {
            Layout.fillWidth: true
            SectionLabel { text: "Colour scheme" }
            Label {
                Layout.fillWidth: true
                text: card.colors.engineNote || ""
                color: theme.warning
                font.pixelSize: 11
                elide: Text.ElideRight
            }
        }
        Label { text: "From the image"; color: theme.textSoft; font.pixelSize: 12; font.weight: Font.DemiBold }
        SchemeGrid {
            schemes: [
                { id: "material", name: "Material", tool: "", text: "Material You roles from tonal palettes of the wallpaper's key colour. Calm, even, always readable." },
                { id: "matugen", name: "Matugen", tool: "matugen", text: "matugen's tonal-spot scheme, seeded with the accent picked from the wallpaper: Material 3 surfaces, containers and on-colours straight from matugen." },
                { id: "fidelity", name: "Fidelity", tool: "", text: "The accent exactly as it appears in the wallpaper, with surfaces and selections tinted to match. Closest to the image." },
                { id: "wallbash", name: "Wallbash", tool: "", text: "HyDE's wallbash: the image's own main colours carry into surfaces and accents, with its dcol_* sets for templates." },
                { id: "pywal", name: "Pywal", tool: "wal", text: "Terminal colours taken almost straight from the image, as pywal does; runs wal itself when it is installed." },
                { id: "flavours", name: "Flavours", tool: "flavours", text: "A base16 scheme generated from the image by flavours, mapped onto every Omarchy colour." }
            ]
        }
        Label { Layout.topMargin: 4; text: "Harmonies and contrast"; color: theme.textSoft; font.pixelSize: 12; font.weight: Font.DemiBold }
        SchemeGrid {
            schemes: [
                { id: "complementary", name: "Complementary", tool: "", text: "Surfaces from the wallpaper's main colour, accent from the opposite side of the wheel, so it pops against the image." },
                { id: "triadic", name: "Triadic", tool: "", text: "Three hues evenly spaced around the wallpaper's accent; terminal colours lean toward them. Lively but balanced." },
                { id: "duotone", name: "Duotone", tool: "", text: "The wallpaper's two most different colours: one tints the surfaces, the other is the accent." },
                { id: "neon", name: "Neon", tool: "", text: "Near-black surfaces with the wallpaper's most vivid colour turned up, and bright terminal colours. Maximum punch." },
                { id: "classic", name: "Classic", tool: "", text: "The original Studio palette: neutral surfaces, a single accent, standard terminal colours." }
            ]
        }
        SwitchRow {
            label: "Use pywal, matugen and flavours themselves when installed"
            hint: "Off: OmaCraft's built-in versions of those schemes, even when the programs are there. Either way the colours are held to the contrast below."
            checked: card.paletteCfg.engine !== "builtin"
            onToggled: on => wallpaper.setOption("palette.engine", on ? "auto" : "builtin", true)
        }
        ChipRow {
            label: "Mode"
            value: card.paletteCfg.mode || "auto"
            choices: [{ value: "dark", label: "Dark" }, { value: "light", label: "Light" }, { value: "auto", label: "Auto: bright wallpapers go light" }]
            onPicked: v => wallpaper.setOption("palette.mode", v, true)
        }
        ChipRow {
            label: "Style"
            value: card.paletteCfg.style || "balanced"
            choices: [{ value: "balanced", label: "Balanced" }, { value: "vibrant", label: "Vibrant" }, { value: "pastel", label: "Pastel" }, { value: "muted", label: "Muted" }, { value: "mono", label: "Mono" }]
            onPicked: v => wallpaper.setOption("palette.style", v, true)
        }
        ChipRow {
            label: "Contrast"
            value: card.paletteCfg.contrast || "normal"
            choices: [{ value: "soft", label: "Soft 3:1" }, { value: "normal", label: "Normal 4.5:1" }, { value: "high", label: "High 7:1" }, { value: "max", label: "Max 9:1" }]
            onPicked: v => wallpaper.setOption("palette.contrast", v, true)
        }
        Label {
            Layout.fillWidth: true
            Layout.leftMargin: 106
            visible: text !== ""
            text: ({
                soft: "Text and accents at 3:1 or more; surfaces sit closer to the text.",
                normal: "Text and accents at 4.5:1 (WCAG AA); the bar stands clear of the wallpaper.",
                high: "Text and accents at 7:1 (WCAG AAA), with deeper backgrounds.",
                max: "Text and accents at 9:1 on near-black (or near-white) backgrounds: the strongest separation."
            })[card.paletteCfg.contrast || "normal"] || ""
            color: theme.textDim
            font.pixelSize: 11
            wrapMode: Text.WordWrap
        }
        ChipRow {
            label: "Accent from"
            value: card.paletteCfg.accent || "auto"
            choices: [
                { value: "auto", label: "Scheme's pick" },
                { value: "standout", label: "Stand-out colour" },
                { value: "dominant", label: "Main colour" },
                { value: "vivid", label: "Most vivid" },
                { value: "second", label: "Second colour" },
                { value: "complement", label: "Complement" }
            ]
            onPicked: v => wallpaper.setOption("palette.accent", v, true)
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            Label { Layout.preferredWidth: 96; text: "Or a colour"; color: theme.textSoft; font.pixelSize: 12 }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: wallpaper.targetInfo.accentRoles || []
                    Rectangle {
                        id: swatch
                        required property string modelData
                        readonly property bool chosen: card.paletteCfg.accent === modelData
                        width: 26
                        height: 26
                        radius: 13
                        color: card.colors[modelData] || theme.inset
                        border.width: chosen ? 3 : 1
                        border.color: chosen ? theme.text : theme.border
                        ToolTip.visible: swatchHover.hovered
                        ToolTip.text: modelData.replace("_", " ")
                        HoverHandler { id: swatchHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: wallpaper.setOption("palette.accent", swatch.modelData, true) }
                    }
                }
            }
        }
    }
}
