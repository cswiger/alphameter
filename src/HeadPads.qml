import QtQuick
import QtQuick.Controls

// The head seen from above, nose at the top, with the four pads where the
// band puts them: T3/T4 above the ears, O1/O2 at the back.
Item {
    id: root
    property var channels: []
    property var resistances: []
    property real goodOhms: 500000
    property real usableOhms: 2000000

    readonly property real size: Math.min(width, height) * 0.82
    readonly property var positions: ({
        "T3": Qt.point(-0.98, 0.05), "T4": Qt.point(0.98, 0.05),
        "O1": Qt.point(-0.42, 0.9), "O2": Qt.point(0.42, 0.9)
    })

    function padColor(ohms) {
        if (ohms < goodOhms) return "#5fb36b"
        if (ohms < usableOhms) return "#e0a63a"
        return "#d0574f"
    }
    function ohmsText(ohms) {
        if (ohms >= 1e8) return "—"
        if (ohms >= 1e6) return qsTr("%1 MΩ").arg((ohms / 1e6).toLocaleString(Qt.locale(), 'f', 1))
        return qsTr("%1 kΩ").arg((ohms / 1e3).toLocaleString(Qt.locale(), 'f', 0))
    }

    Canvas {
        id: head
        anchors.centerIn: parent
        width: root.size
        height: root.size
        onWidthChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            const r = width * 0.36, cx = width / 2, cy = height / 2
            ctx.reset()
            ctx.strokeStyle = "#3a3a40"
            ctx.lineWidth = 3
            // nose
            ctx.beginPath()
            ctx.moveTo(cx - r * 0.16, cy - r * 0.97)
            ctx.lineTo(cx, cy - r * 1.18)
            ctx.lineTo(cx + r * 0.16, cy - r * 0.97)
            ctx.stroke()
            // ears
            for (const side of [-1, 1]) {
                ctx.beginPath()
                ctx.ellipse(cx + side * r * 1.0 - r * 0.09, cy - r * 0.2, r * 0.18, r * 0.4)
                ctx.stroke()
            }
            // head
            ctx.fillStyle = "#16161a"
            ctx.beginPath()
            ctx.arc(cx, cy, r, 0, 2 * Math.PI)
            ctx.fill()
            ctx.stroke()
            // the band, ear to ear around the back
            ctx.strokeStyle = "#2a2a30"
            ctx.lineWidth = 10
            ctx.beginPath()
            ctx.arc(cx, cy, r * 0.93, -0.12 * Math.PI, 1.12 * Math.PI)
            ctx.stroke()
        }
    }

    Repeater {
        model: root.channels
        delegate: Item {
            required property string modelData
            required property int index
            readonly property point p: root.positions[modelData] || Qt.point(0, 0)
            readonly property real ohms: root.resistances.length > index ? root.resistances[index] : 1e9
            readonly property real r: root.size * 0.36
            x: root.width / 2 + p.x * r - width / 2
            y: root.height / 2 + p.y * r - pad.height / 2
            width: 120
            height: pad.height + label.height + 6

            Rectangle {
                id: pad
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.max(34, root.size * 0.09)
                height: width
                radius: width / 2
                color: root.padColor(ohms)
                border.color: Qt.lighter(color, 1.3)
                border.width: 2
                Behavior on color { ColorAnimation { duration: 300 } }
                Label {
                    anchors.centerIn: parent
                    text: modelData
                    color: "#101012"
                    font.pixelSize: Math.max(12, pad.width * 0.34)
                    font.weight: Font.Bold
                }
            }
            Label {
                id: label
                anchors { top: pad.bottom; topMargin: 6; horizontalCenter: parent.horizontalCenter }
                text: root.ohmsText(ohms)
                color: "#c8c6c3"
                font.pixelSize: 14
            }
        }
    }
}
