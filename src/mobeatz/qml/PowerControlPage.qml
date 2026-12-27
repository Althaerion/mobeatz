import QtQuick 2.15
import "."

// Target and limit of the control by the power, and the button that switches it on
MobeatzPage {
    id: page
    objectName: "powerControlPage"
    title: "Watt halten"
    property QtObject control // LiveState.powerControl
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
        objectName: "powerControlFlick"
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
                    label: "Zielwatt"
                    PlanStepper {
                        objectName: "powerTarget"
                        anchors.fill: parent
                        label: "Zielwatt"
                        text: page.control.target + " W"
                        onStepped: page.control.target += page.control.targetStep * direction
                    }
                }
                NumberRow {
                    label: "Fenster um das Ziel"
                    PlanStepper {
                        objectName: "powerWindow"
                        anchors.fill: parent
                        label: "Fenster um das Ziel"
                        text: "± " + page.control.window + " %"
                        onStepped: page.control.window += direction
                    }
                }
                NumberRow {
                    label: "Höchststufe"
                    PlanStepper {
                        objectName: "powerMaximumLevel"
                        anchors.fill: parent
                        label: "Höchststufe"
                        text: "Stufe " + page.control.maximumLevel
                        onStepped: page.control.maximumLevel += direction
                    }
                }
                FrameButton {
                    objectName: "powerControlSwitch"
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
                    objectName: "powerControlRefusal"
                    visible: text !== ""
                    text: page.active ? "" : page.control.refusal
                    color: Style.accent
                }
                Note {
                    objectName: "powerControlPlan"
                    visible: page.control.replacesPlan
                    text: "Die Vorgabe stellt gerade den Widerstand. Mit dem Einschalten übernimmt das „Watt halten“."
                }
            }
            Column {
                width: content.half
                spacing: 10
                Note {
                    objectName: "powerControlWarning"
                    text: "Noch an keinem echten Trainer geprüft. Wähle beim ersten Versuch eine Höchststufe, die du leicht schaffst, und bleib in der Nähe von „Stopp“."
                    color: Style.text
                }
                Note {
                    text: "Die App lernt beim Training, welche Stufe an diesem Trainer wie viel Watt gibt. Bis dahin ändert sie immer nur eine Stufe, danach bis zu drei, und wartet dann mindestens 10 Sekunden. Trittst du plötzlich schneller, senkt sie sofort, um höchstens sechs Stufen auf einmal. Sie ändert nichts, solange die Watt im Fenster liegen. Das Fenster ist nie kleiner als ± 8 W. Stellst du die Stufe selbst, pausiert sie. Das tut sie auch ohne Watt vom Trainer und in einer Pause. Weiter geht es nur, wenn du sie wieder einschaltest. Die Stufe bleibt dabei stehen. Hör bei Schwindel, Schmerzen oder Atemnot sofort auf."
                }
            }
        }
    }
}
