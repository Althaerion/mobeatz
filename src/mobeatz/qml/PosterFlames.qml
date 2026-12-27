import QtQuick 2.15

// Flames of Plakat: flat colors, one layer in front of the other, rising from the bottom. Each layer is one mesh that
// the graphics chip bends into the outline, for a new picture only a few numbers change
Item {
    id: flames
    objectName: "flames"
    property var colors: ["#ff6a2a", "#ff9a2e", "#ffc93f"] // from the back to the front
    property real tall: 0.2 // the highest flames, in parts of the height
    property real swell: 0 // 0 to 1, of the heart
    property bool still: false // reduced motion
    property bool landscape: false

    readonly property int across: (landscape ? 9 : 5) + 2 // one more at each side

    // 30 pictures a second. After 50 pi all flames are back at their start
    property real flow: 0
    Timer {
        interval: 33
        repeat: true
        running: flames.visible && !flames.still && Qt.application.state >= Qt.ApplicationInactive
        property double last: 0
        onRunningChanged: last = Date.now()
        onTriggered: {
            var now = Date.now()
            flames.flow = (flames.flow + Math.max(0, Math.min(0.1, (now - last) / 1000))) % (50 * Math.PI)
            last = now
        }
    }

    Repeater {
        model: flames.colors.length
        ShaderEffect {
            anchors.fill: parent
            blending: true
            property size area: Qt.size(width, height)
            property real across: flames.across
            property real depth: index
            property real reach: height * flames.tall * (1 - index * 0.27) * (1 + 0.1 * (flames.still ? 0 : flames.swell))
            property real time: flames.still ? 0 : flames.flow * (0.9 + 0.2 * index)
            property real sway: flames.still ? 0 : 1
            property color fill: flames.colors[index] || "transparent"
            mesh: GridMesh { resolution: Qt.size(flames.across * 16, 2) }
            // Row 0 is a soft edge outside the outline, row 1 the outline, row 2 the bottom
            vertexShader: "
                uniform highp mat4 qt_Matrix;
                attribute highp vec4 qt_Vertex;
                attribute highp vec2 qt_MultiTexCoord0;
                uniform highp vec2 area;
                uniform highp float across;
                uniform highp float depth;
                uniform highp float reach;
                uniform highp float time;
                uniform highp float sway;
                varying lowp float cover;
                void main() {
                    highp float along = qt_MultiTexCoord0.x * across;
                    highp float number = min(floor(along + 0.001), across - 1.0);
                    highp float t = clamp(along - number, 0.0, 1.0);
                    highp float k = number - 1.0 + depth * 0.5;
                    highp float wide = area.x / (across - 2.0);
                    highp float chance = fract(sin((k * 3.0 + depth * 9.0 + 2.0) * 127.1 + 11.7) * 43758.5453);
                    highp float high = reach * (0.62 + 0.38 * chance + 0.12 * sin(time * 2.0 + k * 2.4));
                    highp float lean = sway * sin(time * 1.6 + k) * wide * 0.14;
                    highp float x = k * wide;
                    highp float y = area.y;
                    highp vec2 tip = vec2(x + wide * 0.45 + lean, y - high);
                    highp vec2 a = vec2(x, y - high * 0.3);
                    highp vec2 b = vec2(x + wide * 0.05, y - high * 0.6);
                    highp vec2 c = vec2(x + wide * 0.55 + lean, y - high * 0.62);
                    highp vec2 d = tip;
                    highp float s = t * 2.0;
                    if (t > 0.5) {
                        a = tip;
                        b = vec2(x + wide * 0.85 + lean * 0.5, y - high * 0.72);
                        c = vec2(x + wide * 0.98, y - high * 0.5);
                        d = vec2(x + wide, y - high * 0.3);
                        s -= 1.0;
                    }
                    highp float r = 1.0 - s;
                    highp vec2 place = r * r * r * a + 3.0 * r * r * s * b + 3.0 * r * s * s * c + s * s * s * d;
                    highp float row = qt_MultiTexCoord0.y * 2.0;
                    cover = 1.0;
                    if (row > 1.5) {
                        place.y = area.y;
                    } else if (row < 0.5) {
                        highp vec2 way = r * r * (b - a) + 2.0 * r * s * (c - b) + s * s * (d - c);
                        place += vec2(way.y, -way.x) / max(length(way), 0.001) * 1.2;
                        cover = 0.0;
                    }
                    gl_Position = qt_Matrix * vec4(place, 0.0, 1.0);
                }"
            fragmentShader: "
                varying lowp float cover;
                uniform lowp vec4 fill;
                uniform lowp float qt_Opacity;
                void main() {
                    gl_FragColor = fill * cover * qt_Opacity;
                }"
        }
    }
}
