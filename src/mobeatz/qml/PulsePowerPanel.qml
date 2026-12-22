import QtQuick 2.15
import "."
import "trainingtext.js" as Texts

// The Puls-Leistungs-Kurve of one training: chart, what it means, and the values out of it
Column {
    id: panel
    property var curve: ({}) // of PulsePower::toVariant()
    property bool loops: false
    readonly property bool hasBand: (curve.band || []).length > 0

    spacing: 8
    visible: curve.loops !== undefined

    component Note: Text {
        width: parent.width
        color: Style.dimText
        wrapMode: Text.WordWrap
        font { family: Style.textFont; pixelSize: 15 }
    }
    component Value: Column {
        id: value
        property string name
        property string number // empty: there is none, the text says why
        property string text
        width: parent.width
        spacing: 1
        Item {
            width: parent.width
            height: 24
            Text { text: value.name; color: Style.text; font { family: Style.boldFont; bold: true; pixelSize: 16 } }
            Text {
                objectName: value.objectName + "Number"
                anchors.right: parent.right
                text: value.number !== "" ? value.number : "–"
                color: Style.text
                font { family: Style.boldFont; bold: true; pixelSize: 18 }
            }
        }
        Note { objectName: value.objectName + "Text"; text: value.text }
    }

    Text {
        text: "Puls-Leistungs-Kurve"
        color: Style.text
        font { family: Style.boldFont; bold: true; pixelSize: 17 }
    }
    Flow {
        width: parent.width
        spacing: 6
        Choice { objectName: "curveBand"; text: "Bereinigtes Band"; selected: !panel.loops; onClicked: panel.loops = false }
        Choice { objectName: "curveLoops"; text: "Wie gemessen"; selected: panel.loops; onClicked: panel.loops = true }
    }
    PulsePowerChart {
        objectName: "curveChart"
        width: parent.width
        curves: panel.visible ? [panel.curve] : []
        loops: panel.loops
    }
    Row {
        visible: panel.loops || panel.hasBand
        spacing: 8
        Note { width: implicitWidth; text: "Anfang"; font.pixelSize: 13 }
        Rectangle {
            width: 110; height: 8; radius: 4
            anchors.verticalCenter: parent.verticalCenter
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: "#96602e" }
                GradientStop { position: 0.5; color: "#f3b25e" }
                GradientStop { position: 1; color: "#fff0d6" }
            }
        }
        Note { width: implicitWidth; text: "Ende"; font.pixelSize: 13 }
    }
    Note {
        objectName: "curveExplanation"
        text: panel.loops
              ? "Jeder Punkt der Linie ist ein Moment: rechts mehr Leistung, oben mehr Puls. Dein Herz reagiert erst nach einer Weile. "
                + "Wirst du stärker, steigt der Puls verspätet, wirst du schwächer, bleibt er noch oben. So entstehen Schleifen."
              : !panel.hasBand
                ? "Für das Band reicht dieses Training nicht. Es beginnt nach 5 Minuten Aufwärmen und braucht danach Puls und Leistung."
                : "So viel Puls gehört bei dir zu so viel Leistung. Die App verschiebt den Puls um " + panel.curve.usedDelay
                  + " Sekunden nach vorn, damit er zur Leistung passt, die ihn ausgelöst hat. In der Fläche liegen 8 von 10 Sekunden, "
                  + "die Linie ist die Mitte. Liegen helle Punkte höher als dunkle, brauchte dein Herz am Ende mehr Schläge für "
                  + "dieselbe Leistung. Die ersten 5 Minuten fehlen."
    }
    Value {
        objectName: "delay"
        name: "Pulsverzögerung"
        readonly property int doubt: panel.curve.doubt || 0
        number: doubt === 0 ? Texts.number(panel.curve.delay) + " s" : ""
        text: (doubt === 0 ? "So lange braucht dein Puls, bis er einer Änderung der Leistung folgt."
               : doubt === 2 ? "Unter 20 Minuten lässt sie sich nicht sicher bestimmen."
               : doubt === 3 ? "Deine Leistung blieb fast gleich. Ohne Wechsel ist nicht zu erkennen, wie schnell der Puls folgt."
                             : "Der Puls folgt der Leistung hier nicht eindeutig.")
              + (doubt !== 0 && panel.hasBand ? " Das Band rechnet deshalb mit üblichen " + panel.curve.usedDelay + " Sekunden." : "")
    }
    Value {
        objectName: "drop"
        name: "Effizienzabfall"
        number: isNaN(panel.curve.drop) ? "" : Texts.signed(panel.curve.drop) + " %"
        text: isNaN(panel.curve.drop)
              ? "Dafür braucht es 20 Minuten mit Puls und Leistung in beiden Hälften."
              : (Math.round(panel.curve.drop) < 0 ? "In der zweiten Hälfte hast du je Herzschlag mehr geleistet als in der ersten. "
                                      : "So viel weniger hast du in der zweiten Hälfte je Herzschlag geleistet als in der ersten. ")
                + "Das hängt auch davon ab, wie du die Belastung verteilt hast. Vergleiche nur ähnliche Trainings."
    }
    Value {
        objectName: "pulseAtPower"
        name: "Puls bei 150 Watt"
        number: isNaN(panel.curve.pulseAtPower) ? "" : Texts.number(panel.curve.pulseAtPower) + " bpm"
        text: isNaN(panel.curve.pulseAtPower)
              ? "Nach dem Aufwärmen lag deine Leistung zu selten um 150 W. Die App rechnet nichts hoch."
              : "Sinkt er über die Wochen, wirst du fitter."
    }
}
