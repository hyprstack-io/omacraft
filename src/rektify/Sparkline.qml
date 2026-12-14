import QtQuick
import "."

// A small line chart of recent values (the newest on the right), drawn as
// two series that share one scale.
Canvas {
    id: spark
    property var series: []      // [ [values…], [values…] ]
    property var colors: [theme.accent, "#8ec07c"]
    property int capacity: 60

    onSeriesChanged: requestPaint()
    onWidthChanged: requestPaint()
    renderTarget: Canvas.Image
    antialiasing: true

    onPaint: {
        const ctx = getContext("2d")
        ctx.reset()
        let max = 1
        for (const s of series)
            for (const v of s)
                max = Math.max(max, v)
        const step = width / Math.max(1, capacity - 1)
        for (let k = 0; k < series.length; ++k) {
            const s = series[k]
            if (!s || s.length < 2)
                continue
            const offset = capacity - s.length
            ctx.beginPath()
            for (let i = 0; i < s.length; ++i) {
                const x = (offset + i) * step
                const y = height - 2 - (s[i] / max) * (height - 4)
                if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y)
            }
            ctx.strokeStyle = colors[k % colors.length]
            ctx.lineWidth = 1.5
            ctx.stroke()
            ctx.lineTo((offset + s.length - 1) * step, height)
            ctx.lineTo(offset * step, height)
            ctx.closePath()
            ctx.fillStyle = Qt.rgba(Qt.color(colors[k % colors.length]).r, Qt.color(colors[k % colors.length]).g,
                                    Qt.color(colors[k % colors.length]).b, 0.10)
            ctx.fill()
        }
    }
}
