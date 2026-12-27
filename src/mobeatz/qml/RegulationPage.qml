import QtQuick 2.15
import "."

// Base of the pages of the two regulations: target and limits on the left, and the button that switches it on. What a
// page puts into it stands beside that, in portrait below
MobeatzPage {
    id: page
    objectName: name + "ControlPage"
    property QtObject control // ResistanceMode with window and maximumLevel
    property string name // of the objects: "power"
    property string targetLabel
    property string targetUnit
    property string windowUnit
    property QtObject resistance: null // ResistanceControl
    readonly property bool guides: resistance !== null && resistance.guides // it only says the level
    // Read again when one of the lists changes
    readonly property bool silent: app !== null && app.functions.list.length > 0 && app.announcements.kinds.length > 0
                                   && !app.announcements.tellsLevels()
    readonly property bool active: control !== null && control.state === 1 // ResistanceMode.Active
    default property alias explanations: explanations.data

    component Note: Text {
        width: parent.width
        color: Style.dimText
        wrapMode: Text.WordWrap
        font { family: Style.textFont; pixelSize: 15 }
    }
    component NumberRow: Rectangle {
        id: row
        property string name // of the object
        property string label
        property string text
        signal stepped(int direction)
        width: parent.width
        height: 64
        radius: 16
        color: Style.card
        Text {
            anchors { left: parent.left; right: stepper.left; leftMargin: 14; rightMargin: 8; verticalCenter: parent.verticalCenter }
            text: row.label
            color: Style.text
            wrapMode: Text.WordWrap
            font { family: Style.boldFont; bold: true; pixelSize: 16 }
        }
        PlanStepper {
            id: stepper
            objectName: row.name
            anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
            width: 184; height: 48
            label: row.label
            text: row.text
            onStepped: row.stepped(direction)
        }
    }

    content: Flickable {
        objectName: page.name + "ControlFlick"
        anchors.fill: parent
        contentHeight: grid.height + 16
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        Grid {
            id: grid
            width: parent.width
            columns: page.landscape ? 2 : 1
            columnSpacing: 20
            rowSpacing: 12
            readonly property real half: page.landscape ? (width - columnSpacing) / 2 : width

            Column {
                width: grid.half
                spacing: 8
                NumberRow {
                    name: page.name + "Target"
                    label: page.targetLabel
                    text: page.control.target + " " + page.targetUnit
                    onStepped: page.control.target += (page.control.targetStep || 1) * direction
                }
                NumberRow {
                    name: page.name + "Window"
                    label: "Fenster um das Ziel"
                    text: "± " + page.control.window + " " + page.windowUnit
                    onStepped: page.control.window += direction
                }
                NumberRow {
                    name: page.name + "MaximumLevel"
                    label: "Höchststufe"
                    text: "Stufe " + page.control.maximumLevel
                    onStepped: page.control.maximumLevel += direction
                }
                FrameButton {
                    objectName: page.name + "ControlSwitch"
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
                    objectName: page.name + "ControlRefusal"
                    visible: text !== ""
                    text: page.active ? "" : page.control.refusal
                    color: Style.accent
                }
                Note {
                    objectName: page.name + "ControlPlan"
                    visible: page.control.replacesPlan
                    text: "Die Vorgabe stellt gerade den Widerstand. Mit dem Einschalten übernimmt das „" + page.title + "“."
                }
            }
            Column {
                id: explanations
                width: grid.half
                spacing: 10
                FunctionRow {
                    objectName: page.name + "Guides"
                    width: parent.width
                    text: "Ansagen statt stellen"
                    note: page.resistance === null || page.resistance.controllable
                          ? "Die App sagt dir die Stufe an, du stellst sie am Trainer." + (page.active ? " Zum Ändern erst „Stopp“." : "")
                          : "Dieser Trainer nimmt keine Stufen an. Die App sagt sie dir an, du stellst sie."
                    checked: page.guides
                    enabled: page.resistance !== null && page.resistance.controllable && !page.active
                    onClicked: {
                        page.resistance.guides = checked
                        checked = Qt.binding(function () { return page.guides }) // the click has set it
                    }
                }
                Note {
                    objectName: page.name + "GuidesSilently"
                    visible: page.guides && page.silent
                    text: "Die Ansagen dafür sind ausgeschaltet. So siehst du die Stufe nur in der Leiste."
                    color: Style.accent
                }
                FrameButton {
                    objectName: page.name + "GuidesAloud"
                    visible: page.guides && page.silent
                    width: parent.width
                    text: "Ansagen einschalten"
                    fill: Style.card; ink: Style.text
                    onClicked: {
                        page.app.functions.switchOn("announcements")
                        page.app.announcements.setKind("handstufe", true)
                    }
                }
                Note {
                    objectName: page.name + "ControlWarning"
                    text: "Noch an keinem echten Trainer geprüft. Wähle beim ersten Versuch eine Höchststufe, die du leicht schaffst, und bleib in der Nähe von „Stopp“."
                    color: Style.text
                }
            }
        }
    }
}
