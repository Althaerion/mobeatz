import QtQuick 2.15

// Glow around the part of a view that shows the pulse. In zone 4 a band that beats with the heart, in zone 5 it breaks
// into flames, the longer the farther the pulse is above the limit. The zone is always that of the pulse.
// Put it before the part it surrounds and give it the same place and size. Only its width changes, never how bright it
// is: at a high pulse a whole area would flash three times a second.
// The user switches it off for single views (FieldEditor). It asks the LiveView around it, so a view has nothing to do
Item {
    id: glow
    objectName: "pulseGlow"
    property QtObject live // LiveState
    property real beat: 0 // 0 to 1, of a HeartBeat
    property bool still: false // reduced motion: a calm band
    property real radius: Math.min(width, height) / 2 // of the corners
    property real reach: 24 // longest flame
    property real inside: 2 // how far it fades inwards, for a part without a background of its own
    property color inner: "#ffd45e"
    property color outer: zone === 5 ? "#ff3b1f" : "#ff8a1f"

    readonly property QtObject heart: live ? live.metric("heart") : null
    readonly property int zone: heart !== null && heart.available ? live.zone : 0
    // 0 up to zone 4, in zone 5 from 0.15 at its limit to 1 at the maximum heart rate
    readonly property real heat: {
        if (zone < 5) return 0
        var from = live.zoneLimits[4], to = live.zoneLimits[5]
        return 0.15 + 0.85 * Math.max(0, Math.min(1, (heart.value - from) / Math.max(1, to - from)))
    }

    readonly property bool wanted: { // by the nearest item around that says so (LiveView.pulseEffect)
        for (var item = parent; item; item = item.parent)
            if (item.pulseEffect !== undefined) return item.pulseEffect
        return true
    }

    visible: opacity > 0
    opacity: wanted && zone > 3 ? 1 : 0
    property bool ready: false
    Component.onCompleted: ready = true
    Behavior on opacity { enabled: glow.ready && !glow.still; NumberAnimation { duration: 400 } }

    // 30 pictures a second are enough for the flames. The band of zone 4 needs none between the beats
    property real flow: 0
    Timer {
        interval: 33
        repeat: true
        running: glow.visible && glow.heat > 0 && !glow.still && Qt.application.state >= Qt.ApplicationInactive
        property double last: 0
        onRunningChanged: last = Date.now()
        onTriggered: {
            var now = Date.now()
            glow.flow = (glow.flow + Math.max(0, Math.min(0.1, (now - last) / 1000)) * 1.3) % 256 // the noise repeats after 256
            last = now
        }
    }

    ShaderEffect {
        anchors { fill: parent; margins: -glow.reach - 1 }
        blending: true
        property size area: Qt.size(width, height)
        property size box: Qt.size(glow.width / 2, glow.height / 2)
        property real radius: Math.max(1, Math.min(glow.radius, glow.width / 2, glow.height / 2))
        property real reach: glow.reach
        property real inside: glow.inside
        property real beat: glow.still ? 0 : glow.beat
        property real heat: glow.still ? 0 : glow.heat
        Behavior on heat { enabled: glow.ready && !glow.still; NumberAnimation { duration: 800 } }
        property real flow: glow.flow
        property color inner: glow.inner
        property color outer: glow.outer
        fragmentShader: "
            varying highp vec2 qt_TexCoord0;
            uniform highp vec2 area;
            uniform highp vec2 box;
            uniform highp float radius;
            uniform highp float reach;
            uniform highp float inside;
            uniform highp float beat;
            uniform highp float heat;
            uniform highp float flow;
            uniform lowp vec4 inner;
            uniform lowp vec4 outer;
            uniform lowp float qt_Opacity;
            highp float hash(highp vec3 p) {
                p.z = mod(p.z, 256.0);
                p = fract(p * 0.1031);
                p += dot(p, p.zyx + 31.32);
                return fract((p.x + p.y) * p.z);
            }
            highp float noise(highp vec3 p) {
                highp vec3 i = floor(p);
                highp vec3 f = fract(p);
                f = f * f * (3.0 - 2.0 * f);
                return mix(mix(mix(hash(i), hash(i + vec3(1.0, 0.0, 0.0)), f.x),
                               mix(hash(i + vec3(0.0, 1.0, 0.0)), hash(i + vec3(1.0, 1.0, 0.0)), f.x), f.y),
                           mix(mix(hash(i + vec3(0.0, 0.0, 1.0)), hash(i + vec3(1.0, 0.0, 1.0)), f.x),
                               mix(hash(i + vec3(0.0, 1.0, 1.0)), hash(i + vec3(1.0, 1.0, 1.0)), f.x), f.y), f.z);
            }
            void main() {
                highp vec2 p = (qt_TexCoord0 - 0.5) * area;
                highp vec2 q = abs(p) - box + radius;
                highp vec2 corner = max(q, 0.0);
                highp float away = length(corner);
                highp float distance = away + min(max(q.x, q.y), 0.0) - radius; // from the edge, negative inside
                highp float out0 = max(distance, 0.0);
                highp float width = reach * (0.2 + 0.18 * beat);
                if (heat > 0.0) {
                    // The root of the flame at this place. Flames at the sides bend upwards
                    highp vec2 root = p - sign(p) * corner / max(away, 0.001) * out0 + vec2(0.0, 0.5 * out0);
                    highp float size = reach * 0.42;
                    highp float rise = out0 / reach * 1.5;
                    highp float tongue = 0.65 * noise(vec3(root / size, flow - rise))
                                       + 0.35 * noise(vec3(root / size * 2.1 + 17.0, 2.0 * (flow - rise)));
                    tongue = smoothstep(0.25, 0.8, tongue);
                    highp float flame = reach * (0.6 + 0.4 * beat) * (0.3 + (0.2 + 0.5 * heat) * tongue);
                    width = mix(width, flame, min(1.0, heat * 5.0));
                }
                highp float t = out0 / max(width, 0.001);
                highp float alpha = (1.0 - smoothstep(0.45, 1.0, t)) * smoothstep(-inside, 0.0, distance);
                gl_FragColor = vec4(mix(inner.rgb, outer.rgb, smoothstep(0.05, 0.75, t)), 1.0) * alpha * qt_Opacity;
            }"
    }
}
