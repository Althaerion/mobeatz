import QtQuick 2.15
import QtQuick.Shapes 1.15
import "."

// Orbit: the whole training as a ring around the heart. Outwards is the power, the color is the heart rate zone.
// The ring is drawn once per second, in between only the heart moves
LiveView {
    id: view
    objectName: "orbitView"

    // Without a pulse, then the zones 1 to 5
    readonly property var palette: ["#8b9a95", "#5fb7a5", "#a8d05a", "#f4cf4a", "#f58a3c", "#ee4b5a"]
    readonly property color ground: "#0e1614"
    readonly property color dimInk: "#a9bbb5"

    readonly property QtObject heart: live ? live.metric("heart") : null
    readonly property bool beating: heart !== null && heart.available
    property color zoneColor: Style.zoneColor(palette, live ? live.zone : 0, heart ? heart.value : 0,
                                              live ? live.zoneLimits : [0, 0, 0, 0, 0, 1])
    Behavior on zoneColor { enabled: view.animated; ColorAnimation { duration: 800 } }

    // ---- Layout
    readonly property real markRoom: 24 // of the minutes around the ring
    readonly property real radius: landscape ? Math.min((height - 2 * Math.max(marginTop, marginBottom)) / 2 - markRoom, width * 0.27)
                                             : Math.min(width / 2 - markRoom - 6, height * 0.3)
    readonly property real coreRadius: radius * 0.52
    readonly property real centerX: landscape ? marginLeft + markRoom + radius : width / 2
    readonly property real centerY: landscape ? height / 2 : Math.max(marginTop, controlsHeight) + 6 + markRoom + radius

    // ---- Time and power on the ring
    // Nobody knows how long the training will be. One round is 30 minutes. When 95 % of it are over it grows with the
    // training: the hand waits just before the start and the past moves together behind it
    readonly property real round: Math.max(1800, (live ? live.seconds : 0) / 0.95)
    function angleOf(second) { return second / round * 360 }
    readonly property int markStep: { // seconds
        var steps = [5, 10, 15, 30, 60, 120]
        for (var i = 0; i < steps.length - 1 && round / 60 / steps[i] > 8; i++) {}
        return steps[i] * 60
    }

    property real powerScale: 260 // watts at the outer edge
    readonly property int circleStep: powerScale <= 300 ? 100 : powerScale <= 600 ? 200 : 500
    function radiusOf(watts) { return coreRadius + Math.max(0, watts) / powerScale * (radius - coreRadius) }

    // One list of closed shapes per zone. Without a power there is a gap
    function draw() {
        if (!live || radius <= 0) return
        powerScale = Math.max(260, live.highest("power"))
        var power = live.series("power", 0, live.seconds, 260)
        var pulse = live.series("heart", 0, live.seconds, 260)
        var shapes = [[], [], [], [], [], []]
        var outer = [], inner = [], zone = 0
        function add(point) {
            var angle = angleOf(point.x) * Math.PI / 180, x = Math.sin(angle), y = -Math.cos(angle), r = radiusOf(point.y)
            outer.push(Qt.point(radius + x * r, radius + y * r))
            inner.push(Qt.point(radius + x * coreRadius, radius + y * coreRadius))
        }
        function finish() {
            if (outer.length > 1) shapes[zone].push(outer.concat(inner.reverse(), [outer[0]]))
            outer = []; inner = []
        }
        for (var i = 0; i < power.length; i++) {
            if (isNaN(power[i].y)) { finish(); continue }
            add(power[i])
            var next = live.zoneOf(pulse[i].y)
            if (next !== zone) { // neighbors share this point
                finish()
                zone = next
                add(power[i])
            }
        }
        finish()
        for (var z = 0; z < 6; z++) course.itemAt(z).paths = shapes[z]
    }
    Connections {
        target: view.live
        function onSecondsChanged() { view.draw() }
        function onZoneLimitsChanged() { view.draw() }
    }
    onRadiusChanged: Qt.callLater(draw)

    // ---- Picture
    Rectangle { anchors.fill: parent; color: view.ground }

    Item {
        id: orbit
        objectName: "orbit"
        x: view.centerX - width / 2
        y: view.centerY - height / 2
        width: 2 * (view.radius + view.markRoom)
        height: width

        Repeater { // power, a circle every 100 watts
            model: Math.floor(view.powerScale / view.circleStep) + 1
            Rectangle {
                anchors.centerIn: parent
                width: 2 * view.radiusOf(index * view.circleStep); height: width; radius: width / 2
                color: "transparent"
                border { width: 1; color: "#26ffffff" }
            }
        }
        Repeater { // minutes
            model: Math.ceil(view.round / view.markStep)
            Item {
                anchors.centerIn: parent
                readonly property real angle: view.angleOf(index * view.markStep) * Math.PI / 180
                visible: angle < 2 * Math.PI - 0.2 // else over the first one
                Rectangle {
                    width: 1.5; height: 5
                    x: Math.sin(parent.angle) * (view.radius + 3) - width / 2
                    y: -Math.cos(parent.angle) * (view.radius + 3) - height / 2
                    rotation: parent.angle * 180 / Math.PI
                    antialiasing: true
                    color: view.dimInk
                }
                Text {
                    x: Math.sin(parent.angle) * (view.radius + 15) - width / 2
                    y: -Math.cos(parent.angle) * (view.radius + 15) - height / 2
                    text: index === 0 ? "0 min" : index * view.markStep / 60
                    color: view.dimInk
                    font { family: Style.textFont; pixelSize: 14 }
                }
            }
        }
        Item { // the training so far
            anchors.centerIn: parent
            width: 2 * view.radius; height: width
            layer.enabled: true
            layer.samples: 4
            Repeater {
                id: course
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
        Item { // now
            objectName: "hand"
            anchors.fill: parent
            rotation: view.angleOf(view.live ? view.live.seconds : 0)
            Rectangle {
                x: (parent.width - width) / 2
                y: view.markRoom - 4
                width: 3
                height: view.radius + 4 - view.coreRadius * 0.96
                antialiasing: true
            }
        }

        Item {
            id: core
            objectName: "core"
            anchors.centerIn: parent
            width: 2 * view.coreRadius; height: width

            HeartBeat {
                id: heartBeat
                objectName: "heartBeat"
                heart: view.beating ? view.heart.value : 0
                active: !view.reducedMotion
            }
            HeartShape {
                objectName: "heartShape"
                visible: view.beating
                width: view.coreRadius * 0.38
                x: (parent.width - width) / 2
                y: view.coreRadius * 0.45 - height / 2
                scale: 1 + 0.23 * heartBeat.beat
                color: view.zoneColor
            }
            Text {
                objectName: "pulse"
                anchors.horizontalCenter: parent.horizontalCenter
                y: view.coreRadius * 1.08 - height / 2
                height: font.pixelSize
                verticalAlignment: Text.AlignVCenter
                text: view.heart ? view.heart.text : "–"
                color: "#ffffff"
                font { family: Style.numberFont; pixelSize: view.coreRadius * 0.8 }
            }
            Text {
                objectName: "zoneName"
                anchors.horizontalCenter: parent.horizontalCenter
                y: view.coreRadius * 1.5
                text: view.beating ? view.live.zoneName : "kein Puls"
                color: view.zoneColor
                font { family: Style.boldFont; bold: true; pixelSize: Math.max(14, view.coreRadius * 0.19) }
            }
        }
    }

    // ---- Display fields
    readonly property real fieldsX: landscape ? orbit.x + orbit.width + 32 : marginLeft
    readonly property real fieldsWidth: width - marginRight - fieldsX
    // Landscape: below the buttons, always with room for the badge so that nothing moves when it appears
    readonly property real gridY: landscape ? marginTop + 94 : time.y + time.height + 16
    readonly property real rowHeight: (height - marginBottom - gridY) / 2
    MetricField {
        id: time
        objectName: "fieldTime"
        host: view; name: "time"; standard: "elapsed"
        x: view.fieldsX
        y: view.landscape ? view.marginTop : orbit.y + orbit.height + 14
        width: view.landscape ? view.width - x - view.controlsWidth - 12 : view.fieldsWidth
        size: view.landscape ? 46 : 60
        labelSize: 16
        standardLabel: false
        labelInk: view.dimInk
    }
    Repeater {
        model: ["power", "cadence", "resistance", "efficiency"]
        MetricField {
            objectName: "field" + index
            host: view; name: "value" + (index + 1); standard: modelData
            x: view.fieldsX + index % 2 * (view.fieldsWidth + 16) / 2
            y: view.gridY + Math.floor(index / 2) * view.rowHeight
            width: (view.fieldsWidth - 16) / 2
            size: Math.min(view.landscape ? 100 : 86, view.rowHeight - 36)
            labelSize: 18
            labelInk: view.dimInk
        }
    }
}
