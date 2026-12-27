import QtQuick 2.15
import QtQuick.Shapes 1.15
import "."

// Leiter: the heart rate zones are floors with their limits and times, the pulse climbs up and down.
// The curve is drawn once per second and glides by as a finished picture
LiveView {
    id: view
    objectName: "ladderView"

    // Without a pulse, then the zones 1 to 5
    readonly property var palette: ["#b9b9b9", "#cfe8ef", "#a9dfb0", "#ffe27a", "#ffac6b", "#ff7d7d"]
    readonly property color ink: "#141414"
    readonly property color dimInk: "#4c4c4c"
    extraGround: "#ffffff"
    extraInk: ink
    extraDimInk: dimInk
    topColor: floorColor(5)
    function floorColor(floor) { return floor === zone ? palette[floor] : Style.mix(palette[floor], "#ffffff", 0.62) }

    readonly property QtObject heart: live ? live.metric("heart") : null
    readonly property bool beating: heart !== null && heart.available
    readonly property int zone: live ? live.zone : 0
    property real shownHeart: beating ? heart.value : 0
    Behavior on shownHeart { enabled: view.animated; NumberAnimation { duration: view.tick } }

    // ---- Floors
    readonly property var limits: live ? live.zoneLimits : [120, 132, 145, 157, 170, 182]
    readonly property real ladderWidth: landscape ? Math.min(width * 0.66, width - controlsWidth - 12 - 20 - (inPlan ? 116 : 90)) : width // room for the time, with a plan for its targets
    readonly property real ladderHeight: landscape ? height : height * 0.7
    readonly property real ladderTop: landscape ? (frame ? frame.insetTop : 0) : controlsRoom + 4 // the highest floor also fills the room above
    // All floors are equally high, however close the limits are. The lowest one is higher, it also holds the warm-up
    readonly property real lowestPart: 1.6
    readonly property real floorHeight: (ladderHeight - ladderTop) / (4 + lowestPart)
    function floorY(zone) { return ladderTop + (5 - zone) * floorHeight }
    // Every pulse stays in the picture, below the lowest and above the highest limit too
    function heartY(bpm) {
        var from = limits[0] - 30, to = limits[1], bottom = ladderHeight, high = lowestPart * floorHeight
        for (var i = 1; i < 5 && bpm >= limits[i]; i++) {
            bottom = floorY(i)
            high = floorHeight
            from = limits[i]
            to = limits[i + 1]
        }
        var y = bottom - Math.max(0, bpm - from) / Math.max(1, to - from) * high
        return Math.max(ladderTop + 4, Math.min(ladderHeight - 4, y))
    }

    // ---- Curve
    readonly property real textWidth: landscape ? 130 : 94
    readonly property real pastX: marginLeft + textWidth + 8
    readonly property real nowX: mark.x - 30 // the dot of the pointer
    // Pixels per second
    function scaleAt(second) { return (nowX - pastX) / (timeWindow > 0 ? timeWindow : Math.max(60, second)) }
    property int drawnSecond: 0
    property real drawnScale: 1

    function draw() {
        if (!live || nowX <= pastX) return
        drawnSecond = live.seconds
        drawnScale = scaleAt(drawnSecond)
        var from = timeWindow > 0 ? drawnSecond - timeWindow - 15 : 0
        function place(second, bpm) { return Qt.point(curve.width + (second - drawnSecond) * drawnScale, heartY(bpm)) }
        line.paths = pieces(live.series("heart", from, drawnSecond, 260), place)
        templateLine.paths = withTemplate ? dashes(templateTraining.series("heart", from, drawnSecond, 260), place) : []
    }
    // Dashes that belong to the time and move along with it. Those of a ShapePath begin anew at the left end each second
    function dashes(points, place) {
        var length = Math.max(1, Math.ceil(4 / drawnScale)), all = [] // seconds
        for (var i = 1; i < points.length; i++) {
            var a = points[i - 1], b = points[i], last = null
            if (isNaN(a.y) || isNaN(b.y)) continue
            for (var start = a.x; start < b.x; start = end) {
                var number = Math.floor(start / length), end = Math.min(b.x, (number + 1) * length)
                if (number % 2 !== 0) continue
                var at = function (second) { return place(second, a.y + (b.y - a.y) * (second - a.x) / (b.x - a.x)) }
                all.push([at(start), at(end)])
            }
        }
        return all
    }
    Connections {
        target: view.templateTraining
        function onChanged() { Later.run(view, "draw") }
    }
    Connections {
        target: view.live
        function onSecondsChanged() { view.draw() }
        function onZoneLimitsChanged() { view.draw() }
    }
    onTimeWindowChanged: draw()
    onNowXChanged: Later.run(view, "draw")
    onPastXChanged: Later.run(view, "draw")
    onFloorHeightChanged: Later.run(view, "draw")

    // ---- Picture
    Rectangle { anchors.fill: parent; color: "#ffffff" }

    Item {
        id: ladder
        objectName: "ladder"
        width: view.ladderWidth
        height: view.ladderHeight

        // Seconds in the zones 1 to 5, and the length of the longest bar
        property var times: [0, 0, 0, 0, 0]
        readonly property real longest: Math.max(60, Math.max.apply(null, times))
        function count() { times = [1, 2, 3, 4, 5].map(function (zone) { return view.live ? view.live.zoneSeconds(zone) : 0 }) }
        Component.onCompleted: count()
        Connections {
            target: view.live
            function onSecondsChanged() { ladder.count() }
        }

        Repeater {
            model: 5
            Rectangle {
                id: floor
                readonly property int zone: index + 1
                readonly property bool current: zone === view.zone
                objectName: "floor" + zone
                y: zone === 5 ? 0 : view.floorY(zone) + 2
                width: parent.width
                height: (zone === 1 ? view.ladderHeight : view.floorY(zone - 1)) - y
                color: view.floorColor(zone)
                Rectangle {
                    objectName: "bar" + floor.zone
                    width: parent.width / 2 * ladder.times[index] / ladder.longest
                    height: parent.height
                    color: Style.mix(view.palette[floor.zone], "#000000", floor.current ? 0.16 : 0.05)
                }
            }
        }
        Item {
            id: past
            objectName: "past"
            x: view.pastX
            width: view.nowX - x
            height: parent.height
            clip: true
            Item {
                id: curve
                readonly property real overlap: 40 // left of the clip, comes in while the picture glides
                x: -overlap
                width: past.width + overlap
                height: parent.height
                transform: [
                    Scale { origin.x: curve.width; xScale: view.scaleAt(view.shownSeconds) / view.drawnScale },
                    Translate { x: (view.drawnSecond - view.shownSeconds) * view.scaleAt(view.shownSeconds) }
                ]
                layer.enabled: true
                layer.samples: 4
                Shape {
                    anchors.fill: parent
                    ShapePath {
                        fillColor: "transparent"
                        strokeColor: view.ink
                        strokeWidth: view.drawnScale * 1800 > curve.width ? 3 : 1.5 // over half an hour the waves are close
                        joinStyle: ShapePath.RoundJoin
                        capStyle: ShapePath.RoundCap
                        PathMultiline { id: line }
                    }
                    ShapePath { // the template
                        fillColor: "transparent"
                        strokeColor: view.ink
                        strokeWidth: 1.7
                        capStyle: ShapePath.FlatCap
                        PathMultiline { id: templateLine }
                    }
                }
            }
        }
        Item {
            objectName: "ladderTexts"
            x: view.marginLeft
            width: view.textWidth
            height: parent.height
            Repeater {
                model: 5
                Column {
                    readonly property int zone: index + 1
                    readonly property real middle: ((zone === 5 ? view.ladderTop : view.floorY(zone))
                                                    + (zone === 1 ? view.ladderHeight - (view.landscape ? view.marginBottom : 0) : view.floorY(zone - 1))) / 2
                    y: middle - height / 2
                    scale: Math.min(1, (view.floorHeight - 2) / height)
                    transformOrigin: Item.Left
                    width: parent.width
                    Text {
                        objectName: "floorName" + parent.zone
                        text: view.live ? view.live.nameOfZone(parent.zone) : ""
                        color: view.ink
                        font { family: Style.boldFont; bold: true; pixelSize: 17 }
                    }
                    Text {
                        objectName: "floorTime" + parent.zone
                        readonly property QtObject metric: view.live ? view.live.metric("zoneTime" + parent.zone) : null
                        width: parent.width
                        height: 28
                        verticalAlignment: Text.AlignVCenter
                        text: metric ? metric.text : "–"
                        color: view.ink
                        fontSizeMode: Text.HorizontalFit
                        minimumPixelSize: 8
                        font { family: Style.numberFont; pixelSize: 27 }
                    }
                    Text {
                        objectName: "floorLimits" + parent.zone
                        text: parent.zone === 1 ? "bis " + (view.limits[1] - 1)
                            : parent.zone === 5 ? "ab " + view.limits[4]
                            : view.limits[parent.zone - 1] + "–" + (view.limits[parent.zone] - 1)
                        color: view.ink
                        font { family: Style.textFont; pixelSize: 15 }
                    }
                }
            }
        }

        PulseGlow {
            x: mark.x; y: mark.y; width: mark.width; height: mark.height
            radius: mark.radius
            live: view.live; beat: heartBeat.beat; still: view.reducedMotion
        }
        Rectangle { // from the exact height of the pulse to its mark, that stays inside the ladder
            objectName: "pointerLine"
            visible: view.beating
            x: view.nowX
            y: pointerDot.y + (pointerDot.height - height) / 2
            width: mark.x + mark.radius - x // ends under the round side of the mark
            height: 3
            color: view.ink
        }
        Rectangle {
            id: pointerDot
            objectName: "pointerDot"
            visible: view.beating
            width: 14; height: 14; radius: 7
            x: view.nowX - 7
            y: view.heartY(view.shownHeart) - 7
            color: "#000000"
        }
        Rectangle { // the pulse now
            id: mark
            objectName: "mark"
            readonly property real digits: view.landscape ? 54 : 46
            width: digits * 2.1 + 66; height: 78; radius: height / 2
            x: parent.width - width - 10
            y: Math.max(view.ladderTop + 3, Math.min(view.ladderHeight - height - 3, view.heartY(view.shownHeart) - height / 2))
            color: view.ink

            HeartBeat {
                id: heartBeat
                objectName: "heartBeat"
                heart: view.beating ? view.heart.value : 0
                active: !view.reducedMotion
            }
            HeartShape {
                objectName: "heartShape"
                visible: view.beating
                width: 30
                x: 16
                anchors.verticalCenter: parent.verticalCenter
                scale: 1 + 0.23 * heartBeat.beat
                color: view.palette[view.zone]
            }
            Text {
                id: pulse
                objectName: "pulse"
                x: 52
                y: 5
                height: parent.digits
                verticalAlignment: Text.AlignVCenter
                text: view.heart ? view.heart.text : "–"
                color: "#ffffff"
                font { family: Style.numberFont; pixelSize: parent.digits }
            }
            Text {
                objectName: "zoneName"
                x: 52
                y: 54
                text: view.beating ? view.live.zoneName : "kein Puls"
                color: view.palette[view.zone]
                font { family: Style.boldFont; bold: true; pixelSize: 15 }
            }
        }
    }

    // ---- Display fields: beside the ladder below the buttons, or below the ladder
    readonly property var places: {
        if (landscape) {
            var x = ladderWidth + 20, all = width - marginRight - x, half = (all - 16) / 2, y = controlsRoom + 4
            // Three rows of 84, 50 and 50, each with a name of 24. Below a status bar the digits get smaller
            var rows = height - marginBottom - y, scale = Math.min(1, (rows - 72) / 184), gap = (rows - 72 - 184 * scale) / 2
            var second = y + 84 * scale + 24 + gap, third = second + 50 * scale + 24 + gap
            return [{ x: x, y: y, w: all, size: 84 * scale },
                    { x: x, y: second, w: half, size: 50 * scale }, { x: x + half + 16, y: second, w: half, size: 50 * scale },
                    { x: x, y: third, w: all, size: 50 * scale },
                    { x: x, y: marginTop, w: width - controlsWidth - 12 - x, size: 44 }]
        }
        var room = width - marginLeft - marginRight, two = (room - 16) / 2, three = (room - 24) / 3
        var top = ladderHeight + 14, low = top + (height - marginBottom - top) * 0.55
        var big = Math.min(84, low - top - 34) // the time also needs room for the chosen duration and its bar
        return [{ x: marginLeft, y: top, w: two, size: big },
                { x: marginLeft, y: low, w: three, size: 54 }, { x: marginLeft + three + 12, y: low, w: three, size: 54 },
                { x: marginLeft + 2 * (three + 12), y: low, w: three, size: 54 },
                { x: marginLeft + two + 16, y: top, w: two, size: big }]
    }
    Repeater {
        model: ["power", "cadence", "resistance", "efficiency", "elapsed"]
        MetricField {
            objectName: index < 4 ? "field" + index : "fieldTime"
            host: view; name: index < 4 ? "value" + (index + 1) : "time"; standard: index < 4 ? modelData : view.timeMetric
            standardText: [view.powerText, "", "", view.efficiencyText, view.timeText][index]
            x: view.places[index].x
            y: view.places[index].y
            width: view.places[index].w
            size: view.places[index].size
            labelSize: 17
            ink: view.ink
            labelInk: view.dimInk
        }
    }
}
