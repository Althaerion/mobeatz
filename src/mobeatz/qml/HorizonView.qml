import QtQuick 2.15
import QtQuick.Shapes 1.15
import "."

// Horizont: the pulse in a sun that sets behind a floor, colors by the zone of the pulse. Calm: the sun swells gently
// with the heart and the floor runs slowly, nothing else moves. From zone 4 the sun glows more (effect of the view)
LiveView {
    id: view
    objectName: "horizonView"
    gliding: false
    clip: true // the lines of the floor leave the screen at its sides

    readonly property QtObject heart: live ? live.metric("heart") : null
    readonly property bool beating: heart !== null && heart.available
    readonly property int zone: beating ? live.zone : 0
    readonly property QtObject power: live ? live.metric("power") : null

    // ---- Colors, without a pulse and then the zones 1 to 5. No pure white
    readonly property color pale: "#efe9f7"
    property color accent: ["#b9b3c4", "#62c6e6", "#5fd3a0", "#e6d35c", "#f0a052", "#ef6a80"][zone]
    property color skyTop: ["#26232f", "#1b2350", "#152f4a", "#34234f", "#3a1d4d", "#3b1642"][zone]
    property color skyLow: ["#5c5869", "#3f6fa8", "#2f8f86", "#c08a4a", "#d06a4a", "#c8436a"][zone]
    readonly property color floorNear: "#2a1838"
    readonly property color floorFar: "#160d20"
    Behavior on accent { enabled: view.animated; ColorAnimation { duration: 800 } }
    Behavior on skyTop { enabled: view.animated; ColorAnimation { duration: 800 } }
    Behavior on skyLow { enabled: view.animated; ColorAnimation { duration: 800 } }

    topColor: skyTop
    extraGround: floorFar
    extraInk: pale
    extraDimInk: accent

    // ---- Layout. The horizon divides: the sun above, the display fields below
    readonly property real horizon: Math.round(height * (landscape ? 0.62 : 0.5))
    readonly property real sunTop: Math.max(controlsRoom, marginTop + 66) + 4 // portrait: below time and buttons
    readonly property real sunRadius: landscape ? horizon * 0.47 : Math.min(width * 0.37, (horizon - sunTop) / 1.78)
    readonly property real sunX: width / 2
    readonly property real sunY: landscape ? horizon * 0.53 : horizon - sunRadius * 0.78

    HeartBeat {
        id: heartBeat
        objectName: "heartBeat"
        heart: view.beating ? view.heart.value : 0
        active: !view.reducedMotion
    }
    readonly property real swell: reducedMotion ? 0 : heartBeat.swell

    // ---- Sky and sun
    Rectangle {
        width: parent.width; height: view.horizon
        gradient: Gradient {
            GradientStop { position: 0; color: view.skyTop }
            GradientStop { position: 1; color: view.skyLow }
        }
    }
    ShaderEffect { // the sun with its lower part in stripes, and its glow. Ends at the horizon
        id: sun
        objectName: "sunGlow"
        // Of the effect: 0 up to zone 3, a step in zone 4, in zone 5 more the farther the pulse is above its limit
        property real heat: {
            if (!view.pulseEffect || view.zone < 4) return 0
            if (view.zone === 4) return 0.35
            var from = view.live.zoneLimits[4], to = view.live.zoneLimits[5]
            return 0.55 + 0.45 * Math.max(0, Math.min(1, (view.heart.value - from) / Math.max(1, to - from)))
        }
        Behavior on heat { enabled: view.animated; NumberAnimation { duration: 800 } }
        readonly property real radius: view.sunRadius
        readonly property real far: radius * (1.5 + 0.35 * heat) * 1.04 // where the glow ends
        x: view.sunX - far
        y: Math.max(0, view.sunY - far)
        width: 2 * far
        height: Math.max(0, Math.min(view.horizon, view.sunY + far) - y)

        property size area: Qt.size(width, height)
        property point center: Qt.point(far, view.sunY - y)
        property real disc: radius * (1 + 0.035 * view.swell)
        property real reach: 1.5 + 0.35 * heat
        property real shine: 0.3 + 0.12 * view.swell + 0.35 * heat
        property color high: "#fbe6b4"
        property color low: view.accent
        fragmentShader: "
            varying highp vec2 qt_TexCoord0;
            uniform highp vec2 area;
            uniform highp vec2 center;
            uniform highp float disc;
            uniform highp float reach;
            uniform lowp float shine;
            uniform lowp vec4 high;
            uniform lowp vec4 low;
            uniform lowp float qt_Opacity;
            void main() {
                highp vec2 away = qt_TexCoord0 * area - center;
                highp float distance = length(away);
                lowp float glow = shine * clamp((disc * reach - distance) / (disc * (reach - 0.9)), 0.0, 1.0);
                lowp float sun = clamp(disc - distance + 0.5, 0.0, 1.0);
                highp float down = away.y / disc;
                if (down > 0.42) { // five stripes, thinner towards the bottom
                    highp float number = floor((down - 0.47) / 0.11);
                    highp float into = down - 0.47 - number * 0.11;
                    highp float part = 0.085 - number * 0.012;
                    sun *= number < 0.0 || number > 4.0 ? 0.0 : clamp(min(into, part - into) * disc + 0.5, 0.0, 1.0);
                }
                lowp vec3 face = mix(high.rgb, low.rgb, clamp(down * 0.5 + 0.5, 0.0, 1.0));
                gl_FragColor = (vec4(face, 1.0) * sun + vec4(low.rgb, 1.0) * glow * (1.0 - sun)) * qt_Opacity;
            }"
    }

    // ---- The pulse in the sun
    TextMetrics { id: widest; font { family: Style.posterFont; pixelSize: 1000 } text: "188" }
    readonly property real digitSize: Math.min(sunRadius * 0.95, sunRadius * 1.4 / Math.max(0.1, widest.advanceWidth / 1000))
    Shape { // an outline: letters of this size out of the glyph texture of Text have dents
        id: pulse
        objectName: "pulse"
        property string text: view.heart ? view.heart.text : "–"
        readonly property real size: Math.min(view.digitSize, view.sunRadius * 1.4 / Math.max(0.1, shownText.advanceWidth / 1000))
        width: shownText.advanceWidth / 1000 * size
        height: view.digitSize * 0.9
        x: view.sunX - width / 2
        y: view.sunY - view.sunRadius * 0.13 - height / 2
        scale: 1 + 0.035 * view.swell
        layer.enabled: true // drawn once per number, a beat only scales the picture
        layer.samples: 4
        layer.smooth: true
        Accessible.role: Accessible.StaticText
        Accessible.name: "Puls: " + text

        TextMetrics { id: shownText; font { family: Style.posterFont; pixelSize: 1000 } text: pulse.text }
        ShapePath {
            fillColor: "#22122f"
            strokeWidth: -1
            PathText {
                x: shownText.tightBoundingRect.x / 1000 * pulse.size
                y: pulse.height / 2 + (0.43 + shownText.tightBoundingRect.y / 1000) * pulse.size // digits are 0.86 high
                text: pulse.text
                font { family: Style.posterFont; pixelSize: pulse.size }
            }
        }
    }

    // ---- The floor
    readonly property real ground: height - horizon
    Rectangle {
        y: view.horizon
        width: parent.width; height: view.ground
        gradient: Gradient {
            GradientStop { position: 0; color: view.floorNear }
            GradientStop { position: 1; color: view.floorFar }
        }
    }
    Shape { // towards the viewer, drawn once
        y: view.horizon
        width: parent.width; height: view.ground
        opacity: 0.3
        ShapePath {
            fillColor: "transparent"
            strokeColor: view.accent
            strokeWidth: 1.5
            PathMultiline {
                paths: {
                    var lines = []
                    for (var i = -9; i <= 9; i++)
                        lines.push([Qt.point(view.sunX + i * view.width * 0.06, 0), Qt.point(view.sunX + i * view.width * 0.3, view.ground)])
                    return lines
                }
            }
        }
    }
    Rectangle { // they fade out towards the viewer
        y: view.horizon
        width: parent.width; height: view.ground
        gradient: Gradient {
            GradientStop { position: 0; color: "transparent" }
            GradientStop { position: 0.6; color: Qt.rgba(view.floorFar.r, view.floorFar.g, view.floorFar.b, 0.85) }
            GradientStop { position: 1; color: view.floorFar }
        }
    }
    // Lines across that come closer, slowly and a little faster with more power
    property real travel: 0 // 0 to 1, from one line to the next
    Timer {
        interval: 33
        repeat: true
        running: view.visible && !view.reducedMotion && Qt.application.state >= Qt.ApplicationInactive
        property double last: 0
        onRunningChanged: last = Date.now()
        onTriggered: {
            var now = Date.now(), seconds = Math.max(0, Math.min(0.1, (now - last) / 1000))
            var watts = view.power && view.power.available ? Math.max(0, Math.min(300, view.power.value)) : 0
            view.travel = (view.travel + seconds * 0.35 * (1 + watts / 320)) % 1
            last = now
        }
    }
    Repeater {
        model: 9
        Rectangle {
            readonly property real near: (index + view.travel) / 9
            y: view.horizon + view.ground * near * near
            width: view.width; height: 1.5
            antialiasing: true // a slow line would jump from row to row
            color: view.accent
            opacity: 0.28 * (1 - near) + 0.03
        }
    }
    Rectangle {
        y: view.horizon - 1
        width: parent.width; height: 2.5
        color: view.accent
    }

    // ---- Zone, time and display fields
    Text {
        objectName: "zoneName"
        // Landscape: at the right below the buttons. Portrait: on the floor below the sun
        x: view.landscape ? view.width - view.marginRight - width : view.marginLeft
        y: view.landscape ? view.controlsRoom + 4 : view.horizon + 8
        width: view.landscape ? view.width - view.marginRight - view.sunX - view.sunRadius * 1.15 : view.width - view.marginLeft - view.marginRight
        height: view.landscape ? 30 : 36
        horizontalAlignment: view.landscape ? Text.AlignRight : Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        text: view.beating ? view.live.zoneName : "kein Puls"
        color: view.landscape ? view.pale : view.accent
        font { family: Style.textFont; pixelSize: view.landscape ? 22 : 26 }
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: 13
    }
    MetricField { // time left of the section, without a plan the time of the training
        objectName: "fieldTime"
        host: view; name: "time"; standard: view.timeMetric; standardText: view.timeText
        x: view.marginLeft
        y: view.marginTop + 4
        width: view.landscape ? view.sunX - view.sunRadius - 16 - x : view.width - x - view.controlsWidth - 8
        size: view.landscape ? 34 : 36
        standardLabel: false
        family: Style.posterFont
        ink: view.pale
    }
    // One row in landscape, two in portrait
    readonly property int columns: landscape ? 4 : 2
    readonly property real fieldsTop: horizon + (landscape ? 8 : 52)
    readonly property real rowSpace: (height - marginBottom - fieldsTop) * columns / 4
    Repeater {
        model: ["power", "cadence", "resistance", "efficiency"]
        MetricField {
            objectName: "field" + index
            host: view; name: "value" + (index + 1); standard: modelData
            standardText: modelData === "power" ? view.powerText : modelData === "efficiency" ? view.efficiencyText : ""
            width: (view.width - view.marginLeft - view.marginRight + 14) / view.columns - 14
            x: view.marginLeft + index % view.columns * (width + 14)
            y: view.fieldsTop + Math.floor(index / view.columns) * Math.min(view.rowSpace, size + view.height * 0.09)
            size: Math.min(view.rowSpace - 34, view.landscape ? 70 : view.height * 0.11)
            labelSize: 18
            family: Style.posterFont
            ink: view.pale
            labelInk: view.accent
        }
    }
}
