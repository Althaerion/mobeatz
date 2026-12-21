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
    property color topColor: pick(skyTop)
    property color lowColor: pick(skyLow)
    property color mountainColor: pick(mountains)
    Behavior on topColor { enabled: view.animated; ColorAnimation { duration: 800 } }
    Behavior on lowColor { enabled: view.animated; ColorAnimation { duration: 800 } }
    Behavior on mountainColor { enabled: view.animated; ColorAnimation { duration: 800 } }
    readonly property color groundColor: Style.mix(mountainColor, "#000000", 0.45)

    // ---- Layout: sky, sun and mountain above the ground, display fields on the ground
    readonly property real nowX: width * 0.68
    readonly property real fieldSize: landscape ? Math.min(48, height * 0.11) : 36
    readonly property real groundHeight: fieldSize + 18 + marginBottom + 10
    readonly property real groundY: height - groundHeight
    readonly property real sunRadius: landscape ? height * 0.165 : Math.min(width * 0.15, height * 0.12)
    readonly property real haloRadius: sunRadius * 1.22
    readonly property real sunHigh: haloRadius + marginTop + (landscape ? 0 : controlsHeight)
    readonly property real sunLow: Math.max(sunHigh, landscape ? height * 0.52 : height * 0.5)

    readonly property real highestPower: 300
    readonly property real highestResistance: 20
    property real powerScale: highestPower
    property real resistanceScale: highestResistance

    function heartY(bpm) {
        var from = limits[0] - 15
        return sunLow + (sunHigh - sunLow) * Math.max(0, Math.min(1, (bpm - from) / (limits[5] - from)))
    }
    function powerY(watts) { return groundY - Math.max(0, watts) / powerScale * height * 0.34 }
    function stepY(level) { return groundY - Math.max(0, level) / resistanceScale * height * 0.13 }

    // ---- Curves
    // Horizontal scale in pixels per second: the time window lies left of the sun
    function scaleAt(second) { return nowX / (timeWindow > 0 ? timeWindow : Math.max(60, second)) }
    property int drawnSecond: 0
    property real drawnScale: 1

    // Pieces of a course between gaps, in coordinates of the picture
    function pieces(metric, y) {
        var from = timeWindow > 0 ? drawnSecond - timeWindow - 15 : 0
        var points = live.series(metric, from, drawnSecond, 260)
        var all = [], piece = []
        for (var i = 0; i < points.length; i++) {
            if (isNaN(points[i].y)) {
                if (piece.length > 1) all.push(piece)
                piece = []
            } else {
                piece.push(Qt.point(curves.overlap + nowX + (points[i].x - drawnSecond) * drawnScale, y(points[i].y)))
            }
        }
        if (piece.length > 1) all.push(piece)
        return all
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
        powerScale = Math.max(highestPower, live.highest("power"))
        resistanceScale = Math.max(highestResistance, live.highest("resistance"))
        drawnSecond = live.seconds
        drawnScale = scaleAt(drawnSecond)
        ridge.paths = pieces("power", powerY).map(closed)
        var steps = []
        pieces("resistance", function (level) { return stepY(Math.round(level)) })
            .forEach(function (piece) { steps = steps.concat(blocks(piece)) })
        stairs.paths = steps
        pulse.paths = pieces("heart", heartY)
    }
    Connections {
        target: view.live
        function onSecondsChanged() { view.draw() }
        function onZoneLimitsChanged() { view.draw() }
    }
    onTimeWindowChanged: draw()
    onWidthChanged: Qt.callLater(draw)
    onHeightChanged: Qt.callLater(draw)

    // ---- Picture
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0; color: view.topColor }
            GradientStop { position: 1; color: view.lowColor }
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
        host: view; name: "main"; standard: "power"
        x: view.marginLeft
        y: view.landscape ? time.y + time.height + 6 : view.marginTop + view.controlsHeight + 8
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
            readonly property real space: (view.width - view.marginLeft - view.marginRight) / 3
            x: view.marginLeft + index * space
            y: view.groundY + 8
            width: space - 14
            size: view.fieldSize
            labelSize: 15
        }
    }
}
