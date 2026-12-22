import QtQuick 2.15
import "."

// Choose the level of the Standardtest and see how the last ones went. The test itself runs like any other plan
MobeatzPage {
    id: page
    objectName: "standardTestPage"
    title: "Standardtest"

    readonly property QtObject tests: app ? app.standardTests : null
    readonly property bool simulated: app !== null && app.live.connected && app.live.simulated
    property int revision: 0 // counts the changes, the functions of tests are no properties
    readonly property int lastLevel: revision >= 0 && tests ? tests.lastLevel(simulated) : 0
    property int chosenLevel: 0 // 0: not touched, the last one is proposed
    readonly property int level: Math.min(tests ? tests.highestLevel : 100, chosenLevel || lastLevel || 8)
    readonly property bool loaded: app !== null && app.live.plan.active && tests.levelOf(app.live.plan.id) === level
    property string shownId: "" // a tapped one of the list
    readonly property var shown: {
        if (revision < 0 || !tests) return ({})
        return tests.result(shownId !== "" ? shownId : tests.latest(level, simulated))
    }

    Connections {
        target: page.tests
        function onChanged() { page.revision++ }
    }

    component Note: Text {
        width: parent.width
        color: Style.dimText
        wrapMode: Text.WordWrap
        font { family: Style.textFont; pixelSize: 15 }
    }

    Flickable {
        objectName: "standardTestFlick"
        anchors.fill: parent
        contentHeight: content.height + 16
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        Grid {
            id: content
            width: parent.width
            columns: page.landscape ? 2 : 1
            columnSpacing: 20
            rowSpacing: 16
            readonly property real half: page.landscape ? (width - columnSpacing) / 2 : width

            Column {
                width: content.half
                spacing: 10
                Note {
                    text: "5 Minuten Aufwärmen, 20 Minuten bei fester Stufe, 5 Minuten Ausklang. Gewertet werden nur die 20 Minuten."
                }
                Rectangle {
                    width: parent.width
                    height: 64
                    radius: 16
                    color: Style.card
                    Text {
                        anchors { left: parent.left; right: stepper.left; leftMargin: 14; rightMargin: 8; verticalCenter: parent.verticalCenter }
                        text: "Widerstand"
                        color: Style.text
                        elide: Text.ElideRight
                        font { family: Style.boldFont; bold: true; pixelSize: 16 }
                    }
                    PlanStepper {
                        id: stepper
                        objectName: "testLevel"
                        anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
                        width: 184
                        label: "Widerstand im Test"
                        text: "Stufe " + page.level
                        onStepped: {
                            page.chosenLevel = Math.max(1, page.level + direction)
                            page.shownId = ""
                        }
                    }
                }
                Note {
                    visible: page.lastLevel === 0
                    text: "Wähle eine Stufe, die dich fordert und die du 20 Minuten lang sicher durchhältst. Beim nächsten Mal schlägt die App sie wieder vor."
                    color: Style.text
                }
                Note {
                    objectName: "testOutlook"
                    text: page.revision >= 0 && page.tests ? page.tests.outlook(page.level, page.simulated) : ""
                }
                Note {
                    objectName: "testWarning"
                    text: "Brich sofort ab bei Schwindel, Übelkeit, Schmerzen, Druck in der Brust oder Atemnot. Bei einer Herzerkrankung oder Medikamenten, die den Puls beeinflussen, frag vorher in deiner Arztpraxis."
                    color: Style.text
                }
                Note {
                    objectName: "testBegun"
                    visible: page.tests !== null && page.tests.trainingBegun
                    text: "Es läuft schon ein Training. Beende es zuerst, sonst wird der Test nicht gewertet."
                    color: Style.accent
                }
                FrameButton {
                    objectName: "chooseTestButton"
                    width: parent.width
                    height: 56
                    enabled: !page.loaded
                    text: page.loaded ? "Gewählt" : "Test wählen"
                    fill: page.loaded ? "transparent" : Style.accent
                    ink: page.loaded ? Style.text : Style.ink
                    onClicked: if (page.app.loadPlan(page.tests.planId(page.level))) page.closeRequested()
                }
                Note {
                    text: "Auf der Seite „Vorgaben“ kannst du danach erlauben, dass die App die Stufe stellt. Sonst nennt sie dir im Training die Stufe zum Einstellen. Die Pulsregelung bleibt während des Tests aus."
                }
            }
            TestResult {
                width: content.half
                visible: page.shown.level !== undefined
                test: page.shown
                onOpened: page.shownId = id
            }
        }
    }
}
