import QtQuick 2.15
import "."

// What a training needs only now and then: opened by "Mehr" in LiveFrame, a tap beside it closes it
Rectangle {
    id: menu
    objectName: "moreMenu"
    property bool timeAxis: false  // the view has one
    property int timeWindow: 300   // seconds, 0 for the whole training
    property string forecastPlace // of the Pulsvorhersage: "bar", "strip" or "off", empty when there is none
    property bool templates: false // earlier trainings are there
    property bool templateChosen: false
    property bool evaluation: false // the values can be compared with the trainer
    property bool gains: false      // old factors of QZ change them
    property bool musicBeat: false  // the function is on
    property bool bike: false       // the trainer is one
    property int simulatedLevel: -1 // at the knob of the simulated bike, -1 without one
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0
    signal closeRequested()
    signal timeWindowChosen(int seconds)
    signal forecastPlaceChosen(string place)
    signal templateRequested()
    signal comparisonRequested()
    signal evaluationRequested()
    signal devicesRequested()
    signal fieldsRequested()
    signal pageRequested(string source)
    signal musicBeatRequested()
    signal ftpRequested()
    signal simulatedLevelTurned(int change)

    color: "#c0100a12"
    MouseArea { anchors.fill: parent; hoverEnabled: true; onClicked: menu.closeRequested(); onWheel: wheel.accepted = true }

    Rectangle {
        anchors { right: parent.right; top: parent.top; rightMargin: Math.max(12, menu.insetRight + 4); topMargin: Math.max(8, menu.insetTop) }
        width: Math.min(parent.width - menu.insetLeft - menu.insetRight - 24, menu.width > menu.height ? 620 : 340)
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
                Grid { // the words above the buttons only where they do not fit beside them
                    visible: menu.forecastPlace !== ""
                    columns: list.width > 440 ? 2 : 1
                    columnSpacing: 12
                    verticalItemAlignment: Grid.AlignVCenter
                    Text {
                        leftPadding: 8
                        text: "Pulsvorhersage"
                        color: Style.dimText
                        font { family: Style.textFont; pixelSize: 16 }
                    }
                    Row {
                        spacing: 6
                        Repeater {
                            model: [{ place: "bar", text: "In der Leiste" }, { place: "strip", text: "Streifen" }, { place: "off", text: "Aus" }]
                            Choice {
                                objectName: "forecast_" + modelData.place
                                text: modelData.text
                                Accessible.name: "Pulsvorhersage: " + text
                                fill: "#574560"
                                selected: modelData.place === menu.forecastPlace
                                onClicked: menu.forecastPlaceChosen(modelData.place)
                            }
                        }
                    }
                }
                Grid { // two or three beside each other in landscape, else the list does not fit
                    id: entries
                    width: parent.width
                    columns: list.width > 560 ? 3 : menu.width > menu.height ? 2 : 1
                    readonly property real cell: width / columns
                    FrameButton {
                        objectName: "musicBeatButton"
                        width: entries.cell
                        visible: menu.musicBeat
                        text: "Musiktakt"
                        fill: "transparent"; ink: Style.text
                        onClicked: menu.musicBeatRequested()
                    }
                    FrameButton {
                        objectName: "ftpEntryButton"
                        width: entries.cell
                        visible: menu.bike
                        text: "FTP"
                        fill: "transparent"; ink: Style.text
                        onClicked: menu.ftpRequested()
                    }
                    FrameButton {
                        objectName: "templateButton"
                        width: entries.cell
                        visible: menu.templates
                        text: menu.templateChosen ? "Vorlage ändern" : "Vorlage wählen"
                        fill: "transparent"; ink: Style.text
                        onClicked: menu.templateRequested()
                    }
                    FrameButton {
                        objectName: "comparisonButton"
                        width: entries.cell
                        visible: menu.templates
                        text: "Vergleich und Trends"
                        fill: "transparent"; ink: Style.text
                        onClicked: menu.comparisonRequested()
                    }
                    FrameButton {
                        objectName: "evaluationButton"
                        width: entries.cell
                        visible: menu.evaluation
                        text: "Werte prüfen"
                        Accessible.name: text + (menu.gains ? ", alte QZ-Faktoren aktiv" : "")
                        fill: "transparent"; ink: menu.gains ? Style.accent : Style.text
                        onClicked: menu.evaluationRequested()
                    }
                    FrameButton {
                        objectName: "fieldsButton"
                        width: entries.cell
                        text: "Felder und Effekt"
                        fill: "transparent"; ink: Style.text
                        onClicked: menu.fieldsRequested()
                    }
                    FrameButton {
                        objectName: "viewsButton"
                        width: entries.cell
                        text: "Ansichten"
                        fill: "transparent"; ink: Style.text
                        onClicked: menu.pageRequested("ViewsPage.qml")
                    }
                    FrameButton {
                        objectName: "announcementsButton"
                        width: entries.cell
                        text: "Ansagen"
                        fill: "transparent"; ink: Style.text
                        onClicked: menu.pageRequested("AnnouncementsPage.qml")
                    }
                    FrameButton {
                        objectName: "devicesButton"
                        width: entries.cell
                        text: "Geräte"
                        fill: "transparent"; ink: Style.text
                        onClicked: menu.devicesRequested()
                    }
                }
            }
        }
    }
}
