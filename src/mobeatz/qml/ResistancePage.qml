import QtQuick 2.15
import "."

// The highest level the app may set, by hand, for a plan and for every regulation
MobeatzPage {
    id: page
    objectName: "resistancePage"
    title: "Widerstand"
    property QtObject resistance // ResistanceControl

    Column {
        width: Math.min(parent.width, 480)
        spacing: 12
        Rectangle {
            width: parent.width
            height: 64
            radius: 16
            color: Style.card
            Text {
                anchors { left: parent.left; right: stepper.left; leftMargin: 14; rightMargin: 8; verticalCenter: parent.verticalCenter }
                text: "Höchststufe"
                color: Style.text
                font { family: Style.boldFont; bold: true; pixelSize: 16 }
            }
            PlanStepper {
                id: stepper
                objectName: "maximumLevel"
                anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
                width: 184
                label: "Höchststufe"
                text: page.resistance.controllable ? "Stufe " + page.resistance.highest : "–"
                enabled: page.resistance.controllable
                onStepped: page.resistance.setMaximumLevel(page.resistance.highest + direction)
            }
        }
        Text {
            width: parent.width
            text: "Höher stellt die App den Trainer nie, weder mit Plus noch für eine Vorgabe oder eine Regelung. Am Trainer selbst kannst du weiter jede Stufe wählen."
            color: Style.dimText
            wrapMode: Text.WordWrap
            font { family: Style.textFont; pixelSize: 15 }
        }
    }
}
