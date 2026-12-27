import QtQuick 2.15
import QtQuick.Shapes 1.15
import "."

// Landschaft: the power is a mountain, the pulse the sun, the resistance steps in the foreground. The color of
// the sky is the heart rate zone. Curves are drawn once per new value and glide by as a finished picture
LiveView {
    id: view
    objectName: "landscapeView"

    // Without a pulse, then the zones 1 to 5
    readonly property var skyTop: ["#b4c3c9", "#9fd0cf", "#7cc3a8", "#f3b25e", "#ea6f4c", "#b32650"]
    readonly property var skyLow: ["#ebe7dc", "#f3e6c0", "#f8e29a", "#fbe3a1", "#fbbf73", "#f58a5b"]
    readonly property var mountains: ["#46565e", "#1f4f57", "#1d5548", "#6b3b2a", "#5b1f2e", "#33102c"]

    readonly property QtObject power: live ? live.metric("power") : null
    readonly property QtObject heart: live ? live.metric("heart") : null
    // Move along with the ends of the curves
    property real shownPower: power && power.available ? power.value : 0
    property real shownHeart: heart && heart.available ? heart.value : 0
    Behavior on shownPower { enabled: view.animated; NumberAnimation { duration: view.tick } }
    Behavior on shownHeart { enabled: view.animated; NumberAnimation { duration: view.tick } }
    readonly property var limits: live ? live.zoneLimits : [0, 0, 0, 0, 0, 1]

    function pick(palette) { return Style.zoneColor(palette, live ? live.zone : 0, heart ? heart.value : 0, limits) }
    topColor: pick(skyTop)
    property color lowColor: pick(skyLow)
    property color mountainColor: pick(mountains)
    Behavior on topColor { enabled: view.animated; ColorAnimation { duration: 800 } }
    Behavior on lowColor { enabled: view.animated; ColorAnimation { duration: 800 } }
    Behavior on mountainColor { enabled: view.animated; ColorAnimation { duration: 800 } }
    readonly property color groundColor: Style.mix(mountainColor, "#000000", 0.45)

    extraGround: groundColor

    // ---- Layout: sky, sun and mountain above the ground, display fields on the ground
    readonly property real nowX: landscape ? Math.min(width * 0.68, width - controlsWidth - haloRadius - 6) : width * 0.68
    readonly property real fieldSize: landscape ? Math.min(48, height * 0.11) : 36
    readonly property real groundHeight: fieldSize + 18 + marginBottom + 10
    readonly property real groundY: height - groundHeight
    readonly property real sunRadius: landscape ? height * 0.165 : Math.min(width * 0.15, height * 0.12)
    readonly property real haloRadius: sunRadius * 1.22
    readonly property real sunHigh: haloRadius + marginTop + (landscape ? 0 : controlsRoom)
    readonly property real sunLow: Math.max(sunHigh, landscape ? height * 0.52 : height * 0.5)

    readonly property real highestPower: 300
    readonly property real highestResistance: 20
    property real powerScale: highestPower
    property real resistanceScale: highestResistance

    function heartY(bpm) {
        var from = limits[0] - 15
        return sunLow + (sunHigh - sunLow) * Math.max(0, Math.min(1, (bpm - from) / (limits[5] - from)))
    }
    // Portrait: the panel of the plan lies across the whole width, the ridges stay below it
    readonly property real powerRoom: Math.min(height * 0.34, landscape || !planPanel.visible ? height
                                               : groundY - planPanel.y - planPanel.height - 10)
    function powerY(watts) { return groundY - Math.max(0, watts) / powerScale * powerRoom }
    // Landscape: the coming sections stay below the panel
    readonly property real stepRoom: Math.max(12, Math.min(height * 0.13, landscape && planPanel.visible
                                                           ? groundY - planPanel.y - planPanel.height - 4 : height))
    function stepY(level) { return groundY - Math.max(0, level) / resistanceScale * stepRoom }

    // ---- Curves
    // Horizontal scale in pixels per second: the time window lies left of the sun
    function scaleAt(second) { return nowX / (timeWindow > 0 ? timeWindow : Math.max(60, second)) }
    property int drawnSecond: 0
    property real drawnScale: 1

    // Pieces of a course between gaps, in coordinates of the picture. source: live or its template
    function course(source, metric, until, y) {
        var from = timeWindow > 0 ? drawnSecond - timeWindow - 15 : 0
        return pieces(source.series(metric, from, until, 260), function (second, value) {
            return Qt.point(curves.overlap + nowX + (second - drawnSecond) * drawnScale, y(value))
        })
    }
    function closed(piece) {
        var bottom = height + 2
        return [Qt.point(piece[0].x, bottom)].concat(piece, [Qt.point(piece[piece.length - 1].x, bottom),
                                                             Qt.point(piece[0].x, bottom)])
    }
    // One block per level with a small gap to the next
    function blocks(piece) {
        // A condensed point across a change has a level in between that never existed
        piece = piece.map(function (point, i) {
            var between = i > 0 && i < piece.length - 1 && point.y !== piece[i - 1].y && point.y !== piece[i + 1].y
            return Qt.point(point.x, between ? piece[i + 1].y : point.y)
        })
        var all = [], start = 0
        for (var i = 1; i <= piece.length; i++) {
            if (i < piece.length && piece[i].y === piece[start].y) continue
            var x1 = piece[start].x, x2 = i < piece.length ? piece[i].x - 2 : piece[i - 1].x, y = piece[start].y
            if (x2 > x1 && y < groundY)
                all.push([Qt.point(x1, groundY + 2), Qt.point(x1, y), Qt.point(x2, y), Qt.point(x2, groundY + 2), Qt.point(x1, groundY + 2)])
            start = i
        }
        return all
    }

    function draw() {
        if (!live || width <= 0 || height <= 0) return
        powerScale = Math.max(highestPower, live.highest("power"), withTemplate ? templateTraining.highest("power") : 0)
        resistanceScale = Math.max(highestResistance, live.highest("resistance"))
        drawnSecond = live.seconds
        drawnScale = scaleAt(drawnSecond)
        ridge.paths = course(live, "power", drawnSecond, powerY).map(closed)
        var steps = []
        course(live, "resistance", drawnSecond, function (level) { return stepY(Math.round(level)) })
            .forEach(function (piece) { steps = steps.concat(blocks(piece)) })
        stairs.paths = steps
        pulse.paths = course(live, "heart", drawnSecond, heartY)
        // The template is known beyond now, up to the right edge and a little more that comes in while the picture glides
        var template = withTemplate ? course(templateTraining, "power", drawnSecond + (width - nowX) / drawnScale + 15, powerY) : []
        templateRidge.paths = template.map(closed)
        templatePath.paths = template
    }
    Connections {
        target: view.live
        function onSecondsChanged() { view.draw() }
        function onZoneLimitsChanged() { view.draw() }
    }
    Connections {
        target: view.templateTraining
        function onChanged() { Later.run(view, "draw") }
    }
    onNowXChanged: Later.run(view, "draw")
    onPowerRoomChanged: Later.run(view, "draw")
    onStepRoomChanged: Later.run(view, "draw")
    onTimeWindowChanged: Later.run(view, "draw") // it is first read in bindings that need what draw() sets
    onWidthChanged: Later.run(view, "draw")
    onHeightChanged: Later.run(view, "draw")

    // ---- Picture
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0; color: view.topColor }
            GradientStop { position: 1; color: view.lowColor }
        }
    }

    // Around a picture of the template. Its past lies under the own ridge or over it. What comes is only shown without
    // a plan, whose sections are there
    component TemplateArea: Item {
        default property alias shapes: picture.data
        readonly property real room: view.powerRoom + 2 // half the line at the highest power
        readonly property bool ahead: view.live === null || !view.live.plan.active
        visible: view.withTemplate
        y: view.groundY - room
        width: ahead ? view.width : view.nowX
        height: room
        clip: true
        Item {
            id: picture
            x: -curves.overlap
            y: -parent.y
            width: view.width + curves.overlap
            height: view.height
            transform: [
                Scale { origin.x: curves.width; xScale: view.scaleAt(view.shownSeconds) / view.drawnScale },
                Translate { x: (view.drawnSecond - view.shownSeconds) * view.scaleAt(view.shownSeconds) }
            ]
        }
    }
    TemplateArea {
        objectName: "templateArea"
        Shape {
            anchors.fill: parent
            ShapePath {
                fillColor: Style.mix("#f3e6c0", view.mountainColor, 0.38)
                strokeWidth: -1
                PathMultiline { id: templateRidge }
            }
        }
    }

    Item { // the past ends at the sun
        width: view.nowX
        height: parent.height
        clip: true

        Item {
            id: curves
            objectName: "curves"
            readonly property real overlap: 40 // left of the screen, comes in while the picture glides
            // Landscape: the pulse fades out behind the big number
            readonly property real fadeEnd: view.landscape ? (overlap + mainField.x + mainField.numberWidth + 60) / width : 0
            x: -overlap
            width: view.nowX + overlap
            height: parent.height
            transform: [
                Scale {
                    origin.x: curves.width
                    xScale: view.scaleAt(view.shownSeconds) / view.drawnScale
                },
                Translate { x: (view.drawnSecond - view.shownSeconds) * view.scaleAt(view.shownSeconds) }
            ]
            layer.enabled: true
            layer.samples: 4

            Shape {
                anchors.fill: parent
                ShapePath {
                    fillColor: view.mountainColor
                    strokeWidth: -1
                    PathMultiline { id: ridge }
                }
                ShapePath {
                    fillColor: view.groundColor
                    strokeWidth: -1
                    PathMultiline { id: stairs }
                }
            }
            Shape {
                anchors.fill: parent
                layer.enabled: true
                layer.samples: 4
                layer.effect: ShaderEffect {
                    property real fadeEnd: curves.fadeEnd
                    fragmentShader: "
                        varying highp vec2 qt_TexCoord0;
                        uniform sampler2D source;
                        uniform lowp float qt_Opacity;
                        uniform highp float fadeEnd;
                        void main() {
                            gl_FragColor = texture2D(source, qt_TexCoord0) * qt_Opacity
                                * mix(0.2, 1.0, smoothstep(fadeEnd * 0.8, fadeEnd + 0.001, qt_TexCoord0.x));
                        }"
                }
                ShapePath {
                    fillColor: "transparent"
                    strokeColor: "#fffbe9"
                    strokeWidth: 4
                    joinStyle: ShapePath.RoundJoin
                    capStyle: ShapePath.RoundCap
                    PathMultiline { id: pulse }
                }
            }
        }
    }

    TemplateArea { // the line is over the own ridge, a weaker template would be hidden behind it
        Shape {
            objectName: "templateLine"
            anchors.fill: parent
            layer.enabled: true
            layer.samples: 4
            ShapePath {
                fillColor: "transparent"
                strokeColor: "#fffbe9"
                strokeWidth: 1.7
                joinStyle: ShapePath.RoundJoin
                PathMultiline { id: templatePath }
            }
        }
    }

    // The coming sections of the plan, right of the sun up to the edge, on the time scale of the curves. Levels and
    // watts have the height of the scales on the left, the other targets a height in their own range
    Item {
        id: coming
        objectName: "comingSections"
        readonly property QtObject plan: view.live ? view.live.plan : null
        readonly property var sections: plan && plan.active ? plan.sections : []
        readonly property int current: plan ? plan.index : 0
        // The second of the training at which the current section ends
        readonly property real ends: view.live && plan ? view.live.seconds + plan.remaining : 0
        readonly property real highest: view.stepRoom
        visible: sections.length > 0
        x: view.nowX
        y: view.groundY - highest
        width: view.width - x
        height: highest
        clip: true

        function sectionHeight(section) {
            var part = section.kind === "resistance" ? section.value / view.resistanceScale
                     : section.kind === "power" ? section.value / view.powerScale
                     : section.kind === "zone" ? section.value / 5 : section.value / 120
            return highest * Math.max(0.12, Math.min(1, part))
        }
        // Seconds from the end of the current section to the start of this one
        function offset(i) {
            var sum = 0
            for (var k = current + 1; k < i; k++) sum += sections[k].seconds
            return sum
        }

        Repeater {
            // More than twenty would not fit in any time window
            model: Math.max(0, Math.min(20, coming.sections.length - coming.current))
            Rectangle {
                readonly property int number: coming.current + index
                readonly property var section: coming.sections[number]
                readonly property real scale1: view.scaleAt(view.shownSeconds)
                readonly property real start: index === 0 ? 0 : (coming.ends + coming.offset(number) - view.shownSeconds) * scale1
                readonly property real end: ((index === 0 ? coming.ends : coming.ends + coming.offset(number) + section.seconds)
                                             - view.shownSeconds) * scale1
                x: start
                width: Math.max(0, end - start - 2)
                height: coming.sectionHeight(section)
                y: coming.height - height
                color: view.groundColor
                opacity: index === 0 ? 0.75 : 0.5
            }
        }
    }

    Rectangle { // ground
        y: view.groundY
        width: parent.width
        height: view.groundHeight
        color: view.groundColor
    }

    Rectangle { // the power now, on the ridge
        width: 12; height: 12; radius: 6
        visible: view.power !== null && view.power.available
        x: view.nowX - 6
        y: view.powerY(view.shownPower) - 6
    }

    Item {
        id: sun
        objectName: "sun"
        readonly property bool shining: view.heart !== null && view.heart.available
        width: 2 * view.haloRadius; height: width
        x: view.nowX - view.haloRadius
        y: view.heartY(view.shownHeart) - view.haloRadius

        HeartBeat {
            id: heartBeat
            objectName: "heartBeat"
            heart: sun.shining ? view.heart.value : 0
            active: !view.reducedMotion
        }
        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: "#30ffffff"
        }
        PulseGlow {
            anchors.centerIn: parent
            width: 2 * view.sunRadius; height: width
            reach: view.sunRadius * 0.42
            live: view.live; beat: heartBeat.beat; still: view.reducedMotion
        }
        Rectangle {
            anchors.centerIn: parent
            width: 2 * view.sunRadius; height: width; radius: width / 2
            color: "#fffbe9"
            opacity: sun.shining ? 1 : 0.6
            scale: 1 + 0.05 * heartBeat.beat
        }
        HeartShape {
            visible: sun.shining
            width: view.sunRadius * 0.5
            x: parent.width / 2 - width / 2
            y: parent.height / 2 - view.sunRadius * 0.62 - height / 2
            scale: 1 + 0.25 * heartBeat.beat
            color: "#b3263f"
        }
        Text {
            id: pulseText
            objectName: "sunPulse"
            anchors.centerIn: parent
            anchors.verticalCenterOffset: view.sunRadius * 0.03
            text: view.heart ? view.heart.text : "–"
            color: "#2a1020"
            font { family: Style.numberFont; pixelSize: view.sunRadius * 0.74 }
        }
        Text {
            objectName: "zoneName"
            anchors.horizontalCenter: parent.horizontalCenter
            y: parent.height / 2 + view.sunRadius * 0.4
            text: sun.shining ? view.live.zoneName : "kein Puls"
            color: "#2a1020"
            font { family: Style.boldFont; bold: true; pixelSize: Math.max(13, view.sunRadius * 0.22) }
        }
    }

    PlanPanel {
        id: planPanel
        plan: view.live ? view.live.plan : null
        wide: !view.landscape
        x: view.landscape ? sun.x + sun.width + 10 : view.marginLeft
        y: view.landscape ? view.controlsRoom + 10 : view.sunLow + view.haloRadius + 8
        width: view.width - view.marginRight - x
    }

    // ---- Display fields
    MetricField {
        id: time
        objectName: "fieldTime"
        host: view; name: "time"; standard: "elapsed"
        x: view.marginLeft
        y: view.marginTop
        width: view.landscape ? 180 : Math.max(60, view.width - x - view.controlsWidth - 8)
        size: 34
        standardLabel: false
        ink: Style.inkOn(view.topColor)
    }
    MetricField {
        id: mainField
        objectName: "fieldMain"
        host: view; name: "main"; standard: "power"; standardText: view.powerText
        x: view.marginLeft
        y: view.landscape ? time.y + time.height + 6 : view.marginTop + view.controlsRoom + 8
        size: view.landscape ? Math.min(110, view.height * 0.24) : view.width * 0.22
        width: sun.x - x - 12
        labelSize: 18
        ink: Style.inkOn(Style.mix(view.topColor, view.lowColor, view.landscape ? 0.3 : 0.2))
    }
    Repeater {
        model: ["cadence", "resistance", "efficiency"]
        MetricField {
            objectName: "field" + index
            host: view; name: "bottom" + (index + 1); standard: modelData
            standardText: modelData === "efficiency" ? view.efficiencyText : ""
            readonly property real space: (view.width - view.marginLeft - view.marginRight) / 3
            x: view.marginLeft + index * space
            y: view.groundY + 8
            width: space - 14
            size: view.fieldSize
            labelSize: 15
        }
    }
}
