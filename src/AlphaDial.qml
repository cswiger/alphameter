import QtQuick
import QtQuick.Controls

// An analog panel meter. The needle is sprung, so it eases and overshoots a
// little the way a moving-coil meter does, and the lit arc follows the
// needle rather than the raw value.
Item {
    id: root
    property real level: 0      // 0..1 (a little above 1 for peaks)
    property real alpha: 0      // smoothed alpha share, percent
    property bool noisy: false
    property color textColor: "white"
    property color dimColor: "gray"

    readonly property real sweep: 240
    readonly property real radius: Math.min(width / 2, height * 0.62) * 0.9
    readonly property point pivot: Qt.point(width / 2, height / 2 + radius * 0.32)

    Canvas {
        id: face
        anchors.fill: parent
        property color accent: theme.accent
        onAccentChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            const cx = root.pivot.x, cy = root.pivot.y, r = root.radius
            const a0 = (-root.sweep / 2 - 90) * Math.PI / 180, a1 = (root.sweep / 2 - 90) * Math.PI / 180
            ctx.reset()
            // track
            ctx.lineCap = "butt"
            ctx.lineWidth = r * 0.06
            ctx.strokeStyle = "#202025"
            ctx.beginPath(); ctx.arc(cx, cy, r * 0.86, a0, a1); ctx.stroke()
            // ticks and numbers, 0–10
            ctx.fillStyle = "#9a9aa0"
            ctx.textAlign = "center"
            ctx.textBaseline = "middle"
            ctx.font = Math.round(r * 0.075) + "px sans-serif"
            for (let i = 0; i <= 50; i++) {
                const a = a0 + (a1 - a0) * i / 50
                const major = i % 5 === 0
                const r0 = r * (major ? 0.93 : 0.955), r1 = r * 1.0
                ctx.strokeStyle = major ? "#8a8a90" : "#4a4a50"
                ctx.lineWidth = major ? 2.5 : 1.2
                ctx.beginPath()
                ctx.moveTo(cx + Math.cos(a) * r0, cy + Math.sin(a) * r0)
                ctx.lineTo(cx + Math.cos(a) * r1, cy + Math.sin(a) * r1)
                ctx.stroke()
                if (major) ctx.fillText(String(i / 5), cx + Math.cos(a) * r * 1.09, cy + Math.sin(a) * r * 1.09)
            }
        }
    }

    // The lit part of the arc, up to wherever the needle is right now.
    Canvas {
        id: glow
        anchors.fill: parent
        property real angle: needle.rotation
        property color accent: theme.accent
        onAngleChanged: requestPaint()
        onAccentChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            const cx = root.pivot.x, cy = root.pivot.y, r = root.radius
            const a0 = (-root.sweep / 2 - 90) * Math.PI / 180
            const a = (angle - 90) * Math.PI / 180
            ctx.reset()
            if (a <= a0) return
            ctx.lineWidth = r * 0.06
            ctx.strokeStyle = accent
            ctx.globalAlpha = 0.85
            ctx.beginPath(); ctx.arc(cx, cy, r * 0.86, a0, a); ctx.stroke()
        }
    }

    Label {
        x: root.pivot.x - width / 2
        y: root.pivot.y - root.radius * 0.5
        text: qsTr("ALPHA")
        color: "#5a5a60"
        font.pixelSize: Math.max(12, root.radius * 0.085)
        font.letterSpacing: 4
    }

    Item {
        id: needle
        x: root.pivot.x - width / 2
        y: root.pivot.y - height
        width: Math.max(4, root.radius * 0.022)
        height: root.radius * 0.95
        transformOrigin: Item.Bottom
        rotation: -root.sweep / 2 + root.sweep * Math.min(1.04, Math.max(0, root.level))
        Behavior on rotation { SpringAnimation { spring: 1.4; damping: 0.32; mass: 1.2 } }

        Rectangle {
            anchors.fill: parent
            radius: width / 2
            gradient: Gradient {
                GradientStop { position: 0.0; color: theme.accent }
                GradientStop { position: 0.35; color: "#e8e6e3" }
                GradientStop { position: 1.0; color: "#e8e6e3" }
            }
        }
    }
    Rectangle {
        width: root.radius * 0.12
        height: width
        radius: width / 2
        x: root.pivot.x - width / 2
        y: root.pivot.y - height / 2
        color: "#2a2a30"
        border.color: "#4a4a50"
        border.width: 2
    }

    Column {
        x: root.pivot.x - width / 2
        y: root.pivot.y + root.radius * 0.16
        spacing: 4
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("%1% alpha").arg(root.alpha.toLocaleString(Qt.locale(), 'f', 0))
            color: root.textColor
            font.pixelSize: Math.max(14, root.radius * 0.085)
        }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 6
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 9; height: 9; radius: 4.5
                color: root.noisy ? "#d0574f" : "#3c5a42"
                Behavior on color { ColorAnimation { duration: 200 } }
            }
            Label {
                text: root.noisy ? qsTr("movement — holding") : qsTr("signal steady")
                color: root.noisy ? "#d0574f" : root.dimColor
                font.pixelSize: 12
            }
        }
    }
}
