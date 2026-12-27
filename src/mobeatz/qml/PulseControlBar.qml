import QtQuick 2.15
import "."
import "trainingtext.js" as Texts

// The control of the resistance by the pulse beside every view: state, what it did last and why, one tap to stop.
// The shell gives the views less room for it, so it covers nothing and nothing moves when it is switched on
Rectangle {
    id: bar
    objectName: "pulseControlBar"
    property QtObject control: null // LiveState.pulseControl
    property bool wide: true // left of the view, else below it
    property real insetLeft: 0
    property real insetTop: 0
    property real insetRight: 0
    property real insetBottom: 0
    signal settingsRequested()

    readonly property bool active: control !== null && control.state === 1 // PulseControl.State
    readonly property bool paused: control !== null && control.state === 2
    // After a lost connection one tap is enough, with the same target as before
    readonly property bool goesOn: control !== null && control.interrupted && control.refusal === ""

    width: wide ? 164 + insetLeft : parent.width
    height: wide ? parent.height : 112 + insetBottom
    color: Style.ground

    component Line: Text {
        width: parent.width
        color: Style.dimText
        elide: Text.ElideRight
        wrapMode: Text.WordWrap
        font { family: Style.textFont; pixelSize: 14 }
    }

    MouseArea { // also while it is active: another target
        anchors.fill: parent
        onClicked: bar.settingsRequested()
    }
    Column {
        id: texts
        x: bar.insetLeft + 12
        y: bar.wide ? Math.max(12, bar.insetTop) : 8
        width: bar.wide ? 140 : button.x - x - 12
        spacing: bar.wide ? 6 : 1
        Accessible.role: Accessible.StaticText
        Accessible.name: title.text + ", " + numbers.text + (status.visible ? ", " + status.text : "") + (last.visible ? ", " + last.text : "")
        Line {
            id: title
            objectName: "pulseControlState"
            text: "Pulsregelung " + (bar.active ? "aktiv" : bar.paused ? "pausiert" : "aus")
            color: bar.active ? Style.accent : Style.text
            font { family: Style.boldFont; bold: true; pixelSize: 17 }
        }
        Line {
            id: numbers
            objectName: "pulseControlNumbers"
            text: bar.control ? "Ziel " + bar.control.target + " bpm, bis Stufe " + bar.control.maximumLevel + " (ungeprüft)" : ""
            font.pixelSize: 13
        }
        Line {
            id: status
            objectName: "pulseControlStatus"
            visible: text !== ""
            text: bar.control ? bar.control.status : ""
            color: Style.text
        }
        Line {
            id: last
            objectName: "pulseControlLast"
            visible: text !== ""
            text: bar.control && bar.control.lastText !== "" ? Texts.duration(bar.control.lastSecond) + " " + bar.control.lastText : ""
            maximumLineCount: bar.wide ? 6 : 2
        }
    }
    FrameButton {
        id: button
        objectName: "pulseControlButton"
        x: bar.wide ? bar.insetLeft + 12 : bar.width - bar.insetRight - width - 12
        y: bar.wide ? bar.height - Math.max(12, bar.insetBottom) - height : (112 - height) / 2
        width: bar.wide ? 140 : 132
        height: 64
        text: bar.active ? "Stopp" : bar.goesOn ? "Weiter" : "Einschalten"
        Accessible.name: "Pulsregelung " + (bar.active ? "stoppen" : bar.goesOn ? "fortsetzen" : "einschalten")
        fill: bar.active ? Style.accent : Style.card
        ink: bar.active ? Style.ink : Style.text
        onClicked: bar.active ? bar.control.stop() : bar.goesOn ? bar.control.start() : bar.settingsRequested()
    }
}
