import QtQuick 2.15
import "."

// Target and limits of the control by the pulse, and the button that switches it on
MobeatzPage {
    id: page
    objectName: "pulseControlPage"
    title: "Pulsregelung"
    property QtObject control // LiveState.pulseControl
    readonly property bool active: control !== null && control.state === 1

    component Note: Text {
        width: parent.width
        color: Style.dimText
        wrapMode: Text.WordWrap
        font { family: Style.textFont; pixelSize: 15 }
    }
    component NumberRow: Rectangle {
        property alias label: name.text
        default property alias stepper: box.data
        width: parent.width
        height: 64
        radius: 16
        color: Style.card
        Text {
            id: name
            anchors { left: parent.left; right: box.left; leftMargin: 14; rightMargin: 8; verticalCenter: parent.verticalCenter }
            color: Style.text
            wrapMode: Text.WordWrap
            font { family: Style.boldFont; bold: true; pixelSize: 16 }
        }
        Item {
            id: box
            anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
            width: 184; height: 48
        }
    }

    Flickable {
        objectName: "pulseControlFlick"
        anchors.fill: parent
        contentHeight: content.height + 16
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        Grid {
            id: content
            width: parent.width
            columns: page.landscape ? 2 : 1
            columnSpacing: 20
            rowSpacing: 12
            readonly property real half: page.landscape ? (width - columnSpacing) / 2 : width

            Column {
                width: content.half
                spacing: 8
                NumberRow {
                    label: "Zielpuls"
                    PlanStepper {
                        objectName: "pulseTarget"
                        anchors.fill: parent
                        label: "Zielpuls"
                        text: page.control.target + " bpm"
                        onStepped: page.control.target += direction
                    }
                }
                NumberRow {
                    label: "Höchststufe"
                    PlanStepper {
                        objectName: "pulseMaximumLevel"
                        anchors.fill: parent
                        label: "Höchststufe"
                        text: "Stufe " + page.control.maximumLevel
                        onStepped: page.control.maximumLevel += direction
                    }
                }
                NumberRow {
                    label: "Mindestabstand"
                    PlanStepper {
                        objectName: "pulseInterval"
                        anchors.fill: parent
                        label: "Mindestabstand"
                        text: page.control.interval + " s"
                        onStepped: page.control.interval += 5 * direction
                    }
                }
                FrameButton {
                    objectName: "pulseControlSwitch"
                    width: parent.width
                    height: 56
                    text: page.active ? "Stopp" : "Einschalten"
                    enabled: page.active || page.control.refusal === ""
                    opacity: enabled ? 1 : 0.45
                    fill: Style.accent; ink: Style.ink
                    onClicked: {
                        if (page.active) page.control.stop()
                        else if (page.control.start()) page.closeRequested()
                    }
                }
                Note {
                    objectName: "pulseControlRefusal"
                    visible: text !== ""
                    text: page.active ? "" : page.control.refusal
                    color: Style.accent
                }
                Note {
                    objectName: "pulseControlPlan"
                    visible: page.control.replacesPlan
                    text: "Die Vorgabe stellt gerade den Widerstand. Mit dem Einschalten übernimmt das die Pulsregelung."
                }
            }
            Column {
                width: content.half
                spacing: 10
                Note {
                    objectName: "pulseControlWarning"
                    text: "Noch an keinem echten Trainer geprüft. Wähle beim ersten Versuch eine Höchststufe, die du leicht schaffst, und bleib in der Nähe von „Stopp“."
                    color: Style.text
                }
                Note {
                    text: "Die App ändert den Widerstand um höchstens eine Stufe auf einmal. Drückst du selbst am Trainer, pausiert sie. Das tut sie auch ohne brauchbaren Puls und in einer Pause. Weiter geht es nur, wenn du sie wieder einschaltest. Die Stufe bleibt dabei stehen."
                }
                Note {
                    text: "Kein medizinisches Hilfsmittel. Hör bei Schwindel, Schmerzen oder Atemnot sofort auf. Bei einer Herzerkrankung oder Medikamenten, die den Puls beeinflussen, frag vorher in deiner Arztpraxis."
                }
            }
        }
    }
}
