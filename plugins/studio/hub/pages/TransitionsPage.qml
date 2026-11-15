import QtQuick
import QtQuick.Layouts
import qs.Commons
import qs.Ui
import ".."

// How a new wallpaper arrives, and how it fills the screen.
Flickable {
  id: page

  property var hub
  property var store
  property var launcher

  contentHeight: column.implicitHeight
  clip: true
  boundsBehavior: Flickable.StopAtBounds

  readonly property string type: page.store.transition.type || "grow"

  readonly property var transition: page.store.transition || ({})
  readonly property var styles: [
    { value: "simple", label: "Simple", glyph: "◑", description: "swww: an even crossfade", opts: [] },
    { value: "fade", label: "Fade", glyph: "◐", description: "swww: crossfade on the easing curve", opts: [] },
    { value: "left", label: "Left", glyph: "▶", description: "swww: wipes in from the left", opts: ["softness"] },
    { value: "right", label: "Right", glyph: "◀", description: "swww: wipes in from the right", opts: ["softness"] },
    { value: "top", label: "Top", glyph: "▼", description: "swww: wipes down from the top", opts: ["softness"] },
    { value: "bottom", label: "Bottom", glyph: "▲", description: "swww: wipes up from the bottom", opts: ["softness"] },
    { value: "wipe", label: "Wipe", glyph: "◩", description: "swww: a straight edge at any angle", opts: ["angle", "softness"] },
    { value: "wave", label: "Wave", glyph: "≈", description: "swww: a wavy edge at any angle", opts: ["angle", "wave", "softness"] },
    { value: "grow", label: "Grow", glyph: "◉", description: "swww: circle from the origin", opts: ["origin", "softness"] },
    { value: "center", label: "Center", glyph: "⊙", description: "swww: circle from the middle", opts: ["softness"] },
    { value: "any", label: "Any", glyph: "⁘", description: "swww: circle from a random point", opts: ["softness"] },
    { value: "outer", label: "Outer", glyph: "◎", description: "swww: iris closing in", opts: ["origin", "softness"] },
    { value: "slant", label: "Slant", glyph: "◢", description: "The stock Omarchy diagonal reveal", opts: ["softness"] },
    { value: "blinds", label: "Blinds", glyph: "☰", description: "Slats opening together", opts: ["angle", "blinds", "softness"] },
    { value: "dissolve", label: "Dissolve", glyph: "▦", description: "Blocks in random order", opts: ["block"] },
    { value: "blur", label: "Blur", glyph: "◌", description: "The new image sharpens out of a blur", opts: [] },
    { value: "zoom", label: "Zoom", glyph: "⊕", description: "Old zooms out, new settles in", opts: ["origin"] },
    { value: "slide", label: "Slide", glyph: "⇥", description: "New slides in over the old", opts: ["direction"] },
    { value: "push", label: "Push", glyph: "⇉", description: "New pushes the old off-screen", opts: ["direction"] },
    { value: "random", label: "Random", glyph: "⚄", description: "A different one each time", opts: ["softness"] },
    { value: "none", label: "None", glyph: "■", description: "Instant", opts: [] }
  ]
  readonly property var currentOpts: (styles.find(function(s) { return s.value === page.type }) || { opts: [] }).opts
  function uses(opt) { return page.currentOpts.indexOf(opt) !== -1 }

  // A number on a slider, saved when let go.
  component NumberRow: SettingRow {
    id: nrow
    property real minimum: 0
    property real maximum: 1
    property real step: 1
    property bool integer: true
    property real value: 0
    property string unit: ""
    property int decimals: 0
    signal released(real value)
    Layout.fillWidth: true
    foreground: page.hub.fg
    fontFamily: page.hub.fontFamily
    PanelSlider {
      id: numberSlider
      width: Style.space(320)
      anchors.verticalCenter: parent.verticalCenter
      minimum: nrow.minimum
      maximum: nrow.maximum
      step: nrow.step
      integer: nrow.integer
      trackColor: Util.alpha(page.hub.fg, 0.18)
      fillColor: page.hub.accent
      knobColor: page.hub.fg
      value: nrow.value
      onReleased: function(value) { nrow.released(value) }
    }
    Text {
      anchors.verticalCenter: parent.verticalCenter
      text: Number(numberSlider.liveValue).toFixed(nrow.decimals) + nrow.unit
      color: page.hub.fg
      font.family: page.hub.fontFamily
      font.pixelSize: Style.font.bodySmall
      font.bold: true
    }
  }

  ColumnLayout {
    id: column
    width: page.width
    spacing: Style.space(14)

    PageHeader {
      Layout.fillWidth: true
      title: "Transitions"
      subtitle: "Pick how wallpapers change. Applies to every change: from Studio, auto-change, the background switcher and omarchy theme set."
      foreground: page.hub.fg
      fontFamily: page.hub.fontFamily

      Button {
        text: "Try it"
        iconText: String.fromCodePoint(0xF040A)
        tooltipText: "Switch to the next wallpaper to see the transition"
        fontSize: Style.font.bodySmall
        foreground: page.hub.fg
        fontFamily: page.hub.fontFamily
        bordered: true
        iconSpinning: page.store.applying && page.store.busyTarget === "next"
        onClicked: page.store.runAction(["next"])
      }
    }

    SectionLabel { Layout.fillWidth: true; text: "Style"; foreground: page.hub.fg; fontFamily: page.hub.fontFamily }

    GridLayout {
      Layout.fillWidth: true
      columns: Math.max(3, Math.floor(page.width / Style.space(170)))
      columnSpacing: Style.space(8)
      rowSpacing: Style.space(8)

      Repeater {
        model: page.styles
        ActionCard {
          required property var modelData
          Layout.fillWidth: true
          implicitHeight: Style.space(84)
          glyph: modelData.glyph
          title: modelData.label
          description: modelData.description
          highlighted: page.type === modelData.value
          badge: page.type === modelData.value ? "✓ in use" : ""
          foreground: page.hub.fg
          accent: page.hub.accent
          fontFamily: page.hub.fontFamily
          onClicked: page.store.setOption("transition.type", modelData.value)
        }
      }
    }

    SectionLabel { Layout.fillWidth: true; text: "Motion"; foreground: page.hub.fg; fontFamily: page.hub.fontFamily }

    SettingRow {
      Layout.fillWidth: true
      label: "Duration"
      foreground: page.hub.fg
      fontFamily: page.hub.fontFamily
      PanelSlider {
        id: durationSlider
        width: Style.space(320)
        anchors.verticalCenter: parent.verticalCenter
        minimum: 100
        maximum: 3000
        step: 50
        integer: true
        trackColor: Util.alpha(page.hub.fg, 0.18)
        fillColor: page.hub.accent
        knobColor: page.hub.fg
        value: Number(page.store.transition.duration) || 900
        onReleased: function(value) { page.store.setOption("transition.duration", Math.round(value)) }
      }
      Text {
        anchors.verticalCenter: parent.verticalCenter
        text: Math.round(durationSlider.liveValue) + " ms"
        color: page.hub.fg
        font.family: page.hub.fontFamily
        font.pixelSize: Style.font.bodySmall
        font.bold: true
      }
    }

    SettingRow {
      Layout.fillWidth: true
      label: "Easing"
      foreground: page.hub.fg
      fontFamily: page.hub.fontFamily
      Dropdown {
        width: Style.space(180)
        showLabel: false
        options: ["Bezier", "InOutCubic", "OutCubic", "OutQuint", "OutExpo", "InOutExpo", "InOutSine", "OutBack", "OutBounce", "Linear"]
        value: page.store.transition.easing || "InOutCubic"
        foreground: page.hub.fg
        fontFamily: page.hub.fontFamily
        onChanged: function(v) { page.store.setOption("transition.easing", v) }
      }
    }

    SettingRow {
      Layout.fillWidth: true
      label: "Direction"
      foreground: page.hub.fg
      fontFamily: page.hub.fontFamily
      visible: page.uses("direction")
      ButtonGroup {
        options: ["left", "right", "up", "down", "random"]
        value: page.store.transition.direction || "left"
        foreground: page.hub.fg
        fontFamily: page.hub.fontFamily
        fontSize: Style.font.bodySmall
        onChanged: function(v) { page.store.setOption("transition.direction", v) }
      }
    }

    SettingRow {
      Layout.fillWidth: true
      label: "Origin"
      foreground: page.hub.fg
      fontFamily: page.hub.fontFamily
      visible: page.uses("origin")
      ButtonGroup {
        options: ["center", "top-left", "top", "top-right", "left", "right", "bottom-left", "bottom", "bottom-right", "random"]
        value: page.store.transition.position || "center"
        foreground: page.hub.fg
        fontFamily: page.hub.fontFamily
        fontSize: Style.font.bodySmall
        onChanged: function(v) { page.store.setOption("transition.position", v) }
      }
    }

    SettingRow {
      Layout.fillWidth: true
      label: "Bezier"
      foreground: page.hub.fg
      fontFamily: page.hub.fontFamily
      visible: (page.transition.easing || "") === "Bezier"
      ButtonGroup {
        options: [
          { value: ".54,0,.34,.99", label: "swww", tooltip: "swww's default curve" },
          { value: ".25,.1,.25,1", label: "Ease" },
          { value: ".2,.9,.1,1", label: "Snappy" },
          { value: ".7,0,.3,1", label: "Slow middle" },
          { value: ".34,1.4,.64,1", label: "Overshoot" }
        ]
        value: page.transition.bezier || ".54,0,.34,.99"
        foreground: page.hub.fg
        fontFamily: page.hub.fontFamily
        fontSize: Style.font.bodySmall
        onChanged: function(v) { page.store.setOption("transition.bezier", v) }
      }
    }

    NumberRow {
      label: page.type === "blinds" ? "Slat angle" : "Angle"
      visible: page.uses("angle")
      maximum: 355; step: 5; unit: "°"
      value: isNaN(Number(page.transition.angle)) ? (page.type === "wave" ? 45 : 0) : Number(page.transition.angle)
      onReleased: function(v) { page.store.setOption("transition.angle", Math.round(v)) }
    }
    NumberRow {
      label: "Wave length"
      visible: page.uses("wave")
      minimum: 20; maximum: 600; step: 10; unit: " px"
      value: Number((page.transition.wave || [120, 36])[0]) || 120
      onReleased: function(v) { page.store.setOption("transition.wave", [Math.round(v), Number((page.transition.wave || [120, 36])[1]) || 36]) }
    }
    NumberRow {
      label: "Wave height"
      visible: page.uses("wave")
      minimum: 4; maximum: 200; step: 2; unit: " px"
      value: Number((page.transition.wave || [120, 36])[1]) || 36
      onReleased: function(v) { page.store.setOption("transition.wave", [Number((page.transition.wave || [120, 36])[0]) || 120, Math.round(v)]) }
    }
    NumberRow {
      label: "Slats"
      visible: page.uses("blinds")
      minimum: 2; maximum: 40
      value: Number(page.transition.blinds) || 14
      onReleased: function(v) { page.store.setOption("transition.blinds", Math.round(v)) }
    }
    NumberRow {
      label: "Block size"
      visible: page.uses("block")
      minimum: 8; maximum: 240; step: 4; unit: " px"
      value: Number(page.transition.block) || 48
      onReleased: function(v) { page.store.setOption("transition.block", Math.round(v)) }
    }
    NumberRow {
      label: "Edge softness"
      visible: page.uses("softness")
      maximum: 1; step: 0.05; integer: false; decimals: 2
      value: Number(page.transition.softness) || 0
      onReleased: function(v) { page.store.setOption("transition.softness", Math.round(v * 100) / 100) }
    }

    SectionLabel { Layout.fillWidth: true; text: "Fill"; foreground: page.hub.fg; fontFamily: page.hub.fontFamily }

    SettingRow {
      Layout.fillWidth: true
      label: "Fit"
      foreground: page.hub.fg
      fontFamily: page.hub.fontFamily
      ButtonGroup {
        options: [
          { value: "crop", label: "Crop", tooltip: "Cover the screen" },
          { value: "fit", label: "Fit", tooltip: "Letterboxed in the theme background" },
          { value: "stretch", label: "Stretch" },
          { value: "center", label: "Center", tooltip: "Native size" },
          { value: "tile", label: "Tile" }
        ]
        value: page.store.cfg.fill || "crop"
        foreground: page.hub.fg
        fontFamily: page.hub.fontFamily
        fontSize: Style.font.bodySmall
        onChanged: function(v) { page.store.setOption("fill", v) }
      }
    }
  }
}
