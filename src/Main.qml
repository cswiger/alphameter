import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtMultimedia

ApplicationWindow {
    id: win
    width: 960
    height: 720
    minimumWidth: 640
    minimumHeight: 560
    visible: true
    title: qsTr("Alpha Meter")
    color: "#0e0e10"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    readonly property color textColor: "#e8e6e3"
    readonly property color dimColor: "#8a8a90"
    property bool helpVisible: false

    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Esc"; context: Qt.ApplicationShortcut; enabled: win.helpVisible; onActivated: win.helpVisible = false }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; onActivated: Qt.quit() }
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; onActivated: backend.advance() }
    Shortcut { sequence: "C"; context: Qt.ApplicationShortcut; onActivated: backend.recalibrate() }
    Shortcut { sequence: "K"; context: Qt.ApplicationShortcut; onActivated: backend.checkContact() }
    Shortcut { sequence: "R"; context: Qt.ApplicationShortcut; onActivated: backend.reconnect() }

    SoundEffect { id: chime; source: "qrc:/chime.wav"; volume: 0.7 }
    Connections {
        target: backend
        function onCue() { chime.play() }
    }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        // Header: what's connected, and how charged it is.
        RowLayout {
            id: header
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
            Label {
                text: qsTr("Alpha Meter")
                color: win.textColor
                font.pixelSize: 18
                font.weight: Font.DemiBold
            }
            Label {
                visible: backend.deviceName !== ""
                text: "·  " + backend.deviceName
                color: win.dimColor
                font.pixelSize: 15
            }
            Rectangle {
                visible: backend.demo
                color: theme.accent
                radius: Math.min(4, theme.radius)
                implicitWidth: demoLabel.implicitWidth + 12
                implicitHeight: demoLabel.implicitHeight + 4
                Label {
                    id: demoLabel
                    anchors.centerIn: parent
                    text: qsTr("DEMO")
                    color: theme.accentForeground
                    font.pixelSize: 11
                    font.weight: Font.Bold
                }
            }
            Item { Layout.fillWidth: true }
            Label {
                visible: backend.battery >= 0
                text: qsTr("Battery %1%").arg(backend.battery)
                color: backend.battery >= 0 && backend.battery < 20 ? "#d0574f" : win.dimColor
                font.pixelSize: 14
            }
        }

        Item {
            id: content
            anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: footer.top; margins: 20 }

            // Connecting
            ColumnLayout {
                anchors.centerIn: parent
                visible: backend.phase === "connecting"
                spacing: 18
                BusyIndicator { Layout.alignment: Qt.AlignHCenter; running: parent.visible }
                Label {
                    Layout.alignment: Qt.AlignHCenter
                    text: backend.status || qsTr("Starting…")
                    color: win.textColor
                    font.pixelSize: 18
                }
                Label {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("Switch the headband on and close the phone app.")
                    color: win.dimColor
                    font.pixelSize: 14
                }
            }

            // Problem
            ColumnLayout {
                anchors.centerIn: parent
                width: Math.min(parent.width, 560)
                visible: backend.phase === "problem"
                spacing: 14
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: backend.status
                    color: win.textColor
                    font.pixelSize: 18
                }
                Label {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("Press R to try again")
                    color: theme.accent
                    font.pixelSize: 15
                }
            }

            // Settle the pads
            ColumnLayout {
                anchors.fill: parent
                visible: backend.phase === "settle"
                spacing: 10
                Label {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("Settle the pads")
                    color: win.textColor
                    font.pixelSize: 24
                    font.weight: Font.DemiBold
                }
                Label {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.maximumWidth: content.width
                    wrapMode: Text.WordWrap
                    horizontalAlignment: Text.AlignHCenter
                    text: qsTr("Adjust the band until every pad turns green. It moves on by itself once they hold steady.")
                    color: win.dimColor
                    font.pixelSize: 14
                }
                HeadPads {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    channels: backend.channels
                    resistances: backend.resistances
                    goodOhms: backend.goodOhms()
                    usableOhms: backend.usableOhms()
                }
                ProgressBar {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 280
                    value: backend.settleProgress
                }
            }

            CalibrationPanel {
                anchors.fill: parent
                visible: backend.phase === "calibrate-open" || backend.phase === "calibrate-closed"
                eyesClosed: backend.phase === "calibrate-closed"
                progress: backend.phaseProgress
                secondsLeft: backend.phaseSecondsLeft
                textColor: win.textColor
                dimColor: win.dimColor
            }

            // The meter
            ColumnLayout {
                anchors.fill: parent
                visible: backend.phase === "meter"
                spacing: 8
                AlphaDial {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 260
                    level: backend.level
                    alpha: backend.alpha
                    noisy: backend.noisy
                    textColor: win.textColor
                    dimColor: win.dimColor
                }
                AlphaTrend {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.max(70, content.height * 0.17)
                    history: backend.history
                    seconds: backend.sessionSeconds
                    dimColor: win.dimColor
                }
                Label {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("Your range: %1% eyes open to %2% eyes closed")
                        .arg(backend.rangeLow.toLocaleString(Qt.locale(), 'f', 0))
                        .arg(backend.rangeHigh.toLocaleString(Qt.locale(), 'f', 0))
                    color: win.dimColor
                    font.pixelSize: 13
                }
            }
        }

        // Footer: a notice when there is one, and the keys for this step.
        ColumnLayout {
            id: footer
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 16 }
            spacing: 6
            Label {
                Layout.fillWidth: true
                visible: backend.notice !== ""
                text: backend.notice
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
                color: theme.accent
                font.pixelSize: 13
            }
            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                color: win.dimColor
                font.pixelSize: 12
                text: {
                    switch (backend.phase) {
                    case "settle": return qsTr("Space continue anyway  ·  ? keys  ·  Q quit")
                    case "calibrate-open":
                    case "calibrate-closed": return qsTr("Space skip calibration  ·  ? keys  ·  Q quit")
                    case "meter": return qsTr("C calibrate  ·  K contact check  ·  ? keys  ·  Q quit")
                    case "problem": return qsTr("R reconnect  ·  Q quit")
                    default: return qsTr("? keys  ·  Q quit")
                    }
                }
            }
        }

        HelpOverlay {
            anchors.fill: parent
            visible: win.helpVisible
            textColor: win.textColor
            dimColor: win.dimColor
            onClose: win.helpVisible = false
        }
    }
}
