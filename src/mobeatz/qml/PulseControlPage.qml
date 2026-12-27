import QtQuick 2.15
import "."

// Target and limits of the control by the pulse, and the button that switches it on
MobeatzPage {
    id: page
    objectName: "pulseControlPage"
    title: "Puls halten"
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
                    label: "Fenster um das Ziel"
                    PlanStepper {
                        objectName: "pulseWindow"
                        anchors.fill: parent
                        label: "Fenster um das Ziel"
                        text: "± " + page.control.window + " bpm"
                        onStepped: page.control.window += direction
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
                    label: "Pause vor dem Erhöhen"
                    PlanStepper {
                        objectName: "pulseInterval"
                        anchors.fill: parent
                        label: "Pause vor dem Erhöhen"
                        text: page.control.interval + " s"
                        onStepped: page.control.interval += 5 * direction
                    }
                }
                NumberRow {
                    label: "Pulsverzögerung"
                    PlanStepper {
                        objectName: "pulseDelay"
                        anchors.fill: parent
                        label: "Pulsverzögerung"
                        text: page.control.delay + " s"
                        onStepped: page.control.delay += 2 * direction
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
                    text: "Die Vorgabe stellt gerade den Widerstand. Mit dem Einschalten übernimmt das „Puls halten“."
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
                    text: "Die App sucht langsam die Watt, mit denen dein Puls das Ziel hält. Sie erhöht um höchstens eine Stufe auf einmal und wartet, was dein Puls macht. Trittst du plötzlich schneller, senkt sie sofort, um höchstens sechs Stufen. Stellst du die Stufe selbst, pausiert sie. Das tut sie auch ohne brauchbaren Puls und in einer Pause. Weiter geht es nur, wenn du sie wieder einschaltest. Die Stufe bleibt dabei stehen."
                }
                Note {
                    text: "Pulsverzögerung ist die Zeit, um die dein Puls einer Änderung der Leistung nachläuft. Deine steht nach dem Training unter der Puls-Leistungs-Kurve. Ohne eigenen Wert lass 38 Sekunden stehen."
                }
                Note {
                    text: "Kein medizinisches Hilfsmittel. Hör bei Schwindel, Schmerzen oder Atemnot sofort auf. Bei einer Herzerkrankung oder Medikamenten, die den Puls beeinflussen, frag vorher in deiner Arztpraxis."
                }
            }
        }
    }
}
