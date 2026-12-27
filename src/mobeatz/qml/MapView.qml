import QtQuick 2.15
import QtQuick.Shapes 1.15
import "."

// Karte: every moment of the training is a dot, to the right its power, upwards its pulse. Its color tells the minute,
// thin lines lead from one to the next. On a line from the corner the efficiency is the same. Right below the line of the template or of the own average one is fitter.
// Drawn once per second
LiveView {
    id: view
    objectName: "mapView"
    gliding: false

    readonly property color ground: "#0b4a4f"
    readonly property color fitGround: "#13666a"
    readonly property color ink: "#fff3df"
    readonly property color dimInk: "#d5ebe6"
    extraGround: ground
    extraInk: ink
    extraDimInk: dimInk

    readonly property QtObject heart: live ? live.metric("heart") : null
    readonly property QtObject power: live ? live.metric("power") : null
    readonly property bool beating: heart !== null && heart.available
    readonly property bool placed: beating && power !== null && power.available

    // ---- What today is compared with, in W per beat: the template up to the same second, else the last trainings,
    // else this training itself. NaN without any of them
    readonly property QtObject earlier: live ? live.earlier : null
    property real standard: NaN
    readonly property string standardName: withTemplate ? "als bei der Vorlage"
        : !earlier || !(earlier.efficiency > 0) ? "als im Schnitt dieses Trainings"
        : earlier.count === 1 ? "als beim letzten Training" : "als im Schnitt der letzten " + earlier.count + " Trainings"

    // ---- Axes. They follow the values, so that the most extreme ones are in the picture too
    property real fromWatts: 50
    property real toWatts: 250
    property real fromBpm: 90
    property real toBpm: 180
    function xOf(watts) { return (watts - fromWatts) / (toWatts - fromWatts) * plot.width }
    function yOf(bpm) { return (toBpm - bpm) / (toBpm - fromBpm) * plot.height }
    // The next step. Stays as it is as long as the value is only just over the step, else the picture would jump
    function edge(value, step, before) {
        var next = Math.ceil(value / step - 0.001) * step
        return next < before && before - value < 1.4 * step ? before : next
    }
    function stepOf(range, most, steps) {
        for (var i = 0; i < steps.length - 1 && range / steps[i] > most; i++) {}
        return steps[i]
    }
    function multiples(from, to, step) {
        var all = []
        for (var i = Math.ceil(from / step - 0.001); i * step <= to + 0.001; i++) all.push(i * step)
        return all
    }
    readonly property var wattMarks: multiples(fromWatts, toWatts, stepOf(toWatts - fromWatts, Math.max(2, plot.width / 70), [50, 100, 200, 500, 1000]))
    readonly property var bpmMarks: multiples(fromBpm, toBpm, stepOf(toBpm - fromBpm, Math.max(2, plot.height / 45), [10, 20, 50]))
    readonly property var efficiencies: {
        var from = fromWatts / toBpm, to = 2 * toWatts / (fromBpm + toBpm) // up to the middle of the right edge
        return multiples(Math.max(from, 0.1), to, stepOf(to - from, 10, [0.1, 0.2, 0.5, 1, 2, 5, 10]))
    }

    // ---- Colors: every minute has its own, six make a round. Blue to red as in the curve after the training
    readonly property var minuteColors: ["#b478ff", "#5b7cff", "#4fd46a", "#f4e04d", "#ff9838", "#ff4b55"]
    // Of this second of the training. Changes softly, 10 seconds before and after a full minute
    function minuteColor(second) {
        var minute = Math.floor(second / 60), into = second / 60 - minute, soft = 1 / 6
        function of(n) { return minuteColors[n % minuteColors.length] }
        if (into < soft && minute > 0) return Style.mix(of(minute - 1), of(minute), 0.5 + into / soft / 2)
        if (into > 1 - soft) return Style.mix(of(minute), of(minute + 1), (into - 1 + soft) / soft / 2)
        return Style.mix(of(minute), of(minute), 0)
    }
    // Earlier rounds are paler, the last minutes keep their full color
    function colorOf(second) {
        var rounds = Math.max(0, drawnSecond - second - 60) / (60 * minuteColors.length)
        return Style.mix(ground, minuteColor(second), Math.max(0.4, 1 - 0.4 * rounds))
    }
    property real drawnSecond: 0 // of the newest value, when the dots were made

    // ---- Dots: x watts, y bpm, z from 0 (old) to 1 (now), w the second of the training
    property var dots: []
    property var lines: [] // from dot to dot, not across a pause or a gap
    property var templateDots: []
    property bool moving: false // a new second, not a new size of the view
    property point now: Qt.point(NaN, NaN)
    // Power and pulse of the same moments. Power over 5 seconds, it jumps with every step. Without power or pulse
    // there is no dot
    function together(watts, beats, from, to) {
        var all = []
        for (var i = 0; i < Math.min(watts.length, beats.length); i++) {
            var sum = 0, count = 0
            for (var k = i; k >= 0 && watts[i].x - watts[k].x < 5; k--)
                if (!isNaN(watts[k].y)) { sum += watts[k].y; count++ }
            if (!isNaN(watts[i].y) && sum > 0 && beats[i].y > 0)
                all.push(Qt.vector4d(sum / count, beats[i].y, (watts[i].x - from) / Math.max(1, to - from), watts[i].x))
        }
        return all
    }
    function draw() {
        if (!live) return
        var second = live.seconds, start = timeWindow > 0 ? Math.max(0, second - timeWindow) : 0
        var today = together(live.series("power", start, second, 220), live.series("heart", start, second, 220), start, second)
        var then = [], length = withTemplate ? templateTraining.seconds : 0
        if (withTemplate)
            then = together(templateTraining.series("power", 0, length, 200), templateTraining.series("heart", 0, length, 200), 0, length)
        // All of the training, so that the axes stay when dots go
        var whole = timeWindow > 0 ? together(live.series("power", 0, second, 220), live.series("heart", 0, second, 220), 0, second) : []

        var average = withTemplate ? templateTraining.averageEfficiency(second) : earlier ? earlier.efficiency : NaN
        if (!withTemplate && !(average > 0)) average = live.averageEfficiency()
        standard = average > 0 ? average : NaN

        var lowW = Infinity, highW = -Infinity, lowH = Infinity, highH = -Infinity
        var lists = [today, then, whole]
        for (var n = 0; n < 3; n++) {
            for (var i = 0; i < lists[n].length; i++) {
                var dot = lists[n][i]
                lowW = Math.min(lowW, dot.x); highW = Math.max(highW, dot.x)
                lowH = Math.min(lowH, dot.y); highH = Math.max(highH, dot.y)
            }
        }
        if (highW < 0) { lowW = 80; highW = 200; lowH = 100; highH = 160 } // nothing yet
        var bottom = -edge(5 - lowH, 10, -fromBpm), top = Math.max(bottom + 40, edge(highH + 5, 10, toBpm))
        if (standard > 0) { // its line crosses the middle, and beside it there is room for the text
            lowW = Math.min(lowW, standard * (bottom + top) / 2)
            highW = Math.max(highW, standard * (bottom + top) / 2)
        }
        var left = Math.max(0, -edge(5 - lowW, 50, -fromWatts))
        if (standard > 0) highW = Math.max(highW, (standard * bottom - 0.35 * left) / 0.65)
        var right = Math.max(left + 100, edge(highW + 5, 50, toWatts))
        fromBpm = bottom; toBpm = top; fromWatts = left; toWatts = right

        var joined = []
        for (var j = 1; j < today.length; j++)
            if (!live.interrupted(today[j - 1].w, today[j].w)) joined.push({ from: today[j - 1], to: today[j] })
        drawnSecond = second
        dots = today
        lines = joined
        if (withTemplate || templateDots.length > 0) templateDots = then
        now = placed && today.length > 0 ? Qt.point(today[today.length - 1].x, heart.value) : Qt.point(NaN, NaN)
    }
    Component.onCompleted: { if (earlier) earlier.open(); draw() }
    onTimeWindowChanged: draw()
    Connections {
        target: view.live
        function onSecondsChanged() { view.moving = true; view.draw(); view.moving = false }
        function onStatusChanged() { view.draw() }
    }
    Connections {
        target: view.earlier
        function onChanged() { view.draw() }
    }
    Connections {
        target: view.templateTraining
        function onChanged() { Qt.callLater(view.draw) }
    }

    // ---- Picture
    Rectangle { anchors.fill: parent; color: view.ground }

    readonly property real columnX: Math.min(width * 0.68, width - controlsWidth - 12 - (inPlan ? 116 : 90)) // of the fields, landscape. With a plan room for its targets
    Item {
        id: plot
        objectName: "plot"
        x: view.marginLeft + 34
        y: view.landscape ? view.marginTop + 22 : view.controlsRoom + 105
        width: (view.landscape ? view.columnX - 24 : view.width - view.marginRight) - x
        height: (view.landscape ? view.height - view.marginBottom : view.fieldsTop - 14) - 26 - y

        Item {
            anchors.fill: parent
            clip: true
            layer.enabled: true
            layer.samples: 4
            Shape {
                objectName: "fitter"
                visible: view.standard > 0
                ShapePath {
                    id: region
                    readonly property real top: view.standard > 0 ? view.xOf(view.standard * view.toBpm) : 0
                    readonly property real bottom: view.standard > 0 ? view.xOf(view.standard * view.fromBpm) : 0
                    readonly property real right: Math.max(plot.width, top, bottom)
                    fillColor: view.fitGround
                    strokeWidth: -1
                    startX: top; startY: 0
                    PathLine { x: region.bottom; y: plot.height }
                    PathLine { x: region.right; y: plot.height }
                    PathLine { x: region.right; y: 0 }
                }
                ShapePath {
                    fillColor: "transparent"
                    strokeColor: view.ink
                    strokeWidth: 2
                    startX: region.top; startY: 0
                    PathLine { x: region.bottom; y: plot.height }
                }
            }
            Shape {
                ShapePath {
                    fillColor: "transparent"
                    strokeColor: "#4dffffff"
                    strokeWidth: 1
                    PathMultiline {
                        paths: view.efficiencies.map(function (e) {
                            return [Qt.point(view.xOf(e * view.toBpm), 0), Qt.point(view.xOf(e * view.fromBpm), plot.height)]
                        })
                    }
                }
            }
        }

        Repeater { // efficiency, where its line leaves the plot at the top
            model: view.efficiencies
            Text {
                objectName: "efficiencyMark"
                readonly property real at: view.xOf(modelData * view.toBpm)
                visible: at > 104 && at < plot.width - 10
                x: at - width / 2
                y: -20
                text: modelData.toFixed(1).replace(".", ",")
                color: view.dimInk
                font { family: Style.textFont; pixelSize: 14 }
            }
        }
        Text {
            y: -20
            text: "W pro Schlag"
            color: view.dimInk
            font { family: Style.textFont; pixelSize: 14 }
        }
        Repeater {
            model: view.bpmMarks
            Text {
                x: -8 - width
                y: view.yOf(modelData) - height / 2
                visible: modelData < view.toBpm
                text: modelData
                color: view.dimInk
                font { family: Style.textFont; pixelSize: 14 }
            }
        }
        Text { // where the highest mark would be
            x: -8 - width
            y: -height / 2 + 4
            text: "Puls"
            color: view.dimInk
            font { family: Style.boldFont; bold: true; pixelSize: 14 }
        }
        Repeater {
            model: view.wattMarks
            Text {
                x: view.xOf(modelData) - width / 2
                y: plot.height + 5
                visible: x + width < plot.width - 40
                text: modelData
                color: view.dimInk
                font { family: Style.textFont; pixelSize: 14 }
            }
        }
        Text {
            x: plot.width - width
            y: plot.height + 5
            text: "Watt"
            color: view.dimInk
            font { family: Style.boldFont; bold: true; pixelSize: 14 }
        }

        Column {
            objectName: "fitterText"
            readonly property real room: Math.min(plot.width - region.bottom - 24, 300)
            visible: view.standard > 0
            x: plot.width - width - 12
            y: plot.height - height - 10
            width: Math.max(100, room)
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignRight
                wrapMode: Text.WordWrap
                text: "hier bist du fitter"
                color: view.ink
                font { family: Style.boldFont; bold: true; pixelSize: 17 }
            }
            Text {
                objectName: "standardName"
                width: parent.width
                horizontalAlignment: Text.AlignRight
                wrapMode: Text.WordWrap
                text: view.standardName
                color: view.dimInk
                font { family: Style.textFont; pixelSize: 15 }
            }
        }

        Repeater {
            model: 220
            Rectangle {
                readonly property var dot: index < view.templateDots.length ? view.templateDots[index] : null
                objectName: "templateDot"
                visible: dot !== null
                x: dot ? view.xOf(dot.x) - width / 2 : 0
                y: dot ? view.yOf(dot.y) - height / 2 : 0
                width: 5; height: 5; radius: 2.5
                color: "#66ffffff"
            }
        }
        Repeater {
            model: 222
            Rectangle {
                readonly property var line: index < view.lines.length ? view.lines[index] : null
                readonly property real startX: line ? view.xOf(line.from.x) : 0
                readonly property real startY: line ? view.yOf(line.from.y) : 0
                readonly property real alongX: line ? view.xOf(line.to.x) - startX : 0
                readonly property real alongY: line ? view.yOf(line.to.y) - startY : 0
                readonly property real from: line ? line.from.w : 0 // seconds of the training
                readonly property real to: line ? line.to.w : 0
                objectName: "line"
                visible: line !== null
                x: startX
                y: startY - height / 2
                width: Math.sqrt(alongX * alongX + alongY * alongY)
                height: 1
                antialiasing: true
                transformOrigin: Item.Left
                rotation: Math.atan2(alongY, alongX) * 180 / Math.PI
                color: line ? view.colorOf(to) : "transparent"
            }
        }
        Repeater { // the older, the smaller
            model: 222 // series() gives up to two more than asked for
            Rectangle {
                readonly property var dot: index < view.dots.length ? view.dots[index] : null
                objectName: "dot"
                visible: dot !== null
                readonly property real second: dot ? dot.w : 0
                x: dot ? view.xOf(dot.x) - width / 2 : 0
                y: dot ? view.yOf(dot.y) - height / 2 : 0
                width: dot ? 4 + 7 * dot.z : 0; height: width; radius: width / 2
                color: dot ? view.colorOf(second) : "transparent"
            }
        }

        Rectangle { // now
            id: mark
            objectName: "mark"
            readonly property real centerX: isNaN(view.now.x) ? 0 : Math.max(17, Math.min(plot.width - 17, view.xOf(view.now.x)))
            readonly property real centerY: isNaN(view.now.y) ? 0 : Math.max(17, Math.min(plot.height - 17, view.yOf(view.now.y)))
            visible: !isNaN(view.now.x)
            width: 34; height: 34; radius: 17
            x: centerX - 17
            y: centerY - 17
            Behavior on x { enabled: view.animated && view.moving && mark.visible; NumberAnimation { duration: view.tick } }
            Behavior on y { enabled: view.animated && view.moving && mark.visible; NumberAnimation { duration: view.tick } }
            color: "transparent"
            PulseGlow {
                anchors.fill: parent
                reach: 20
                live: view.live; beat: heartBeat.beat; still: view.reducedMotion
            }
            Rectangle {
                objectName: "markDisc"
                anchors.fill: parent
                radius: 17
                scale: 1 + 0.35 * heartBeat.beat
                color: view.minuteColor(view.drawnSecond)
                border { width: 3; color: view.ink }
            }
            HeartBeat {
                id: heartBeat
                objectName: "heartBeat"
                heart: view.beating ? view.heart.value : 0
                active: !view.reducedMotion
            }
            HeartShape {
                objectName: "heartShape"
                anchors.centerIn: parent
                width: 20
                color: view.ground
            }
        }
        Rectangle {
            objectName: "zoneBox"
            readonly property bool toLeft: mark.centerX + 26 + width > plot.width
            x: !mark.visible ? 8 : toLeft ? mark.x - width - 8 : mark.x + mark.width + 8
            y: mark.visible ? mark.y + (mark.height - height) / 2 : 8
            width: zoneText.width; height: 26; radius: 8
            color: "#cc0b4a4f"
            Text {
                id: zoneText
                objectName: "zoneName"
                leftPadding: 7; rightPadding: 7
                anchors.verticalCenter: parent.verticalCenter
                text: !view.beating ? "kein Puls" : view.placed ? view.live.zoneName : view.live.zoneName + ", keine Leistung"
                color: view.ink
                font { family: Style.boldFont; bold: true; pixelSize: 17 }
            }
        }
    }

    // ---- Display fields: beside the map below the buttons, or above and below the map
    readonly property real fieldsTop: height - marginBottom - 156
    readonly property var places: {
        var all, half, i, list
        if (landscape) {
            var x = columnX, y = controlsRoom + 8
            all = width - marginRight - x
            half = (all - 16) / 2
            var room = height - marginBottom - y, row = Math.min(68, room * 0.27), big = Math.min(88, room - 2 * row - 26)
            list = [{ x: x, y: y, w: all, size: big }]
            for (i = 0; i < 4; i++)
                list.push({ x: x + i % 2 * (half + 16), y: y + big + 26 + Math.floor(i / 2) * row, w: half, size: row - 24 })
            list.push({ x: x, y: marginTop, w: width - controlsWidth - 12 - x, size: 44 })
            return list
        }
        all = width - marginLeft - marginRight
        var third = (all - 24) / 3
        list = [{ x: marginLeft, y: controlsRoom - 30, w: all - 150, size: 84 }]
        for (i = 0; i < 4; i++)
            list.push({ x: marginLeft + i % 3 * (third + 12), y: fieldsTop + Math.floor(i / 3) * 80, w: third, size: 52 })
        list.push({ x: marginLeft + third + 12, y: fieldsTop + 80, w: 2 * third + 12, size: 52 })
        return list
    }
    Repeater {
        model: ["efficiency", "heart", "power", "cadence", "resistance", "elapsed"]
        MetricField {
            objectName: index < 5 ? "field" + index : "fieldTime"
            host: view; name: index < 5 ? "value" + index : "time"; standard: index < 5 ? modelData : view.timeMetric
            standardText: [view.efficiencyText, "", view.powerText, "", "", view.timeText][index]
            x: view.places[index].x
            y: view.places[index].y
            width: view.places[index].w
            size: view.places[index].size
            labelSize: index === 0 ? 17 : 15
            ink: view.ink
            labelInk: view.dimInk
        }
    }
}
