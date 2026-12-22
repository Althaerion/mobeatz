import QtQuick 2.15
import "."
import "trainingtext.js" as Texts

// How comparable trainings develop, the time in the zones and the best values
Flickable {
    id: panel
    property QtObject comparison // TrainingComparison
    property bool landscape: false
    property int weeks: 6
    property string first: "" // id of the training whose group was chosen
    property var found: ({})
    signal opened(string id)

    readonly property var periods: [{ weeks: 6, name: "6 Wochen" }, { weeks: 13, name: "3 Monate" }, { weeks: 52, name: "1 Jahr" }]
    readonly property string since: "vor " + (weeks === 6 ? "6 Wochen" : weeks === 13 ? "3 Monaten" : "1 Jahr")
    readonly property var groups: found.groups || []
    readonly property var bestNames: ({ best5: "Beste 5 Minuten", best20: "Beste 20 Minuten", longest: "Längstes Training",
                                        efficiency: "Beste Effizienz", powerAtPulse: "Meiste Leistung bei Puls " + found.pulse })

    function refresh() { if (comparison) found = comparison.trends(first, weeks) }
    function bestText(best) {
        return best.id === "longest" ? Texts.duration(best.value)
             : best.id === "efficiency" ? Texts.number(best.value, 2) + " W je bpm" : Texts.number(best.value) + " W"
    }
    onFirstChanged: refresh()
    onWeeksChanged: refresh()
    Component.onCompleted: refresh()
    Connections { target: panel.comparison; function onChanged() { panel.refresh() } }

    contentHeight: column.height
    boundsBehavior: Flickable.StopAtBounds
    clip: true

    component Note: Text {
        color: Style.dimText
        wrapMode: Text.WordWrap
        font { family: Style.textFont; pixelSize: 15 }
    }

    Column {
        id: column
        width: parent.width
        spacing: 10
        Flow {
            width: parent.width
            spacing: 6
            Repeater {
                model: panel.periods
                Choice {
                    objectName: "weeks-" + modelData.weeks
                    text: modelData.name
                    selected: panel.weeks === modelData.weeks
                    onClicked: panel.weeks = modelData.weeks
                }
            }
        }
        Note {
            width: parent.width
            visible: panel.groups.length > 0
            text: panel.groups.length > 1 ? "Gruppen vergleichbarer Trainings:" : "Vergleichbare Trainings:"
        }
        Flow {
            width: parent.width
            spacing: 6
            Repeater {
                model: panel.groups
                Choice {
                    objectName: "group-" + modelData.id
                    text: Texts.kindName(modelData.kind) + ", " + Math.round(modelData.seconds / 60) + " min"
                          + (modelData.zone > 0 ? ", Zone " + modelData.zone : "") + " · " + modelData.count + "×"
                    selected: panel.found.group === modelData.id
                    onClicked: panel.first = modelData.id
                }
            }
        }
        Note {
            objectName: "noGroups"
            width: parent.width
            visible: panel.groups.length === 0
            text: "In diesem Zeitraum gibt es kein Training mit Trainingsart. Trends erscheinen ab vier vergleichbaren Trainings."
        }
        Note {
            objectName: "withoutKind"
            width: parent.width
            visible: panel.found.withoutKind > 0
            text: panel.found.withoutKind === 1
                  ? "1 Training hat keine Trainingsart und lässt sich deshalb nicht vergleichen. Du trägst sie unter „Bearbeiten“ nach."
                  : panel.found.withoutKind + " Trainings haben keine Trainingsart und lassen sich deshalb nicht vergleichen. Du trägst sie unter „Bearbeiten“ nach."
        }
        Grid {
            id: grid
            width: parent.width
            columns: panel.landscape ? 2 : 1
            spacing: 10
            readonly property real columnWidth: panel.landscape ? (width - spacing) / 2 : width
            Column {
                width: grid.columnWidth
                spacing: 10
                TrendChart {
                    objectName: "efficiencyTrend"
                    width: parent.width
                    visible: panel.groups.length > 0
                    trend: panel.found.efficiency || ({})
                    unit: "W je bpm"; decimals: 2; since: panel.since
                }
                TrendChart {
                    objectName: "powerTrend"
                    width: parent.width
                    visible: panel.groups.length > 0
                    trend: panel.found.powerAtPulse || ({})
                    unit: "W"; since: panel.since
                }
                TrendChart {
                    objectName: "pulseAtPowerTrend"
                    width: parent.width
                    visible: panel.groups.length > 0
                    trend: panel.found.pulseAtPower || ({})
                    unit: "bpm"; since: panel.since
                    note: "Weniger ist besser. Es zählen nur Trainings, die 150 W erreichen."
                }
                TrendChart {
                    objectName: "dropTrend"
                    width: parent.width
                    visible: panel.groups.length > 0
                    trend: panel.found.efficiencyDrop || ({})
                    unit: "%"; since: panel.since
                    aroundZero: true
                    note: "Weniger ist besser. Er hängt auch davon ab, wie du die Belastung im Training verteilst."
                }
                TrendChart {
                    objectName: "recoveryTrend"
                    width: parent.width
                    visible: panel.groups.length > 0
                    trend: panel.found.heartRecovery || ({})
                    unit: "Schläge"; since: panel.since
                    aroundZero: true
                    note: "Um so viele Schläge fällt dein Puls in der ersten Minute nach dem Aufhören. Es zählen nur Trainings mit dieser Messung."
                }
                ZoneWeeks { width: parent.width; visible: !panel.landscape; weeks: panel.found.weeks || [] }
            }
            Column {
                width: grid.columnWidth
                spacing: 10
                ZoneWeeks { width: parent.width; visible: panel.landscape; weeks: panel.found.weeks || [] }
                Text {
                    visible: bests.count > 0
                    topPadding: 4
                    text: "Bestwerte"
                    color: Style.text
                    font { family: Style.boldFont; bold: true; pixelSize: 18 }
                }
                Repeater {
                    id: bests
                    model: panel.found.bests || []
                    Rectangle {
                        objectName: "best-" + modelData.id
                        width: grid.columnWidth
                        height: 58
                        radius: 14
                        color: touch.pressed ? "#574560" : Style.card
                        Accessible.role: Accessible.Button
                        Accessible.name: panel.bestNames[modelData.id] + ", " + value.text + ", " + date.text
                        Accessible.onPressAction: panel.opened(modelData.training)
                        Column {
                            x: 14
                            anchors.verticalCenter: parent.verticalCenter
                            Text { text: panel.bestNames[modelData.id]; color: Style.text; font { family: Style.textFont; pixelSize: 16 } }
                            Note { id: date; text: Qt.formatDate(modelData.date, "dd.MM.yyyy") }
                        }
                        Text {
                            id: value
                            objectName: "bestValue-" + modelData.id
                            anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
                            text: panel.bestText(modelData)
                            color: Style.text
                            font { family: Style.boldFont; bold: true; pixelSize: 18 }
                        }
                        MouseArea { id: touch; anchors.fill: parent; onClicked: panel.opened(modelData.training) }
                    }
                }
            }
        }
    }
}
