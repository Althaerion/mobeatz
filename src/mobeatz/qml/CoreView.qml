import QtQuick 2.15
import "."

// Kern: a living form around the pulse. It beats with the heart, grows with the power and turns with the legs.
// The rings are one mesh that the graphics chip bends, for a new picture only three numbers change
LiveView {
    id: view
    objectName: "coreView"
    gliding: false

    readonly property color ground: "#170b14"
    // Without a pulse, then the zones 1 to 5
    readonly property var colors: ["#b9a9b5", "#7fd6e8", "#7ee0a0", "#f3ea6b", "#ff9d52", "#ff5470"]

    readonly property QtObject power: live ? live.metric("power") : null
    readonly property QtObject heart: live ? live.metric("heart") : null
    readonly property QtObject cadence: live ? live.metric("cadence") : null
    readonly property bool beating: heart !== null && heart.available
    property color zoneColor: Style.zoneColor(colors, live ? live.zone : 0, heart ? heart.value : 0, live ? live.zoneLimits : [])
    Behavior on zoneColor { enabled: view.animated; ColorAnimation { duration: 800 } }

    extraGround: ground
    extraInk: "#ffffff"
    extraDimInk: "#d9bccd"
    extraOutside: true

    // ---- Movement
    readonly property real wantedPower: power && power.available ? Math.min(300, Math.max(0, power.value)) : 0
    property real shownPower: 0
    readonly property real amplitude: 0.06 + (reducedMotion ? wantedPower : shownPower) / 300 * 0.42
    property real spin: 0
    readonly property real beat: heartBeat.beat
    Component.onCompleted: shownPower = wantedPower

    // 30 pictures a second are enough for this form, the display alone would ask for up to 120
    Timer {
        interval: 33
        repeat: true
        running: !view.reducedMotion && view.visible && Qt.application.state >= Qt.ApplicationInactive
                 && (view.beating || (view.cadence !== null && view.cadence.value > 0) || Math.abs(view.wantedPower - view.shownPower) > 1)
        property double last: 0
        onRunningChanged: last = Date.now()
        onTriggered: {
            var now = Date.now(), seconds = Math.max(0, Math.min(0.1, (now - last) / 1000))
            last = now
            view.shownPower += (view.wantedPower - view.shownPower) * Math.min(1, seconds * 4)
            // After 20 pi all waves of the form are back at their start
            if (view.cadence && view.cadence.value > 0)
                view.spin = (view.spin + seconds * view.cadence.value / 60 * 1.6) % (20 * Math.PI)
            heartBeat.phase = view.beating ? (heartBeat.phase + seconds * view.heart.value / 60) % 1 : 1
        }
    }
    HeartBeat { id: heartBeat; objectName: "heartBeat"; active: false } // its phase comes from the timer

    // ---- Picture
    readonly property real centerX: width / 2
    readonly property real centerY: landscape ? height / 2 : Math.max(height * 0.46, upperEnd + 1.3 * radius)
    readonly property real radius: landscape ? Math.min(width, height) * 0.31 : Math.min(width * 0.33, (zoneName.y - upperEnd) / 2.6)
    readonly property real upperEnd: upperY + fieldSize + 24 // of the upper fields. Portrait: the form stays below them

    Rectangle {
        anchors.fill: parent
        color: view.ground
    }
    ShaderEffect {
        anchors.fill: parent
        blending: true
        property real centerX: view.centerX
        property real centerY: view.centerY
        property real radius: view.radius
        property real amplitude: view.amplitude
        property real spin: view.spin
        property real beat: view.beat
        property color inner: view.zoneColor
        property color outer: Style.mix(view.zoneColor, "#7a1f5c", 0.6)
        // The rings fade out before the texts above and below
        property real fadeTop: time.y + time.height
        property real fadeBottom: zoneName.y
        mesh: GridMesh { resolution: Qt.size(160, 46) }
        vertexShader: "
            uniform highp mat4 qt_Matrix;
            attribute highp vec4 qt_Vertex;
            attribute highp vec2 qt_MultiTexCoord0;
            uniform highp float centerX;
            uniform highp float centerY;
            uniform highp float radius;
            uniform highp float amplitude;
            uniform highp float spin;
            uniform highp float beat;
            varying highp float ring;    // whole numbers are the lines
            varying highp float density; // rings per unit of length across the line
            varying highp float height;
            highp float reach(highp float angle, highp float q) {
                highp float wave = sin(angle * 3.0 + spin + q * 3.2) * 0.5
                                 + sin(angle * 5.0 - spin * 0.7 + q * 5.0) * 0.3
                                 + sin(angle * 2.0 + spin * 0.4 - q * 2.0) * 0.35;
                return radius * (0.4 + q * 0.78) * (1.0 + 0.06 * beat * (1.0 - q))
                       * (1.0 + amplitude * wave * (0.25 + q * 0.75));
            }
            void main() {
                highp float angle = qt_MultiTexCoord0.x * 6.2831853;
                highp float q = qt_MultiTexCoord0.y - 0.5 / 46.0;
                highp float r = reach(angle, q);
                highp float along = (reach(angle + 0.01, q) - r) / (0.01 * r);
                highp float across = (reach(angle, q + 0.01) - r) / 0.01;
                ring = q * 46.0;
                density = 46.0 * sqrt(1.0 + along * along) / max(abs(across), 1.0);
                highp vec2 place = vec2(centerX + cos(angle) * r, centerY + sin(angle) * r);
                height = place.y;
                gl_Position = qt_Matrix * vec4(place, 0.0, 1.0);
            }"
        fragmentShader: "
            varying highp float ring;
            varying highp float density;
            varying highp float height;
            uniform lowp vec4 inner;
            uniform lowp vec4 outer;
            uniform highp float fadeTop;
            uniform highp float fadeBottom;
            uniform lowp float qt_Opacity;
            void main() {
                highp float distance = abs(fract(ring + 0.5) - 0.5) / density;
                highp float q = clamp(ring / 46.0, 0.0, 1.0);
                highp float alpha = (1.0 - smoothstep(0.45, 0.8, distance)) * (0.95 - q * 0.7)
                                  * smoothstep(fadeTop, fadeTop + 24.0, height)
                                  * (1.0 - smoothstep(fadeBottom - 24.0, fadeBottom, height));
                gl_FragColor = vec4(mix(inner.rgb, outer.rgb, q), 1.0) * alpha * qt_Opacity;
            }"
    }
    PulseGlow {
        anchors.fill: middle
        reach: view.radius * 0.24
        live: view.live; beat: view.beat; still: view.reducedMotion
    }
    Rectangle { // the calm middle for the number
        id: middle
        x: view.centerX - width / 2
        y: view.centerY - height / 2
        width: view.radius; height: width; radius: width / 2
        color: view.ground
        scale: 1 + 0.05 * view.beat
    }
    HeartShape {
        visible: view.beating
        width: view.radius * 0.17
        x: view.centerX - width / 2
        y: view.centerY - view.radius * 0.31 - height / 2
        scale: 1 + 0.25 * view.beat
        color: view.zoneColor
    }
    Text {
        objectName: "pulse"
        width: view.radius * 0.88; height: view.radius * 0.44
        x: view.centerX - width / 2
        y: view.centerY + view.radius * 0.03 - height / 2
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        text: view.heart ? view.heart.text : "–"
        color: "#ffffff"
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: 20
        font { family: Style.numberFont; pixelSize: view.radius * 0.46 }
        Accessible.name: "Puls: " + text
    }
    Text {
        id: zoneName
        objectName: "zoneName"
        x: view.centerX - width / 2
        y: view.landscape ? view.height - view.marginBottom - height : view.height * 0.79
        height: 26
        verticalAlignment: Text.AlignVCenter
        text: view.beating ? view.live.zoneName : "kein Puls"
        color: view.zoneColor
        font { family: Style.boldFont; bold: true; pixelSize: view.landscape ? 22 : 24 }
    }

    // ---- Display fields: the time above, the others in the corners
    readonly property real fieldSize: landscape ? height * 0.125 : 44
    readonly property real fieldWidth: landscape ? centerX - 1.45 * radius - marginLeft : (width - marginLeft - marginRight - 20) / 2
    readonly property real upperY: landscape ? Math.max(height * 0.1, controlsRoom + 6) : time.y + Math.max(time.size + 24, time.height + 6)
    MetricField { // time left of the section, without a plan the time of the training
        id: time
        objectName: "fieldTime"
        host: view; name: "time"; standard: view.timeMetric; standardText: view.timeText
        width: 170
        x: view.centerX - width / 2
        y: view.landscape ? view.marginTop : view.controlsRoom + 8
        size: view.landscape ? 30 : 40
        standardLabel: false
        alignment: Text.AlignHCenter
        ink: view.zoneColor
    }
    Repeater {
        model: ["power", "cadence", "resistance", "efficiency"]
        MetricField {
            objectName: "field" + index
            host: view; name: "corner" + (index + 1); standard: modelData
            readonly property bool atRight: index % 2 === 1
            x: atRight ? view.width - view.marginRight - width : view.marginLeft
            y: index < 2 ? view.upperY : view.height - view.marginBottom - height
            width: view.fieldWidth
            size: view.fieldSize
            labelSize: 17
            alignment: atRight ? Text.AlignRight : Text.AlignLeft
            labelInk: "#d9bccd"
        }
    }
}
