import QtQuick 2.15
import QtQuick.Shapes 1.15
import "."

// The Pulsvorhersage, narrow: the last minutes, the target, and where the pulse probably goes. Light on the ground of
// the bar. The mark beside the number says without a color whether it lands in the target, above or below it
Item {
    id: chart
    property QtObject forecast // PulseForecast
    property real split: 0.55 // of the width, for what has been
    property bool hinting: true // there is room for the hint

    readonly property bool known: forecast.way.length > 0
    readonly property color ink: forecast.side === 0 ? "#7cc3a8" : Style.accent
    readonly property real now: plot.width * split
    Accessible.role: Accessible.StaticText
    Accessible.name: forecast.description

    function xOf(second) {
        return second <= 0 ? now * (1 + second / 240) : now + (plot.width - now) * second / 180
    }
    function yOf(pulse) {
        var y = plot.height * (forecast.highest - pulse) / Math.max(1, forecast.highest - forecast.lowest)
        return Math.max(1, Math.min(plot.height - 1, y))
    }
    function line(points) { return points.map(function (p) { return Qt.point(xOf(p.x), yOf(p.y)) }) }
    function course() { // in pieces between the gaps
        var all = [], piece = []
        function add() { if (piece.length > 1) all.push(piece); piece = [] }
        forecast.course.forEach(function (p) { if (isNaN(p.y)) add(); else piece.push(Qt.point(xOf(p.x), yOf(p.y))) })
        add()
        return all
    }
    // The upper edge and back on the lower one. Never unshift() here: in Qt 5.15 concat() loses points of such a list
    function fan(share) {
        var edge = [], count = forecast.way.length
        function add(i, side) {
            var p = forecast.way[i]
            edge.push(Qt.point(xOf(p.x), yOf(p.y + side * forecast.off[i] * share)))
        }
        for (var i = 0; i < count; i++) add(i, 1)
        for (i = count - 1; i >= 0; i--) add(i, -1)
        return edge
    }

    Item {
        id: plot
        objectName: "forecastPlot"
        y: hint.visible ? hint.height : 0
        width: parent.width - 36
        height: parent.height - y
        layer.enabled: true
        layer.samples: 4
        Rectangle {
            objectName: "forecastTarget"
            y: chart.yOf(chart.forecast.target + chart.forecast.window)
            width: parent.width
            height: chart.yOf(chart.forecast.target - chart.forecast.window) - y
            color: Style.text
            opacity: 0.16
        }
        Shape {
            anchors.fill: parent
            ShapePath {
                strokeWidth: -1
                fillColor: Qt.rgba(chart.ink.r, chart.ink.g, chart.ink.b, 0.32)
                PathPolyline { path: chart.fan(1) }
            }
            ShapePath {
                strokeWidth: -1
                fillColor: Qt.rgba(chart.ink.r, chart.ink.g, chart.ink.b, 0.45)
                PathPolyline { path: chart.fan(0.45) }
            }
            ShapePath {
                strokeColor: Style.dimText; strokeWidth: 2; fillColor: "transparent"
                strokeStyle: ShapePath.DashLine; dashPattern: [1.5, 2]
                PathPolyline { path: chart.line(chart.forecast.unchanged) }
            }
            ShapePath {
                strokeColor: chart.ink; strokeWidth: 2; fillColor: "transparent"
                PathPolyline { path: chart.line(chart.forecast.way) }
            }
            ShapePath {
                strokeColor: Style.text; strokeWidth: 2; fillColor: "transparent"
                joinStyle: ShapePath.RoundJoin
                PathMultiline { paths: chart.course() }
            }
        }
        Rectangle { objectName: "forecastNow"; x: chart.now; width: 1; height: parent.height; color: Style.text; opacity: 0.35 }
        Rectangle { // now
            readonly property var last: chart.forecast.course.length > 0 ? chart.forecast.course[chart.forecast.course.length - 1] : null
            visible: last !== null && !isNaN(last.y)
            x: chart.now - width / 2
            y: visible ? chart.yOf(last.y) - height / 2 : 0
            width: 11; height: 11; radius: 5.5
            color: Style.text
            border { width: 2; color: Style.ground }
        }
    }
    Text { // above the plot, where no line comes
        id: hint
        objectName: "forecastHint"
        visible: chart.hinting && text !== ""
        width: plot.width
        height: 16
        text: chart.forecast.hint
        color: Style.text
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: 11
        font { family: Style.textFont; pixelSize: 13 }
    }

    // What to expect, on its height
    Item {
        id: numbers
        visible: chart.known
        anchors { left: plot.right; leftMargin: 5; right: parent.right }
        height: parent.height
        readonly property real landing: chart.known ? plot.y + chart.yOf(chart.forecast.way[chart.forecast.way.length - 1].y) : 0
        readonly property real without: chart.forecast.unchanged.length > 0 ? plot.y + chart.yOf(chart.forecast.unchanged[chart.forecast.unchanged.length - 1].y) : -1
        // The mark is on the side where the other number is not
        readonly property bool markBelow: without >= 0 && without < landing ? landing <= height - 21 : landing < 21
        Text {
            id: number
            objectName: "forecastLanding"
            y: Math.max(numbers.markBelow ? 0 : 12, Math.min(parent.height - height - (numbers.markBelow ? 12 : 0), numbers.landing - height / 2))
            width: parent.width
            height: 18
            verticalAlignment: Text.AlignVCenter
            text: chart.forecast.landing
            color: Style.text
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: 12
            font { family: Style.boldFont; bold: true; pixelSize: 16 }
        }
        Shape {
            objectName: "forecastMark" // a tick, or an arrow
            x: 8
            y: numbers.markBelow ? number.y + number.height + 1 : number.y - 11
            width: 12; height: 10
            layer.enabled: true
            layer.samples: 4
            ShapePath {
                strokeColor: chart.ink; strokeWidth: 2.5; fillColor: "transparent"
                capStyle: ShapePath.RoundCap; joinStyle: ShapePath.RoundJoin
                PathSvg { path: chart.forecast.side === 0 ? "M2 5 L5 8 L10 2" : chart.forecast.side > 0 ? "M2 7 L6 2 L10 7" : "M2 3 L6 8 L10 3" }
            }
        }
        Text { // without the change
            objectName: "forecastUnchanged"
            visible: numbers.without >= 0 && (y + height <= Math.min(number.y, numbers.markBelow ? number.y : number.y - 11)
                                              || y >= number.y + number.height + (numbers.markBelow ? 11 : 0))
            y: Math.max(0, Math.min(parent.height - height, numbers.without - height / 2))
            height: 15
            verticalAlignment: Text.AlignVCenter
            text: numbers.without >= 0 ? Math.round(chart.forecast.unchanged[chart.forecast.unchanged.length - 1].y) : ""
            color: Style.dimText
            font { family: Style.boldFont; bold: true; pixelSize: 13 }
        }
    }
}
