import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    property color textColor: "white"
    property color dimColor: "gray"
    signal close()
    color: "#d90e0e10"

    MouseArea { anchors.fill: parent; onClicked: root.close() }

    Rectangle {
        anchors.centerIn: parent
        width: grid.implicitWidth + 64
        height: grid.implicitHeight + title.implicitHeight + 72
        color: "#18181c"
        border.color: "#2a2a30"
        radius: theme.radius

        Label {
            id: title
            anchors { top: parent.top; topMargin: 24; horizontalCenter: parent.horizontalCenter }
            text: qsTr("Keys")
            color: root.textColor
            font.pixelSize: 20
            font.weight: Font.DemiBold
        }
        GridLayout {
            id: grid
            anchors { top: title.bottom; topMargin: 18; horizontalCenter: parent.horizontalCenter }
            columns: 2
            columnSpacing: 28
            rowSpacing: 10
            Repeater {
                model: [
                    ["Space", qsTr("Move on: start calibration, or skip it")],
                    ["C", qsTr("Calibrate again")],
                    ["K", qsTr("Check the pads again")],
                    ["R", qsTr("Reconnect to the headband")],
                    ["?", qsTr("Show or hide these keys")],
                    ["Q", qsTr("Quit")]
                ]
                delegate: Item {
                    required property var modelData
                    Layout.columnSpan: 2
                    implicitWidth: row.implicitWidth
                    implicitHeight: row.implicitHeight
                    RowLayout {
                        id: row
                        spacing: 28
                        Label {
                            Layout.preferredWidth: 64
                            text: modelData[0]
                            color: theme.accent
                            font.pixelSize: 15
                            font.family: "monospace"
                        }
                        Label { text: modelData[1]; color: root.textColor; font.pixelSize: 15 }
                    }
                }
            }
        }
    }
}
