import QtQuick
import QtQuick.Controls

// The last three minutes of the meter, newest on the right, so a slow
// settling into alpha is visible even when the needle is busy.
Item {
    id: root
    property var history: []
    property real seconds: 0
    property color dimColor: "gray"
    readonly property int slots: 360

    function clock(s) {
        const m = Math.floor(s / 60), r = Math.floor(s % 60)
        return m + ":" + (r < 10 ? "0" : "") + r
    }

    Canvas {
        id: plot
        anchors { fill: parent; bottomMargin: 18 }
        property var points: root.history
        property color accent: theme.accent
        onPointsChanged: requestPaint()
        onAccentChanged: requestPaint()
        onWidthChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            ctx.strokeStyle = "#202025"
            ctx.lineWidth = 1
            for (const f of [0, 0.5, 1]) {
                const y = Math.round(height - f * height) + 0.5
                ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(width, y); ctx.stroke()
            }
            const d = points
            if (!d || d.length < 2) return
            const step = width / (root.slots - 1)
            const x0 = width - (d.length - 1) * step
            const yOf = v => height - Math.min(1, Math.max(0, v)) * height
            ctx.beginPath()
            ctx.moveTo(x0, height)
            for (let i = 0; i < d.length; i++) ctx.lineTo(x0 + i * step, yOf(d[i]))
            ctx.lineTo(width, height)
            ctx.closePath()
            ctx.fillStyle = accent
            ctx.globalAlpha = 0.18
            ctx.fill()
            ctx.globalAlpha = 1
            ctx.beginPath()
            for (let i = 0; i < d.length; i++) {
                const x = x0 + i * step, y = yOf(d[i])
                if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y)
            }
            ctx.strokeStyle = accent
            ctx.lineWidth = 2
            ctx.stroke()
        }
    }
    Label {
        anchors { left: parent.left; bottom: parent.bottom }
        text: qsTr("last 3 minutes")
        color: root.dimColor
        font.pixelSize: 11
    }
    Label {
        anchors { right: parent.right; bottom: parent.bottom }
        text: qsTr("session %1").arg(root.clock(root.seconds))
        color: root.dimColor
        font.pixelSize: 11
    }
}
