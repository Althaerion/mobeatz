import QtQuick 2.15
import QtQuick.Shapes 1.15
import "."

// Gebirge: every earlier training is a ridge of its power, the older the farther away. In front the training of today
// grows, its color is the heart rate zone. The ridges behind are drawn once, the front one once per second
LiveView {
    id: view
    objectName: "mountainsView"
    gliding: false

    // Without a pulse, then the zones 1 to 5
    readonly property var palette: ["#a8a297", "#4fa8c9", "#57b56a", "#e0b92e", "#ea7430", "#dd3448"]
    readonly property color ground: "#efece6"
    topColor: ground
    readonly property color ink: "#191919"
    readonly property color dimInk: "#55514a"
    extraInk: ink
    extraDimInk: dimInk

    readonly property QtObject heart: live ? live.metric("heart") : null
    readonly property bool beating: heart !== null && heart.available
    property color zoneColor: Style.zoneColor(palette, live ? live.zone : 0, heart ? heart.value : 0,
                                              live ? live.zoneLimits : [0, 0, 0, 0, 0, 1])
    Behavior on zoneColor { enabled: view.animated; ColorAnimation { duration: 800 } }

    // ---- The trainings behind: the oldest first, at last the template
    readonly property QtObject earlier: live ? live.earlier : null
    Component.onCompleted: { if (earlier) earlier.open(); gather() }
    property var rows: [] // points (second, watts) of each
    property real longest: 0 // seconds
    property real highest: 0 // watts
    property int countBehind: 0 // without the template
    function gather() {
        if (!live) return
        var all = [], seconds = 0, watts = 0
        var courses = earlier.courses
        for (var i = 0; i < courses.length; i++) {
            var course = courses[i]
            if (withTemplate && course.id === templateTraining.id) continue // is the last one
            var points = []
            for (var k = 0; k < course.power.length; k++) {
                points.push(Qt.point(Math.min(course.seconds - 1, k * course.step), course.power[k]))
                if (course.power[k] > watts) watts = course.power[k]
            }
            all.push(points)
            seconds = Math.max(seconds, course.seconds)
        }
        countBehind = all.length
        if (withTemplate) {
            all.push(templateTraining.series("power", 0, templateTraining.seconds, 200))
            seconds = Math.max(seconds, templateTraining.seconds)
            watts = Math.max(watts, templateTraining.highest("power"))
        }
        rows = all
        longest = seconds
        highest = watts
        draw()
    }
    Connections {
        target: view.earlier
        function onChanged() { view.gather() }
    }
    Connections {
        target: view.templateTraining
        function onChanged() { Later.run(view, "gather") }
    }
    Connections {
        target: view.live
        function onSecondsChanged() { view.moving = true; view.draw(); view.moving = false }
        function onZoneLimitsChanged() { view.draw() }
    }

    // ---- Space
    readonly property real areaTop: caption.y + caption.height + (landscape ? 6 : 12)
    readonly property real areaBottom: landscape ? height - Math.max(marginBottom, 16) : time.y - 16
    readonly property real area: Math.max(1, areaBottom - areaTop)
    // With few trainings the ridges are higher and closer to the front, so that they fill the picture as well
    // Those still being read already have their place
    readonly property int behind: Math.max(rows.length, earlier && earlier.loading ? earlier.count : 0)
    readonly property real depth: behind / (behind + 3)
    readonly property real spread: 0.77 * area
    // place: 0 far away to 1 in front
    function placeOf(index) { return 1 - depth * (rows.length - index) / Math.max(1, behind) }
    function baseOf(place) { return areaBottom - spread * (1 - Math.pow(place, 1.25)) }
    function sizeOf(place) { return 0.42 + 0.58 * place }
    readonly property real amplitude: {
        var far = 1 - depth
        return Math.min(0.8 * area, (area - (areaBottom - baseOf(far))) / sizeOf(far)) // the farthest one still fits
    }
    function widthOf(place) { return width * (0.5 + 0.44 * place) }

    // ---- Scales, the same for all: seconds to the right end and watts to the top. The time grows in steps of 5
    // minutes, because every step draws all ridges again
    readonly property real timeScale: {
        var known = longest > 0 ? Math.max(600, longest) : 1800, now = live ? live.seconds : 0
        return now <= known ? known : Math.ceil(now / 300) * 300
    }
    property real todaysHighest: 0
    readonly property real powerScale: Math.max(150, highest, todaysHighest)
    function xOf(place, second) { return width / 2 + widthOf(place) * (second / timeScale - 0.5) }
    function yOf(place, watts) { return baseOf(place) - Math.max(0, watts) / powerScale * amplitude * sizeOf(place) }

    onTimeScaleChanged: Later.run(view, "draw")
    onPowerScaleChanged: Later.run(view, "draw")
    onAmplitudeChanged: Later.run(view, "draw")
    onWidthChanged: Later.run(view, "draw")
    onAreaBottomChanged: Later.run(view, "draw")

    // ---- Today: one list of closed shapes per zone. Without a power there is a gap
    property bool moving: false // a new second, not a new size of the view
    property point tip: Qt.point(xOf(1, 0), areaBottom)
    function draw() {
        if (!live || width <= 0) return
        var power = live.series("power", 0, live.seconds, 260)
        var pulse = live.series("heart", 0, live.seconds, 260)
        var most = 0, shapes = [[], [], [], [], [], []], top = [], zone = 0, end = null, i
        for (i = 0; i < power.length; i++) if (power[i].y > most) most = power[i].y
        todaysHighest = most
        function finish() {
            if (top.length > 1)
                shapes[zone].push([Qt.point(top[0].x, areaBottom)].concat(top, [Qt.point(top[top.length - 1].x, areaBottom), Qt.point(top[0].x, areaBottom)]))
            top = []
        }
        for (i = 0; i < power.length; i++) {
            if (isNaN(power[i].y)) { finish(); continue }
            end = Qt.point(xOf(1, power[i].x), yOf(1, power[i].y))
            top.push(end)
            var next = i < pulse.length ? live.zoneOf(pulse[i].y) : 0
            if (next !== zone) { // neighbors share this point
                finish()
                zone = next
                top.push(end)
            }
        }
        finish()
        for (var z = 0; z < 6; z++) today.itemAt(z).paths = shapes[z]
        tip = Qt.point(xOf(1, live.seconds), end !== null && power.length > 0 && !isNaN(power[power.length - 1].y) ? end.y : areaBottom)
    }

    // ---- Picture
    Rectangle { anchors.fill: parent; color: view.ground }

    Item {
        objectName: "ridges"
        anchors.fill: parent
        layer.enabled: true
        layer.samples: 4
        Repeater {
            model: view.rows
            Shape {
                id: ridge
                objectName: "ridge" + index
                readonly property real place: view.placeOf(index)
                readonly property bool template: view.withTemplate && index === view.rows.length - 1
                readonly property var lines: view.pieces(modelData, function (second, watts) {
                    return Qt.point(view.xOf(ridge.place, second), view.yOf(ridge.place, watts))
                })
                anchors.fill: parent
                ShapePath { // hides what is behind it
                    fillColor: view.ground
                    strokeWidth: -1
                    PathMultiline {
                        paths: ridge.lines.map(function (line) {
                            var bottom = view.baseOf(ridge.place) + 2, left = Qt.point(line[0].x, bottom)
                            return [left].concat(line, [Qt.point(line[line.length - 1].x, bottom), left])
                        })
                    }
                }
                ShapePath {
                    fillColor: "transparent"
                    strokeColor: ridge.template ? view.ink : Style.mix("#c9c4ba", view.ink, 0.15 + 0.6 * ridge.place)
                    strokeWidth: ridge.template ? 2.2 : 1.4
                    joinStyle: ShapePath.RoundJoin
                    PathMultiline { paths: ridge.lines }
                }
            }
        }
    }
    Rectangle { // the ground of today, also ahead
        x: view.xOf(1, 0)
        y: view.areaBottom
        width: view.widthOf(1)
        height: 1.5
        color: "#66191919"
    }
    Item {
        objectName: "today"
        anchors.fill: parent
        layer.enabled: true
        layer.samples: 4
        Repeater {
            id: today
            model: 6
            Shape {
                property alias paths: lines.paths
                anchors.fill: parent
                ShapePath {
                    fillColor: view.palette[index]
                    strokeWidth: -1
                    PathMultiline { id: lines }
                }
            }
        }
    }

    PulseGlow {
        x: mark.x; y: mark.y; width: mark.width; height: mark.height
        radius: mark.radius
        reach: 20
        live: view.live; beat: heartBeat.beat; still: view.reducedMotion
    }
    Rectangle { // the pulse now, its heart on the tip of the ridge
        id: mark
        objectName: "mark"
        readonly property bool toLeft: view.tip.x + width > view.width - 24 // no room for the text on the right
        // Below the buttons, if it comes that far to the right
        readonly property real highestY: view.landscape && view.tip.x + width > view.width - 200 ? Math.max(view.areaTop, view.controlsRoom + 38) : view.areaTop
        x: toLeft ? Math.min(view.tip.x + 19, view.width - 4) - width : view.tip.x - 19
        y: Math.max(highestY, view.tip.y - height - 6)
        width: 38 + zoneText.width
        height: 34
        radius: 10
        color: Qt.rgba(view.ground.r, view.ground.g, view.ground.b, 0.88)
        Behavior on y { enabled: view.animated && view.moving; NumberAnimation { duration: view.tick } }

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
            x: mark.toLeft ? mark.width - width - 4 : 4
            anchors.verticalCenter: parent.verticalCenter
            scale: 1 + 0.23 * heartBeat.beat
            color: view.zoneColor
        }
        Text {
            id: zoneText
            objectName: "zoneName"
            x: mark.toLeft ? 0 : 38
            leftPadding: 5; rightPadding: 7
            anchors.verticalCenter: parent.verticalCenter
            text: view.beating ? view.live.zoneName : "kein Puls"
            color: view.ink
            font { family: Style.boldFont; bold: true; pixelSize: 17 }
        }
    }

    Text {
        id: caption
        objectName: "caption"
        x: view.marginLeft
        y: view.landscape ? view.marginTop + 88 : view.fieldsY + 2 * view.rowHeight + 4
        text: {
            var template = view.withTemplate ? "die Vorlage" : ""
            var count = view.countBehind
            if (view.earlier && view.earlier.loading)
                return "Frühere Trainings werden geladen"
            if (count === 0)
                return template !== "" ? "Dahinter: " + template : "Deine nächsten Trainings stehen dann dahinter"
            var trainings = count === 1 ? "dein letztes Training" : "deine letzten " + count + " Trainings"
            return "Dahinter: " + (template !== "" ? template + " und " : "") + trainings
        }
        color: view.dimInk
        font { family: Style.textFont; pixelSize: 15 }
    }

    // ---- Display fields: one row left of the buttons, or below them
    readonly property real fieldsY: controlsRoom - 30 + 108
    readonly property real rowHeight: Math.max(62, Math.min(74, height * 0.078)) // so that the digits stay at 36
    readonly property real rowRoom: width - controlsWidth - 12 - marginLeft - 5 * 14
    readonly property real timeWidth: Math.max(rowRoom / 6, inPlan ? 114 : 0) // with a plan room for its targets
    readonly property real sixth: (rowRoom - timeWidth) / 5
    Repeater {
        model: ["heart", "power", "cadence", "resistance", "efficiency"]
        MetricField {
            objectName: "field" + index
            readonly property real half: (view.width - view.marginLeft - view.marginRight - 16) / 2
            host: view; name: "value" + index; standard: modelData
            standardText: modelData === "power" ? view.powerText : modelData === "efficiency" ? view.efficiencyText : ""
            x: view.marginLeft + (view.landscape ? index * (view.sixth + 14) : index === 0 ? 0 : (index - 1) % 2 * (half + 16))
            // Portrait: beside the first one only the badge
            y: view.landscape ? view.marginTop : index === 0 ? view.controlsRoom - 30
                                                             : view.fieldsY + Math.floor((index - 1) / 2) * view.rowHeight
            width: view.landscape ? view.sixth : index === 0 ? view.width - x - 190 : half
            size: view.landscape ? 60 : index === 0 ? 84 : view.rowHeight - 26
            labelSize: view.landscape ? 15 : 16
            // The pulse has the color of its zone, darker for the contrast. Its name stands at the heart
            ink: metricId === "heart" && view.beating ? Style.mix(view.zoneColor, "#000000", 0.35) : view.ink
            labelInk: view.dimInk
        }
    }
    MetricField {
        id: time
        objectName: "fieldTime"
        host: view; name: "time"; standard: view.timeMetric; standardText: view.timeText
        x: view.landscape ? view.marginLeft + 5 * (view.sixth + 14) : view.marginLeft
        y: view.landscape ? view.marginTop : view.height - view.marginBottom - 70
        width: view.landscape ? view.timeWidth : view.width - view.marginLeft - view.marginRight
        size: view.landscape ? 60 : 50
        labelSize: view.landscape ? 15 : 16
        ink: view.ink
        labelInk: view.dimInk
    }
}
