import QtQuick 2.15
import "."
import "trainingtext.js" as Texts

// Two to four trainings over each other: first the choice, then courses and table
Item {
    id: panel
    property QtObject comparison // TrainingComparison
    property bool landscape: false
    property var chosen: []      // ids, their order gives the letters
    property bool showing: false // the comparison instead of the choice
    property var candidates: []

    readonly property var compared: comparison ? comparison.compared : ({})
    readonly property var trainings: compared.trainings || []
    readonly property var rows: [
        { name: "Dauer", text: function (t) { return Texts.duration(t.seconds) } },
        { name: "Leistung", unit: "W im Schnitt", key: "averagePower" },
        { name: "Höchste Leistung", unit: "W", key: "highestPower" },
        { name: "Beste 20 Minuten", unit: "W", key: "best20" },
        { name: "Puls", unit: "bpm im Schnitt", key: "averageHeart" },
        { name: "Höchster Puls", unit: "bpm", key: "highestHeart" },
        { name: "Effizienz", unit: "W je bpm", key: "efficiency", decimals: 2 },
        { name: "Leistung bei Puls " + compared.pulse, unit: "W", key: "powerAtPulse" },
        { name: "Puls bei 150 Watt", unit: "bpm", text: function (t) { return Texts.number(t.curve.pulseAtPower) } },
        { name: "Effizienzabfall", unit: "% in der zweiten Hälfte", text: function (t) { return Texts.signed(t.curve.drop) } },
        { name: "Pulsverzögerung", unit: "Sekunden", text: function (t) { return Texts.number(t.curve.delay) } },
        { name: "Widerstand", unit: "im Schnitt", key: "averageResistance", decimals: 1 },
        { name: "Tritte", unit: "UPM im Schnitt", key: "averageCadence" }
    ].concat([1, 2, 3, 4, 5].map(function (zone) {
        return { name: "Zone " + zone, unit: Texts.zoneNames[zone - 1], text: function (t) { return Texts.duration(t.zoneSeconds[zone - 1]) } }
    }))

    readonly property var curves: trainings.map(function (training) { return training.curve })
    readonly property var withoutBand: curves.map(function (curve, i) { return (curve.band || []).length ? "" : "ABCD".charAt(i) })
                                             .filter(function (letter) { return letter !== "" })

    function refresh() { if (comparison) candidates = comparison.candidates(chosen) }
    function toggle(id) {
        var ids = chosen.slice(), at = ids.indexOf(id)
        if (at >= 0) ids.splice(at, 1)
        else if (ids.length < 4) ids.push(id)
        chosen = ids
    }
    function show() { showing = true; comparison.compare(chosen) }
    function goBack() {
        if (!showing) return false
        showing = false
        comparison.compare([])
        return true
    }
    onChosenChanged: refresh()
    Component.onCompleted: refresh()
    Connections {
        target: panel.comparison
        function onChanged() {
            panel.refresh()
            // Deleted or excluded in the meantime
            var there = panel.candidates.map(function (training) { return training.id })
            var left = panel.chosen.filter(function (id) { return there.indexOf(id) >= 0 })
            if (left.length < panel.chosen.length) {
                panel.goBack()
                panel.chosen = left
            }
        }
    }

    component Note: Text {
        color: Style.dimText
        wrapMode: Text.WordWrap
        font { family: Style.textFont; pixelSize: 15 }
    }

    Item {
        anchors.fill: parent
        visible: !panel.showing
        Note {
            anchors { left: parent.left; right: compareButton.left; rightMargin: 12; verticalCenter: compareButton.verticalCenter }
            text: panel.candidates.length < 2 ? "Dafür brauchst du mindestens zwei Trainings."
                  : panel.chosen.length === 4 ? "Vier sind gewählt, mehr passen nicht übereinander." : "Wähle zwei bis vier Trainings."
        }
        FrameButton {
            id: compareButton
            objectName: "compareButton"
            anchors.right: parent.right
            enabled: panel.chosen.length >= 2
            opacity: enabled ? 1 : 0.45
            text: panel.chosen.length >= 2 ? panel.chosen.length + " vergleichen" : "Vergleichen"
            fill: Style.accent; ink: Style.ink
            onClicked: panel.show()
        }
        ListView {
            id: list
            anchors { fill: parent; topMargin: 56 }
            clip: true
            spacing: 8
            boundsBehavior: Flickable.StopAtBounds
            model: panel.candidates
            delegate: Rectangle {
                id: row
                objectName: "candidate-" + modelData.id
                readonly property int number: panel.chosen.indexOf(modelData.id)
                width: list.width
                height: 66
                radius: 16
                color: touch.pressed ? "#574560" : Style.card
                border { width: number >= 0 ? 2 : 0; color: Style.accent }
                Accessible.role: Accessible.CheckBox
                Accessible.checked: number >= 0
                Accessible.name: modelData.title + ", " + facts.text
                Accessible.onPressAction: panel.toggle(modelData.id)
                SeriesKey { visible: row.number >= 0; number: Math.max(0, row.number); line: false; x: 14; anchors.verticalCenter: parent.verticalCenter }
                Rectangle {
                    visible: row.number < 0
                    x: 14
                    anchors.verticalCenter: parent.verticalCenter
                    width: 20; height: 20; radius: 10
                    color: "transparent"
                    border { width: 2; color: Style.dimText }
                }
                Column {
                    x: 46
                    width: parent.width - 60
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    Text {
                        width: parent.width
                        text: modelData.title
                        elide: Text.ElideRight
                        color: Style.text
                        font { family: Style.boldFont; bold: true; pixelSize: 17 }
                    }
                    Note {
                        id: facts
                        width: parent.width
                        wrapMode: Text.NoWrap
                        elide: Text.ElideRight
                        text: [modelData.comparable ? "Vergleichbar mit A" : "",
                               modelData.name !== "" ? Qt.formatDateTime(modelData.start, "dd.MM.yyyy") : "",
                               Texts.duration(modelData.seconds), Texts.kindName(modelData.kind),
                               Texts.number(modelData.averagePower) + " W"].filter(function (part) { return part !== "" }).join(" · ")
                    }
                }
                MouseArea { id: touch; anchors.fill: parent; onClicked: panel.toggle(modelData.id) }
            }
        }
    }

    Item {
        anchors.fill: parent
        visible: panel.showing
        Note {
            objectName: "loadingNote"
            visible: panel.trainings.length === 0
            text: "Trainings werden gelesen."
        }
        Flickable {
            objectName: "comparedCourses"
            anchors.fill: parent
            visible: panel.trainings.length > 0
            contentHeight: content.height
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            Column {
                id: content
                width: parent.width
                spacing: 12
                FrameButton {
                    objectName: "otherButton"
                    text: "Andere wählen"
                    fill: Style.card
                    onClicked: panel.goBack()
                }
                Repeater {
                    model: panel.trainings
                    Row {
                        spacing: 10
                        SeriesKey { number: index }
                        Text {
                            width: content.width - 68
                            text: modelData.title + (modelData.name !== "" ? ", " + Qt.formatDate(modelData.start, "dd.MM.yyyy") : "")
                                  + (modelData.valid ? "" : ". Die Datei fehlt oder ist beschädigt.")
                            wrapMode: Text.Wrap
                            color: Style.text
                            font { family: Style.textFont; pixelSize: 16 }
                        }
                    }
                }
                Note {
                    objectName: "notComparable"
                    width: parent.width
                    visible: panel.compared.comparable === false
                    text: "Nicht alle sind mit A vergleichbar. Unterschiede sagen dann wenig über deine Fitness. Mehr dazu unter „Erklärung“."
                    color: Style.accent
                }
                Grid {
                    id: charts
                    width: parent.width
                    columns: panel.landscape ? 2 : 1
                    columnSpacing: 28
                    rowSpacing: 14
                    readonly property real columnWidth: panel.landscape ? (width - columnSpacing) / 2 : width
                    CompareChart { objectName: "powerChart"; width: charts.columnWidth; compared: panel.compared; course: "power"; label: "Leistung"; unit: "W" }
                    CompareChart { objectName: "heartChart"; width: charts.columnWidth; compared: panel.compared; course: "heart"; label: "Puls"; unit: "bpm" }
                    CompareChart { objectName: "resistanceChart"; width: charts.columnWidth; compared: panel.compared; course: "resistance"; label: "Widerstand"; steps: true }
                    CompareChart { objectName: "efficiencyChart"; width: charts.columnWidth; compared: panel.compared; course: "efficiencyCourse"; label: "Effizienz"; unit: "W je bpm"; decimals: 2 }
                    Repeater {
                        model: panel.landscape ? 2 : 1 // the time under both columns
                        Item {
                            width: charts.columnWidth
                            height: 16
                            Note { text: "0:00"; font.pixelSize: 13 }
                            Note { anchors.horizontalCenter: parent.horizontalCenter; text: Texts.duration(Math.round((panel.compared.seconds || 0) / 2)); font.pixelSize: 13 }
                            Note { anchors.right: parent.right; text: Texts.duration(panel.compared.seconds || 0); font.pixelSize: 13 }
                        }
                    }
                }
                Note { width: parent.width; text: "Leistung und Effizienz sind über 30 Sekunden gemittelt. Die Effizienz beginnt nach 5 Minuten, davor steigt der Puls erst an." }
                Text {
                    topPadding: 6
                    text: "Puls-Leistungs-Kurven"
                    color: Style.text
                    font { family: Style.boldFont; bold: true; pixelSize: 17 }
                }
                PulsePowerChart {
                    objectName: "bandsChart"
                    width: Math.min(parent.width, 700)
                    series: true
                    curves: panel.curves
                }
                Note {
                    objectName: "withoutBand"
                    width: parent.width
                    visible: panel.withoutBand.length > 0
                    text: "Ohne Band: " + panel.withoutBand.join(", ") + ". Dafür fehlen Puls oder Leistung nach dem Aufwärmen."
                    color: Style.accent
                }
                Note {
                    width: parent.width
                    visible: panel.withoutBand.length < panel.trainings.length
                    text: "Welcher Puls gehörte zu welcher Leistung? Ein tieferes Band heißt: gleiche Leistung mit weniger Puls. "
                          + "In der Fläche liegen 8 von 10 Sekunden, die Linie ist die Mitte."
                }

                Column {
                    id: table
                    objectName: "figuresTable"
                    width: Math.min(parent.width, 700)
                    readonly property real nameWidth: panel.landscape ? 220 : 124
                    readonly property real valueWidth: (width - nameWidth) / Math.max(1, panel.trainings.length)
                    Row {
                        height: 44
                        Item { width: table.nameWidth; height: 1 }
                        Repeater {
                            model: panel.trainings
                            Item {
                                width: table.valueWidth
                                height: 44
                                SeriesKey { anchors.right: parent.right; number: index; line: false }
                                Note { anchors { right: parent.right; bottom: parent.bottom; bottomMargin: 2 } text: Qt.formatDate(modelData.start, "dd.MM."); font.pixelSize: 13 }
                            }
                        }
                    }
                    Repeater {
                        model: panel.rows.length
                        Item {
                            id: line
                            readonly property var facts: panel.rows[index] // modelData loses the functions
                            readonly property int number: index
                            width: table.width
                            height: names.height + 10
                            Rectangle { width: parent.width; height: 1; color: Style.dimText; opacity: 0.25 }
                            Column {
                                id: names
                                y: 5
                                width: table.nameWidth
                                Text {
                                    width: parent.width
                                    text: line.facts.name
                                    wrapMode: Text.WordWrap
                                    color: Style.text
                                    font { family: Style.textFont; pixelSize: 15 }
                                }
                                Note { width: parent.width; visible: text !== ""; text: line.facts.unit || ""; font.pixelSize: 12 }
                            }
                            Row {
                                x: table.nameWidth
                                anchors.verticalCenter: parent.verticalCenter
                                Repeater {
                                    model: panel.trainings
                                    Text {
                                        objectName: "cell-" + line.number + "-" + index
                                        width: table.valueWidth
                                        horizontalAlignment: Text.AlignRight
                                        text: line.facts.text ? line.facts.text(modelData) : Texts.number(modelData[line.facts.key], line.facts.decimals)
                                        color: Style.text
                                        font { family: Style.boldFont; bold: true; pixelSize: 15 }
                                    }
                                }
                            }
                        }
                    }
                    Item { width: 1; height: 8 }
                }
            }
        }
    }
}
