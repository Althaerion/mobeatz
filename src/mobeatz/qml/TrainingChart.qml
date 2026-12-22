import QtQuick 2.15
import QtQuick.Shapes 1.15
import "."
import "trainingtext.js" as Texts

// The course of one value over a whole training. Every value has a chart of its own, they lie above each other with
// the same time axis
Item {
    id: chart
    property string label
    property string unit
    property var values            // evenly spread over the training, NaN is a gap
    readonly property var course: values || []
    property color ink: Style.text
    property bool area: false
    property bool steps: false     // levels, no line between them

    readonly property bool available: course.some(function (value) { return !isNaN(value) })
    readonly property real highest: course.reduce(function (a, b) { return b > a ? b : a }, 0)
    readonly property real lowest: course.reduce(function (a, b) { return b < a ? b : a }, highest)
    // Areas and levels stand on 0, a line uses the height for its changes
    readonly property real base: area || steps ? 0 : Math.max(0, Math.floor(lowest / 10) * 10 - 5)

    height: 96
    visible: available

    function pieces() {
        var all = [], piece = [], w = plot.width, h = plot.height
        function add() { if (piece.length > 1) all.push(piece); piece = [] }
        for (var i = 0; i < course.length; i++) {
            if (isNaN(course[i])) { add(); continue }
            var y = h - h * (course[i] - base) / Math.max(1, highest - base)
            if (steps) {
                piece.push(Qt.point(w * i / course.length, y), Qt.point(w * (i + 1) / course.length, y))
            } else {
                piece.push(Qt.point(w * (i + 0.5) / course.length, y))
            }
        }
        add()
        if (area || steps)
            all = all.map(function (p) { return [Qt.point(p[0].x, h)].concat(p, [Qt.point(p[p.length - 1].x, h), Qt.point(p[0].x, h)]) })
        return all
    }

    Text {
        text: chart.label
        color: Style.text
        font { family: Style.boldFont; bold: true; pixelSize: 15 }
    }
    Text {
        anchors.right: parent.right
        text: (chart.base > 0 ? Texts.number(chart.lowest) + " bis " : "bis ") + Texts.number(chart.highest)
              + (chart.unit !== "" ? " " + chart.unit : "")
        color: Style.dimText
        font { family: Style.textFont; pixelSize: 14 }
    }
    Item {
        id: plot
        anchors { fill: parent; topMargin: 24 }
        layer.enabled: true
        layer.samples: 4
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Style.dimText; opacity: 0.35 }
        Shape {
            anchors.fill: parent
            ShapePath {
                fillColor: chart.area || chart.steps ? chart.ink : "transparent"
                strokeColor: chart.area || chart.steps ? "transparent" : chart.ink
                strokeWidth: chart.area || chart.steps ? -1 : 2.5
                joinStyle: ShapePath.RoundJoin
                capStyle: ShapePath.RoundCap
                PathMultiline { paths: plot.width > 0 && plot.height > 0 ? chart.pieces() : [] }
            }
        }
    }
}
