import QtQuick 2.15
import "."
import "trainingtext.js" as Texts

// The pulse over the power. One training: its band with the seconds behind it, or its loops as measured, both colored
// from the start to the end. Two to four trainings: their bands over each other. Painted once, however long they were
Item {
    id: chart
    property var curves: []     // of PulsePower::toVariant(), an empty one keeps its letter
    property bool loops: false  // instead of the band, for one training
    property bool series: false // colors, lines and letters of a comparison

    readonly property var bands: curves.map(function (curve) { return curve.band || [] })
    readonly property var points: (series || !curves.length ? null : loops ? curves[0].loops : curves[0].moved) || { watts: [], pulses: [] }
    readonly property bool drawable: loops ? points.watts.length > 0 : bands.some(function (band) { return band.length > 0 })
    readonly property var range: rangeOf(bands, points)
    property bool rainbow: true // else one hue, ever lighter: also without seeing colors
    // From the start to the end. Every one can be seen on the ground
    readonly property var steps: rainbow ? ["#5b7cff", "#2fc7e8", "#4fd46a", "#f4e04d", "#ff9838", "#ff4b55"] : ["#96602e", "#f3b25e", "#fff0d6"]

    height: 270
    visible: drawable

    function rangeOf(bands, points) {
        var watts = points.watts.filter(function (value) { return !isNaN(value) })
        var pulses = points.pulses.filter(function (value) { return !isNaN(value) })
        if (!loops) bands.forEach(function (band) { band.forEach(function (at) { watts.push(at.watts); pulses.push(at.low, at.high) }) })
        if (!watts.length) return { left: 0, right: 1, bottom: 0, top: 1 }
        function least(values) { return values.reduce(function (a, b) { return b < a ? b : a }) }
        function most(values) { return values.reduce(function (a, b) { return b > a ? b : a }) }
        var middle = (least(watts) + most(watts)) / 2 // a steady training is not blown up to the whole width
        return { left: Math.max(0, Math.min(least(watts) - 5, middle - 30)), right: Math.max(most(watts) + 5, middle + 30),
                 bottom: least(pulses) - 3, top: Math.max(most(pulses) + 3, least(pulses) + 17) }
    }
    function xOf(watts) { return plot.width * (watts - range.left) / (range.right - range.left) }
    function yOf(pulse) { return plot.height * (range.top - pulse) / (range.top - range.bottom) }
    function ticks(from, to, most) {
        var step = [5, 10, 20, 25, 50, 100, 200, 500].filter(function (step) { return (to - from) / step <= most })[0] || 1000
        var all = []
        for (var value = Math.ceil(from / step) * step; value <= to; value += step) all.push(value)
        return all
    }
    function colorAt(part) {
        var step = Math.min(steps.length - 2, Math.floor(part * (steps.length - 1)))
        return Style.mix(steps[step], steps[step + 1], part * (steps.length - 1) - step)
    }
    // Steps of a band without a gap between them
    function pieces(band) {
        var all = []
        band.forEach(function (at, i) {
            if (i === 0 || at.watts - band[i - 1].watts > 5) all.push([])
            all[all.length - 1].push(at)
        })
        return all
    }
    function firstPoint() { for (var i = 0; i < points.watts.length; i++) if (!isNaN(points.watts[i])) return i; return -1 }
    function lastPoint() { for (var i = points.watts.length - 1; i >= 0; i--) if (!isNaN(points.watts[i])) return i; return -1 }

    component Label: Text {
        color: Style.dimText
        font { family: Style.textFont; pixelSize: 13 }
    }

    Label { text: "Puls in bpm" }
    Item {
        id: plot
        anchors { fill: parent; leftMargin: 34; topMargin: 24; bottomMargin: 40; rightMargin: 14 }
        Repeater {
            model: chart.ticks(chart.range.bottom, chart.range.top, 7)
            Item {
                y: chart.yOf(modelData)
                width: plot.width
                Rectangle { width: parent.width; height: 1; color: Style.dimText; opacity: 0.2 }
                Label { x: -34; width: 28; anchors.verticalCenter: parent.verticalCenter; horizontalAlignment: Text.AlignRight; text: modelData }
            }
        }
        Repeater {
            model: chart.ticks(chart.range.left, chart.range.right, plot.width / 60)
            Item {
                x: chart.xOf(modelData)
                height: plot.height
                Rectangle { width: 1; height: parent.height; color: Style.dimText; opacity: 0.2 }
                Label { anchors { top: parent.bottom; topMargin: 3; horizontalCenter: parent.horizontalCenter } text: modelData }
            }
        }
        Canvas {
            id: canvas
            anchors.fill: parent
            // Everything that is painted
            readonly property var painted: [chart.curves, chart.loops, chart.range, chart.steps]
            onPaintedChanged: requestPaint()
            onPaint: {
                var g = getContext("2d")
                g.clearRect(0, 0, width, height)
                g.lineJoin = "round"
                g.lineCap = "round"
                if (chart.loops) paintLoops(g)
                else {
                    chart.bands.forEach(function (band, number) { paintArea(g, band, number) })
                    if (!chart.series) paintPoints(g)
                    chart.bands.forEach(function (band, number) { paintMiddle(g, band, number) })
                }
            }
            function paintLoops(g) {
                var watts = chart.points.watts, pulses = chart.points.pulses
                g.lineWidth = 2
                for (var i = 1; i < watts.length; i++) {
                    if (isNaN(watts[i]) || isNaN(watts[i - 1])) continue
                    g.strokeStyle = chart.colorAt(i / watts.length)
                    g.beginPath()
                    g.moveTo(chart.xOf(watts[i - 1]), chart.yOf(pulses[i - 1]))
                    g.lineTo(chart.xOf(watts[i]), chart.yOf(pulses[i]))
                    g.stroke()
                }
            }
            function paintPoints(g) {
                var watts = chart.points.watts, pulses = chart.points.pulses
                for (var i = 0; i < watts.length; i++) {
                    if (isNaN(watts[i])) continue
                    g.fillStyle = chart.colorAt(i / watts.length)
                    g.beginPath()
                    g.arc(chart.xOf(watts[i]), chart.yOf(pulses[i]), 2, 0, 2 * Math.PI)
                    g.fill()
                }
            }
            // A step is 5 W wide: also one alone can be seen
            function trace(g, piece, value, back) {
                var ends = [{ at: piece[0], x: -2.5 }].concat(piece.map(function (at) { return { at: at, x: 0 } }), [{ at: piece[piece.length - 1], x: 2.5 }])
                if (back) ends.reverse()
                ends.forEach(function (end) { g.lineTo(chart.xOf(end.at.watts + end.x), chart.yOf(end.at[value])) })
            }
            function paintArea(g, band, number) {
                var ink = Qt.lighter(chart.series ? Style.seriesColors[number] : Style.text, 1)
                g.fillStyle = Qt.rgba(ink.r, ink.g, ink.b, chart.series ? 0.22 : 0.14)
                chart.pieces(band).forEach(function (piece) {
                    g.beginPath()
                    trace(g, piece, "low", false)
                    trace(g, piece, "high", true)
                    g.closePath()
                    g.fill()
                })
            }
            function paintMiddle(g, band, number) {
                g.strokeStyle = chart.series ? Style.seriesColors[number] : Style.text
                g.lineWidth = 2.5
                if (chart.series && number > 0) g.setLineDash(Style.seriesDashes[number])
                g.lineCap = "butt"
                chart.pieces(band).forEach(function (piece) {
                    g.beginPath()
                    trace(g, piece, "middle", false)
                    g.stroke()
                })
                g.setLineDash([])
            }
        }
        // Letters at another place on every line, so they do not cover each other
        Repeater {
            model: chart.series ? chart.bands.length : 0
            SeriesKey {
                readonly property var band: chart.bands[index]
                readonly property var at: band[Math.floor(band.length * (index + 1) / (chart.bands.length + 1))]
                objectName: "bandLetter" + index
                visible: band.length > 0
                number: index
                line: false
                width: 20; height: 20
                x: visible ? chart.xOf(at.watts) - 10 : 0
                y: visible ? chart.yOf(at.middle) - 10 : 0
            }
        }
        Repeater {
            model: chart.loops && chart.drawable ? [{ name: "Anfang", at: chart.firstPoint() }, { name: "Ende", at: chart.lastPoint() }] : []
            Rectangle {
                x: chart.xOf(chart.points.watts[modelData.at]) - 6
                y: chart.yOf(chart.points.pulses[modelData.at]) - 6
                width: 12; height: 12; radius: 6
                color: chart.steps[index * (chart.steps.length - 1)]
                border { width: 2; color: Style.ground }
                Rectangle {
                    x: Math.max(-parent.x, Math.min(plot.width - parent.x - width, 6 - width / 2))
                    y: (index === 0) === (parent.y < plot.height - 40) ? 14 : -height - 2
                    width: name.width + 8; height: name.height + 2; radius: 4
                    color: Style.ground
                    opacity: 0.85
                    Text { id: name; x: 4; y: 1; text: modelData.name; color: Style.text; font { family: Style.boldFont; bold: true; pixelSize: 13 } }
                }
            }
        }
    }
    Label { anchors { bottom: parent.bottom; right: parent.right } text: "Leistung in Watt" }
}
