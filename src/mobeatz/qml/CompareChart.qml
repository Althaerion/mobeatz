import QtQuick 2.15
import QtQuick.Shapes 1.15
import "."
import "trainingtext.js" as Texts

// The courses of one value of two to four trainings over each other, all from their start on
Item {
    id: chart
    property var compared: ({}) // TrainingComparison.compared
    property string course      // name of the course in it
    property string label
    property string unit
    property int decimals: 0
    property bool steps: false  // levels

    readonly property var courses: (compared.trainings || []).map(function (training) { return training[course] })
    readonly property var all: [].concat.apply([], courses).filter(function (value) { return !isNaN(value) })
    readonly property real highest: all.reduce(function (a, b) { return b > a ? b : a }, 0)
    readonly property real lowest: all.reduce(function (a, b) { return b < a ? b : a }, highest)
    readonly property real base: Math.max(0, lowest - 0.1 * (highest - lowest))
    readonly property real step: plot.width * (compared.step || 1) / Math.max(1, compared.seconds || 1)

    height: 150
    visible: all.length > 0

    function yOf(value) { return plot.height - (plot.height - 2) * (value - base) / Math.max(0.001, highest - base) }
    function pieces(values) {
        var all = [], piece = []
        function add() { if (piece.length > 1) all.push(piece); piece = [] }
        for (var i = 0; i < values.length; i++) {
            if (isNaN(values[i])) { add(); continue }
            var y = yOf(values[i])
            if (steps) piece.push(Qt.point(step * i, y), Qt.point(step * (i + 1), y))
            else piece.push(Qt.point(step * (i + 0.5), y))
        }
        add()
        return all
    }
    // Where the letter of a training sits on its line: each at another time, so they do not cover each other
    function letterAt(number) {
        var values = courses[number]
        for (var i = Math.floor(values.length * (number + 1) / (courses.length + 1)); i < values.length; i++)
            if (!isNaN(values[i])) return i
        return -1
    }

    Text {
        text: chart.label
        color: Style.text
        font { family: Style.boldFont; bold: true; pixelSize: 15 }
    }
    Text {
        anchors.right: parent.right
        text: Texts.number(chart.lowest, chart.decimals) + " bis " + Texts.number(chart.highest, chart.decimals)
              + (chart.unit !== "" ? " " + chart.unit : "")
        color: Style.dimText
        font { family: Style.textFont; pixelSize: 14 }
    }
    Item {
        id: plot
        anchors { fill: parent; topMargin: 24 }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Style.dimText; opacity: 0.35 }
        Repeater {
            model: chart.courses.length
            Shape {
                anchors.fill: parent
                z: index // the solid line at the bottom, else it hides those that run exactly the same
                layer.enabled: true
                layer.samples: 4
                ShapePath {
                    fillColor: "transparent"
                    strokeColor: Style.seriesColors[index]
                    strokeWidth: 2.5
                    strokeStyle: index === 0 ? ShapePath.SolidLine : ShapePath.DashLine
                    dashPattern: Style.seriesDashes[index]
                    joinStyle: ShapePath.RoundJoin
                    capStyle: ShapePath.FlatCap
                    PathMultiline { paths: plot.width > 0 && plot.height > 0 ? chart.pieces(chart.courses[index]) : [] }
                }
            }
        }
        Repeater {
            model: chart.courses.length
            SeriesKey {
                z: 4
                readonly property int at: chart.letterAt(index)
                visible: at >= 0
                number: index
                line: false
                width: 20; height: 20
                x: chart.step * (at + 0.5) - 10
                y: at < 0 ? 0 : Math.max(0, Math.min(plot.height - 20, chart.yOf(chart.courses[index][at]) - 10))
            }
        }
    }
}
