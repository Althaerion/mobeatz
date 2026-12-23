import QtQuick 2.15
import QtQuick.Shapes 1.15
import "."
import "trainingtext.js" as Texts

// One value of comparable trainings over the weeks: what the app says about it, a point per training, and the line
// the statement comes from
Rectangle {
    id: chart
    property var trend: ({}) // of TrainingComparison.trends()
    property string unit
    property int decimals: 0
    property string note // below the statement
    property bool aroundZero: false // a percentage or a few beats, 10 % of it would be nothing
    property string since // the left end of the time axis

    readonly property var points: trend.points || []
    readonly property var values: points.map(function (point) { return point.value })
    readonly property real middle: (Math.max.apply(null, values) + Math.min.apply(null, values)) / 2
    // At least 10 % (or 5 points) up and down, else a small difference looks like a big one
    readonly property real range: Math.max(aroundZero ? 5 : middle * 0.1, 1.15 * (Math.max.apply(null, values) - middle))

    function yOf(value) { return plot.height * (0.5 - (value - middle) / range / 2) }

    height: column.height + 24
    radius: 16
    color: Style.card

    Column {
        id: column
        x: 14
        y: 12
        width: parent.width - 28
        spacing: 4
        Text {
            objectName: "statement"
            width: parent.width
            text: chart.trend.text || ""
            color: Style.text
            wrapMode: Text.WordWrap
            font { family: Style.boldFont; bold: true; pixelSize: 18 }
        }
        Text {
            visible: chart.points.length > 0
            width: parent.width
            text: chart.trend.hasLine ? "Linie: von " + Texts.number(chart.trend.before, chart.decimals) + " auf "
                                        + Texts.number(chart.trend.after, chart.decimals) + " " + chart.unit
                                      : "Zuletzt " + Texts.number(chart.values[0], chart.decimals) + " " + chart.unit
            color: Style.dimText
            font { family: Style.textFont; pixelSize: 15 }
        }
        Text {
            objectName: "trendNote"
            visible: text !== ""
            width: parent.width
            text: chart.note
            color: Style.dimText
            wrapMode: Text.WordWrap
            font { family: Style.textFont; pixelSize: 15 }
        }
        Item {
            id: plot
            visible: chart.points.length > 0
            width: parent.width
            height: 84
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Style.dimText; opacity: 0.35 }
            Shape {
                anchors.fill: parent
                visible: chart.trend.hasLine === true
                layer.enabled: true
                layer.samples: 4
                ShapePath {
                    strokeColor: Style.dimText
                    strokeWidth: 2
                    fillColor: "transparent"
                    startX: plot.width * (chart.trend.first || 0)
                    startY: chart.trend.hasLine ? chart.yOf(chart.trend.before) : 0
                    PathLine {
                        x: plot.width * (chart.trend.last || 0)
                        y: chart.trend.hasLine ? chart.yOf(chart.trend.after) : 0
                    }
                }
            }
            Repeater {
                model: chart.points
                Rectangle {
                    x: Math.max(0, Math.min(plot.width - width, plot.width * modelData.x - width / 2))
                    y: chart.yOf(modelData.value) - height / 2
                    width: 12; height: 12; radius: 6
                    color: Style.accent
                    border { width: 2; color: Style.card } // apart where two lie over each other
                }
            }
        }
        Item {
            visible: chart.points.length > 0
            width: parent.width
            height: 16
            Text { text: chart.since; color: Style.dimText; font { family: Style.textFont; pixelSize: 13 } }
            Text { anchors.right: parent.right; text: "heute"; color: Style.dimText; font { family: Style.textFont; pixelSize: 13 } }
        }
    }
}
