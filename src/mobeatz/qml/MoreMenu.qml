import QtQuick 2.15
import "."

// What a training needs only now and then: opened by "Mehr" in LiveFrame, a tap beside it closes it
Rectangle {
    id: menu
    objectName: "moreMenu"
    property bool timeAxis: false  // the view has one
    property int timeWindow: 300   // seconds, 0 for the whole training
    property bool templates: false // earlier trainings are there
    property bool templateChosen: false
    property bool evaluation: false // the values can be compared with the trainer
    property bool gains: false      // old factors of QZ change them
    property bool musicBeat: false  // the function is on
    property int simulatedLevel: -1 // at the knob of the simulated bike, -1 without one
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0
    signal closeRequested()
    signal timeWindowChosen(int seconds)
    signal templateRequested()
    signal comparisonRequested()
    signal evaluationRequested()
    signal devicesRequested()
    signal musicBeatRequested()
    signal simulatedLevelTurned(int change)

    color: "#c0100a12"
    MouseArea { anchors.fill: parent; hoverEnabled: true; onClicked: menu.closeRequested(); onWheel: wheel.accepted = true }

    Rectangle {
        anchors { right: parent.right; top: parent.top; rightMargin: Math.max(12, menu.insetRight + 4); topMargin: Math.max(8, menu.insetTop) }
        width: Math.min(parent.width - menu.insetLeft - menu.insetRight - 24, 340)
        height: Math.min(list.height + 24, parent.height - anchors.topMargin - menu.insetBottom - 8)
        radius: 24
        color: Style.card
        MouseArea { anchors.fill: parent }
        Flickable {
            anchors { fill: parent; margins: 12 }
            contentHeight: list.height
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            Column {
                id: list
                width: parent.width
                Item { // the hand at the simulated bike, the menu stays open for it
                    width: list.width
                    height: 48
                    visible: menu.simulatedLevel >= 0
                    Text {
                        x: 8
                        height: parent.height
                        verticalAlignment: Text.AlignVCenter
                        text: "Stufe am Rad"
                        color: Style.text
                        font { family: Style.textFont; pixelSize: 17 }
                    }
                    PlanStepper {
                        objectName: "simulatedLevel"
                        anchors.right: parent.right
                        text: menu.simulatedLevel
                        label: "Stufe am simulierten Rad"
                        onStepped: menu.simulatedLevelTurned(direction)
                    }
                }
                Text {
                    x: 8
                    visible: menu.timeAxis
                    text: "Zeitachse"
                    color: Style.dimText
                    font { family: Style.textFont; pixelSize: 16 }
                }
                Row {
                    visible: menu.timeAxis
                    spacing: 6
                    Repeater {
                        model: [60, 300, 900, 0]
                        Choice {
                            objectName: "timeWindow" + modelData
                            width: (list.width - 3 * 6) / 4
                            text: modelData > 0 ? modelData / 60 + " min" : "Alles"
                            Accessible.name: "Zeitachse: " + text
                            fill: "#574560"
                            selected: modelData === menu.timeWindow
                            onClicked: menu.timeWindowChosen(modelData)
                        }
                    }
                }
                FrameButton {
                    objectName: "musicBeatButton"
                    width: list.width
                    visible: menu.musicBeat
                    text: "Musiktakt"
                    fill: "transparent"; ink: Style.text
                    onClicked: menu.musicBeatRequested()
                }
                FrameButton {
                    objectName: "templateButton"
                    width: list.width
                    visible: menu.templates
                    text: menu.templateChosen ? "Vorlage ändern" : "Vorlage wählen"
                    fill: "transparent"; ink: Style.text
                    onClicked: menu.templateRequested()
                }
                FrameButton {
                    objectName: "comparisonButton"
                    width: list.width
                    visible: menu.templates
                    text: "Vergleich und Trends"
                    fill: "transparent"; ink: Style.text
                    onClicked: menu.comparisonRequested()
                }
                FrameButton {
                    objectName: "evaluationButton"
                    width: list.width
                    visible: menu.evaluation
                    text: "Werte prüfen"
                    Accessible.name: text + (menu.gains ? ", alte QZ-Faktoren aktiv" : "")
                    fill: "transparent"; ink: menu.gains ? Style.accent : Style.text
                    onClicked: menu.evaluationRequested()
                }
                FrameButton {
                    objectName: "devicesButton"
                    width: list.width
                    text: "Geräte"
                    fill: "transparent"; ink: Style.text
                    onClicked: menu.devicesRequested()
                }
            }
        }
    }
}
