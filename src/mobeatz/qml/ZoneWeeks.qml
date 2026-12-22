import QtQuick 2.15
import "."
import "trainingtext.js" as Texts

// Time in the zones, one bar per week, and the sums of the whole period
Rectangle {
    id: chart
    property var weeks: [] // of TrainingComparison.trends()
    readonly property var sums: [0, 1, 2, 3, 4].map(function (zone) {
        return weeks.reduce(function (sum, week) { return sum + week.seconds[zone] }, 0)
    })
    readonly property int highest: weeks.reduce(function (most, week) { return Math.max(most, total(week.seconds)) }, 0)
    function total(seconds) { return seconds.reduce(function (a, b) { return a + b }, 0) }

    height: column.height + 24
    radius: 16
    color: Style.card

    Column {
        id: column
        x: 14
        y: 12
        width: parent.width - 28
        spacing: 6
        Text {
            text: "Zeit je Pulszone und Woche"
            color: Style.text
            font { family: Style.boldFont; bold: true; pixelSize: 18 }
        }
        Text {
            width: parent.width
            text: chart.highest > 0 ? "Meiste Zeit in einer Woche: " + Texts.duration(chart.highest)
                                    : "In diesem Zeitraum wurde kein Puls gemessen."
            color: Style.dimText
            wrapMode: Text.WordWrap
            font { family: Style.textFont; pixelSize: 15 }
        }
        Item {
            id: plot
            visible: chart.highest > 0
            width: parent.width
            height: 96
            readonly property real slot: width / Math.max(1, chart.weeks.length)
            Repeater {
                model: chart.weeks
                Column {
                    x: plot.slot * index + (plot.slot - width) / 2
                    width: Math.min(24, plot.slot - 2)
                    anchors.bottom: parent.bottom
                    Repeater {
                        model: [5, 4, 3, 2, 1] // the hardest on top
                        Item {
                            readonly property int seconds: chart.weeks[parent.week].seconds[modelData - 1]
                            width: parent.width
                            height: plot.height * seconds / Math.max(1, chart.highest)
                            Rectangle {
                                width: parent.width
                                height: Math.max(0, parent.height - 1) // a gap between two zones
                                color: Style.zoneColors[modelData - 1]
                            }
                        }
                    }
                    readonly property int week: index
                }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Style.dimText; opacity: 0.35 }
        }
        Item {
            visible: plot.visible
            width: parent.width
            height: 16
            Text {
                text: chart.weeks.length > 0 ? "ab " + Qt.formatDate(chart.weeks[0].start, "dd.MM.") : ""
                color: Style.dimText
                font { family: Style.textFont; pixelSize: 13 }
            }
            Text { anchors.right: parent.right; text: "diese Woche"; color: Style.dimText; font { family: Style.textFont; pixelSize: 13 } }
        }
        Repeater {
            model: plot.visible ? [5, 4, 3, 2, 1] : []
            Item {
                width: column.width
                height: 22
                Rectangle { anchors.verticalCenter: parent.verticalCenter; width: 14; height: 14; radius: 4; color: Style.zoneColors[modelData - 1] }
                Text {
                    x: 22
                    anchors.verticalCenter: parent.verticalCenter
                    text: modelData + " " + Texts.zoneNames[modelData - 1]
                    color: Style.text
                    font { family: Style.textFont; pixelSize: 15 }
                }
                Text {
                    objectName: "zoneSum" + modelData
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    text: Texts.duration(chart.sums[modelData - 1])
                    color: Style.text
                    font { family: Style.boldFont; bold: true; pixelSize: 15 }
                }
            }
        }
    }
}
