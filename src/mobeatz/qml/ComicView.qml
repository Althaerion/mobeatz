import QtQuick 2.15
import QtQuick.Shapes 1.15
import "."

// Comic: the pulse in a jagged star that beats with the heart, the values in the boxes of a comic page, colors by the
// zone of the pulse. A word in big letters when the zone changes. From zone 4 the spikes of the star grow (flare)
LiveView {
    id: view
    objectName: "comicView"
    gliding: false
    clip: true // the spikes of the star would reach into the extra fields below

    readonly property QtObject heart: live ? live.metric("heart") : null
    readonly property bool beating: heart !== null && heart.available
    readonly property int zone: beating ? live.zone : 0

    // ---- Colors, without a pulse and then the zones 1 to 5
    readonly property color ink: "#111111"
    property color paper: ["#d3d3cd", "#5ec8f2", "#7be07b", "#ffe11a", "#ff8a1f", "#ff4257"][zone]
    property color dots: ["#9a9a94", "#1b86d6", "#12a650", "#ff9d00", "#ff4a26", "#c4003c"][zone]
    property color burst: ["#ffffff", "#ffffff", "#ffe600", "#ffffff", "#ffe600", "#ffe600"][zone]
    Behavior on paper { enabled: view.animated; ColorAnimation { duration: 800 } }
    Behavior on dots { enabled: view.animated; ColorAnimation { duration: 800 } }
    Behavior on burst { enabled: view.animated; ColorAnimation { duration: 800 } }

    topColor: paper
    extraGround: paper
    extraInk: ink
    extraBoxes: ["#7be07b", "#ffb03b"] // not used by the boxes above
    extraFamily: Style.posterFont

    // ---- Longer spikes from zone 4 on, in zone 5 the more the farther the pulse is above its limit
    property real flare: {
        if (!pulseEffect || zone < 4) return 0
        if (zone === 4) return 0.08
        var from = live.zoneLimits[4], to = live.zoneLimits[5]
        return 0.14 + 0.14 * Math.max(0, Math.min(1, (heart.value - from) / Math.max(1, to - from)))
    }
    Behavior on flare { enabled: view.animated; NumberAnimation { duration: 400 } }

    // ---- The word on a change of the zone, not more often than every 10 seconds
    property int lastZone: 0 // the last one with a pulse
    property double shoutedAt: 0
    onZoneChanged: {
        if (zone === 0) return
        if (lastZone > 0 && zone !== lastZone && animated && Date.now() - shoutedAt >= 10000) {
            word.text = zone > lastZone ? "WUMM!" : "PUH!"
            shoutedAt = Date.now()
            pop.restart()
        }
        lastZone = zone
    }

    // ---- Layout. Landscape: the star on the left, the boxes on the right. Portrait: one above the other
    TextMetrics { id: widest; font { family: Style.posterFont; pixelSize: 1000 } text: "188" }
    readonly property real threeDigits: widest.advanceWidth / 1000
    readonly property real starRadius: landscape ? height * 0.46 : Math.min(width * 0.47, height * 0.225)
    readonly property real digitSize: Math.min(starRadius * 1.15, starRadius * 1.36 / threeDigits)
    readonly property real starX: landscape ? Math.max(width * 0.285, marginLeft + starRadius * 0.68) : width / 2
    readonly property real starY: landscape ? Math.max(height * 0.5 + 4, marginTop + 60 + digitSize * 0.55)
                                            : Math.max(Math.min(height * 0.335, 300), controlsRoom + starRadius * 0.62)
    readonly property real boxesX: landscape ? Math.max(width * 0.575, starX + starRadius * 0.68 + 16) : marginLeft - 6
    readonly property real boxesY: landscape ? controlsRoom + 4 : starY + starRadius * 0.93 + 52
    readonly property real boxWidth: (width - Math.max(14, marginRight - (landscape ? 26 : 6)) - boxesX - 12) / 2
    readonly property real boxHeight: (height - Math.max(14, marginBottom) - boxesY - 12) / 2

    function rnd(i) {
        var v = Math.sin(i * 127.1 + 11.7) * 43758.5453
        return v - Math.floor(v)
    }
    // The 36 corners of the star around (center, center), every second one a spike
    function star(center, beat) {
        var points = []
        for (var i = 0; i <= 36; i++) {
            var n = i % 36, angle = n / 36 * 2 * Math.PI - 0.1
            var out = n % 2 ? 0.8 : 1.02 + 0.13 * rnd(n) + 0.12 * beat * rnd(n + 50) + flare * (0.6 + 0.4 * rnd(n + 20))
            points.push(Qt.point(center + Math.cos(angle) * starRadius * out * (landscape ? 1.08 : 1.04),
                                 center + Math.sin(angle) * starRadius * out * 0.98))
        }
        return points
    }

    // Letters as outlines, with a line around them if asked: the letters of the glyph texture of Text have dents
    component Letters: Item {
        id: letters
        property string text
        property real size
        property color fill: "#111111"
        property color line: "transparent"
        property real lineWidth: -1
        TextMetrics { id: metrics; font { family: Style.posterFont; pixelSize: 1000 } text: letters.text }
        readonly property real inkWidth: metrics.tightBoundingRect.width / 1000 * size
        readonly property real inkHeight: metrics.tightBoundingRect.height / 1000 * size
        Shape {
            anchors.fill: parent
            ShapePath {
                fillColor: "transparent"
                strokeColor: letters.line
                strokeWidth: letters.lineWidth
                joinStyle: ShapePath.RoundJoin
                PathText {
                    x: (letters.width - letters.inkWidth) / 2; y: (letters.height - letters.inkHeight) / 2
                    text: letters.text; font { family: Style.posterFont; pixelSize: letters.size }
                }
            }
            ShapePath {
                fillColor: letters.fill
                strokeWidth: -1
                PathText {
                    x: (letters.width - letters.inkWidth) / 2; y: (letters.height - letters.inkHeight) / 2
                    text: letters.text; font { family: Style.posterFont; pixelSize: letters.size }
                }
            }
        }
    }

    // ---- The page: rays around the star and dots that grow away from it. Without OpenGL only the color
    Rectangle { anchors.fill: parent; color: view.paper }
    property real turn: 0 // of the rays
    Timer { // slowly, 30 pictures a second are enough
        interval: 33
        repeat: true
        running: view.visible && !view.reducedMotion && Qt.application.state >= Qt.ApplicationInactive
        onTriggered: view.turn = (view.turn + 0.0016) % (2 * Math.PI / 14)
    }
    ShaderEffect {
        anchors.fill: parent
        property size area: Qt.size(width, height)
        property point center: Qt.point(view.starX, view.starY)
        property real inner: view.starRadius
        property real beat: heartBeat.beat
        property real turn: view.turn
        property color paper: view.paper
        property color dots: view.dots
        fragmentShader: "
            varying highp vec2 qt_TexCoord0;
            uniform highp vec2 area;
            uniform highp vec2 center;
            uniform highp float inner;
            uniform highp float beat;
            uniform highp float turn;
            uniform lowp vec4 paper;
            uniform lowp vec4 dots;
            uniform lowp float qt_Opacity;
            void main() {
                highp vec2 p = qt_TexCoord0 * area;
                highp vec2 away = p - center;
                highp float wedge = 3.14159265 / 14.0;
                highp float angle = mod(atan(away.y, away.x) - turn, 2.0 * wedge);
                highp float edge = angle < wedge ? min(angle, wedge - angle) : -min(angle - wedge, 2.0 * wedge - angle);
                highp vec3 color = mix(paper.rgb, vec3(1.0), 0.28 * clamp(edge * length(away) + 0.5, 0.0, 1.0));
                highp float cover = 0.0;
                for (int j = -1; j <= 1; j++) {
                    highp float row = floor(p.y / 12.0 + 0.5) + float(j);
                    highp float shift = mod(row, 2.0) * 7.0;
                    highp vec2 spot = vec2(floor((p.x - shift) / 14.0 + 0.5) * 14.0 + shift, row * 12.0);
                    highp float r = clamp((distance(spot, center) - inner * 0.95) / (inner * 2.6), 0.0, 1.0) * 7.6 * (1.0 + 0.12 * beat);
                    if (r > 0.7)
                        cover = max(cover, clamp(r - distance(p, spot) + 0.5, 0.0, 1.0));
                }
                gl_FragColor = vec4(mix(color, dots.rgb, cover), 1.0) * qt_Opacity;
            }"
    }

    // ---- The star and the pulse in it
    HeartBeat {
        id: heartBeat
        objectName: "heartBeat"
        heart: view.beating ? view.heart.value : 0
        active: !view.reducedMotion
    }
    Shape {
        id: jagged
        objectName: "star"
        readonly property real center: view.starRadius * 1.8
        x: view.starX - center; y: view.starY - center
        width: 2 * center; height: width
        layer.enabled: true
        layer.samples: 4
        layer.smooth: true
        readonly property var corners: view.star(center, heartBeat.beat)
        ShapePath { // its shadow
            fillColor: view.ink
            strokeWidth: -1
            PathPolyline { path: jagged.corners.map(function (point) { return Qt.point(point.x + 8, point.y + 10) }) }
        }
        ShapePath {
            fillColor: view.burst
            strokeColor: view.ink
            strokeWidth: 6
            joinStyle: ShapePath.MiterJoin
            PathPolyline { path: jagged.corners }
        }
    }
    Item {
        id: pulse
        objectName: "pulse"
        property string text: view.heart ? view.heart.text : "–"
        readonly property real size: Math.min(view.digitSize, view.starRadius * 1.36 / Math.max(0.1, shownText.advanceWidth / 1000))
        TextMetrics { id: shownText; font { family: Style.posterFont; pixelSize: 1000 } text: pulse.text }
        width: shownText.advanceWidth / 1000 * size
        height: view.digitSize * 0.9
        x: view.starX - width / 2
        y: view.starY - view.starRadius * 0.06 - height / 2
        rotation: -3
        scale: 1 + 0.05 * heartBeat.beat
        Accessible.role: Accessible.StaticText
        Accessible.name: "Puls: " + text

        Item { // drawn once per number, with room for the line and the shadow. A beat only scales the picture
            anchors { fill: parent; margins: -16 }
            layer.enabled: true
            layer.samples: 4
            layer.smooth: true
            Letters {
                visible: view.beating
                x: 22; y: 23; width: pulse.width; height: pulse.height
                text: pulse.text; size: pulse.size
                fill: view.dots; line: view.ink; lineWidth: 12
            }
            Letters {
                x: 16; y: 16; width: pulse.width; height: pulse.height
                text: pulse.text; size: pulse.size
                fill: view.ink
            }
        }
    }

    // ---- The speech bubble with the zone
    Item {
        id: bubble
        x: view.starX + (view.landscape ? view.starRadius * 0.1 : 0)
        y: view.landscape ? view.height - view.marginBottom - 34 : view.starY + view.starRadius * 0.93
        rotation: -2.5
        readonly property real half: (zoneName.contentWidth + 44) / 2
        readonly property string outline: "M " + (26 - half) + " -28 L " + half * 0.2 + " -28 L " + half * 0.6 + " -56 L " + half * 0.56 + " -28"
                                          + " L " + (half - 28) + " -28 A 28 28 0 0 1 " + (half - 28) + " 28"
                                          + " L " + (28 - half) + " 28 A 28 28 0 0 1 " + (28 - half) + " -28 Z"
        Item { // smooth edges, with room for the line and the shadow
            x: -bubble.half - 12; y: -68
            width: 2 * bubble.half + 30; height: 112
            layer.enabled: true
            layer.samples: 4
            Shape {
                x: bubble.half + 17; y: 74
                ShapePath {
                    fillColor: view.ink; strokeColor: view.ink; strokeWidth: 5; joinStyle: ShapePath.RoundJoin
                    PathSvg { path: bubble.outline }
                }
            }
            Shape {
                x: bubble.half + 12; y: 68
                ShapePath {
                    fillColor: "#ffffff"; strokeColor: view.ink; strokeWidth: 5; joinStyle: ShapePath.RoundJoin
                    PathSvg { path: bubble.outline }
                }
            }
        }
        Text {
            id: zoneName
            objectName: "zoneName"
            x: -contentWidth / 2; y: -height / 2
            text: view.beating ? view.live.zoneName.toUpperCase() + "!" : "KEIN PULS"
            color: view.ink
            font { family: Style.posterFont; pixelSize: 36 }
            Accessible.name: view.beating ? "Pulszone: " + view.live.zoneName : "kein Puls"
        }
    }

    // ---- The time in a caption box
    Item {
        x: view.landscape ? Math.max(16, view.marginLeft - 24) : view.marginLeft - 4
        y: view.marginTop + 4
        rotation: -1.2
        Rectangle { // shadow
            x: 5; y: 5
            antialiasing: true
            width: caption.width; height: caption.height
            color: view.ink
        }
        Rectangle {
            id: caption
            antialiasing: true
            readonly property bool labelled: time.target !== null || time.standardText !== "" || time.metricId !== time.standard
            width: (labelled ? time.width : time.numberWidth) + 24
            height: time.height + 10
            color: "#ffffff"
            border { width: 4; color: view.ink }
        }
        MetricField { // time left of the section, without a plan the time of the training
            id: time
            objectName: "fieldTime"
            host: view; name: "time"; standard: view.timeMetric; standardText: view.timeText
            x: 12; y: 5
            width: Math.min(200, view.width - view.marginLeft - view.controlsWidth - 36)
            size: 34
            standardLabel: false
            family: Style.posterFont
            ink: view.ink
        }
    }

    // ---- Display fields in their boxes
    Repeater {
        model: ["power", "cadence", "resistance", "efficiency"]
        Item {
            id: panel
            readonly property bool odd: index % 2 === 1
            x: view.boxesX + index % 2 * (view.boxWidth + 12)
            y: view.boxesY + Math.floor(index / 2) * (view.boxHeight + 12)
            width: view.boxWidth; height: view.boxHeight
            Item {
                anchors { fill: parent; margins: -12 }
                layer.enabled: true
                layer.samples: 4
                Shape {
                    x: 12; y: 12
                    ShapePath {
                        fillColor: ["#ffffff", "#ffe600", "#3fd0ff", "#ff8fc6"][index]
                        strokeColor: view.ink
                        strokeWidth: 5
                        joinStyle: ShapePath.MiterJoin
                        startX: 0; startY: panel.odd ? 4 : 0
                        PathLine { x: panel.width; y: panel.odd ? 0 : 4 }
                        PathLine { x: panel.width - (panel.odd ? 0 : 7); y: panel.height }
                        PathLine { x: panel.odd ? 7 : 0; y: panel.height }
                        PathLine { x: 0; y: panel.odd ? 4 : 0 }
                    }
                }
            }
            MetricField { // the value in the middle, its name at the foot of the box
                objectName: "field" + index
                host: view; name: "value" + (index + 1); standard: modelData
                standardText: modelData === "power" ? view.powerText : modelData === "efficiency" ? view.efficiencyText : ""
                x: 14
                y: Math.max(4, (panel.height - 26 - size) / 2 + 3)
                width: panel.width - 28
                size: Math.min(panel.height - 42, 78)
                labelGap: Math.max(0, panel.height - 29 - y - size)
                labelSize: 18
                family: Style.posterFont
                ink: view.ink
            }
        }
    }

    // ---- The word
    Letters {
        id: word
        objectName: "shout"
        visible: pop.running
        x: view.starX - width / 2
        y: Math.max(view.marginTop + 8, view.starY - view.starRadius * 0.86 - height / 2)
        width: inkWidth + 24; height: inkHeight + 24
        size: 58
        fill: "#ff2f92"
        line: view.ink
        lineWidth: 12
        rotation: 5
    }
    SequentialAnimation {
        id: pop
        NumberAnimation { target: word; property: "scale"; from: 0; to: 1.15; duration: 180 }
        NumberAnimation { target: word; property: "scale"; to: 1; duration: 100 }
        PauseAnimation { duration: 1020 }
    }
}
