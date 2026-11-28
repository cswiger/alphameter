import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Two short phases that find this session's range: eyes open sets the low
// end of the meter, eyes closed the high end. A chime marks each change, so
// the eyes-closed phase doesn't need the screen.
Item {
    id: root
    property bool eyesClosed: false
    property real progress: 0
    property int secondsLeft: 0
    property color textColor: "white"
    property color dimColor: "gray"

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(parent.width, 560)
        spacing: 16

        Label {
            Layout.alignment: Qt.AlignHCenter
            text: root.eyesClosed ? qsTr("Close your eyes") : qsTr("Eyes open")
            color: root.textColor
            font.pixelSize: 30
            font.weight: Font.DemiBold
        }
        Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: root.eyesClosed
                ? qsTr("Relax and breathe. A chime will tell you when to open them.")
                : qsTr("Rest your gaze softly on the screen and breathe normally.")
            color: root.dimColor
            font.pixelSize: 15
        }

        Canvas {
            id: ring
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 12
            width: 200
            height: 200
            property real progress: root.progress
            property color accent: theme.accent
            onProgressChanged: requestPaint()
            onAccentChanged: requestPaint()
            onPaint: {
                const ctx = getContext("2d")
                const c = width / 2, r = width / 2 - 10
                ctx.reset()
                ctx.lineWidth = 8
                ctx.lineCap = "round"
                ctx.strokeStyle = "#26262b"
                ctx.beginPath(); ctx.arc(c, c, r, 0, 2 * Math.PI); ctx.stroke()
                ctx.strokeStyle = accent
                ctx.beginPath(); ctx.arc(c, c, r, -Math.PI / 2, -Math.PI / 2 + 2 * Math.PI * progress); ctx.stroke()
            }
            Label {
                anchors.centerIn: parent
                text: root.secondsLeft
                color: root.textColor
                font.pixelSize: 54
                font.weight: Font.Light
            }
        }

        Label {
            Layout.alignment: Qt.AlignHCenter
            text: root.eyesClosed ? qsTr("Step 2 of 2") : qsTr("Step 1 of 2")
            color: root.dimColor
            font.pixelSize: 13
        }
    }
}
