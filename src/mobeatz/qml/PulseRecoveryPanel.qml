import QtQuick 2.15
import "."

// The Pulserholung on the summary: the countdown until a minute after the exertion, then by how much the pulse has fallen
Rectangle {
    id: panel
    property QtObject recovery // PulseRecovery
    property string trainingId: ""
    property bool landscape: false

    readonly property string shownState: recovery && trainingId !== "" && recovery.trainingId === trainingId ? recovery.state : ""
    readonly property bool measuring: shownState === "measuring"
    readonly property bool measured: shownState === "measured"
    readonly property var earlier: recovery ? recovery.earlier : ({})
    function beats(count) { return count === 1 ? "1 Schlag" : count + " Schläge" }

    objectName: "recoveryPanel"
    visible: shownState !== ""
    height: Math.max(texts.height, skip.visible && landscape ? skip.height : 0) + 28 + (skip.visible && !landscape ? skip.height + 12 : 0)
    radius: 16
    color: Style.card

    component Note: Text {
        width: parent.width
        color: Style.dimText
        wrapMode: Text.WordWrap
        font { family: Style.textFont; pixelSize: 15 }
    }

    Text {
        id: seconds
        objectName: "recoverySeconds"
        visible: panel.measuring
        x: 16
        width: 76
        anchors.verticalCenter: texts.verticalCenter
        horizontalAlignment: Text.AlignHCenter
        text: panel.recovery ? panel.recovery.secondsLeft : ""
        color: Style.accent
        font { family: Style.numberFont; pixelSize: 44 }
        Accessible.role: Accessible.StaticText
        Accessible.name: "Noch " + text + " Sekunden"
    }
    Column {
        id: texts
        x: panel.measuring ? 108 : 16
        y: 14
        width: parent.width - x - 16 - (skip.visible && panel.landscape ? skip.width + 16 : 0)
        spacing: 4
        Text {
            objectName: "recoveryTitle"
            width: parent.width
            text: panel.measuring ? "Pulserholung: bleib stehen"
                  : !panel.measured ? "Pulserholung: kein Wert"
                  : panel.recovery.drop > 0 ? "Pulserholung: " + panel.beats(panel.recovery.drop) + " in 60 s"
                                            : "Pulserholung: Puls in 60 s nicht gefallen"
            color: Style.text
            wrapMode: Text.WordWrap
            font { family: Style.boldFont; bold: true; pixelSize: 18 }
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }
        Note {
            objectName: "recoveryText"
            text: panel.measuring ? (panel.recovery.pulse > 0 ? "Puls jetzt " + panel.recovery.pulse : "Gerade kein Puls")
                                    + ", beim Aufhören " + panel.recovery.before + " bpm."
                  : panel.measured ? "Von " + panel.recovery.before + " auf " + panel.recovery.after + " bpm."
                  : panel.shownState === "moved" ? "Du hast weitergetreten. Die Messung braucht eine Minute im Stehen."
                                   : "Am Ende der 60 Sekunden kam kein verlässlicher Puls an."
        }
        Note {
            objectName: "recoveryHint"
            visible: text !== ""
            text: panel.measuring ? "Bei Schwindel locker weitertreten und überspringen."
                  : panel.measured && panel.earlier.value !== undefined
                    ? "Bei der Messung davor, am " + Qt.formatDate(panel.earlier.date, "dd.MM.yyyy") + ": "
                      + (panel.earlier.value > 0 ? panel.beats(panel.earlier.value) + "." : "nicht gefallen.")
                    : ""
        }
    }
    FrameButton {
        id: skip
        objectName: "skipRecovery"
        visible: panel.measuring
        anchors { right: parent.right; rightMargin: 14; bottom: parent.bottom; bottomMargin: 14 }
        text: "Überspringen"
        onClicked: panel.recovery.cancel()
    }
}
