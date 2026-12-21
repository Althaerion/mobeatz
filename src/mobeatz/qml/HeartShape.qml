import QtQuick 2.15
import QtQuick.Shapes 1.15

// Heart of the prototype
Item {
    id: heart
    property color color: "#c8465a"
    readonly property real r: width / 2.4
    height: width

    Shape {
        anchors.fill: parent
        layer.enabled: true
        layer.samples: 4
        layer.smooth: true
        ShapePath {
            fillColor: heart.color
            strokeWidth: -1
            startX: heart.width / 2; startY: heart.height / 2 + 0.95 * heart.r
            PathCubic { relativeX: -0.45 * heart.r; relativeY: -1.9 * heart.r; relativeControl1X: -1.5 * heart.r; relativeControl1Y: -1.05 * heart.r; relativeControl2X: -heart.r; relativeControl2Y: -2 * heart.r }
            PathCubic { relativeX: 0.45 * heart.r; relativeY: 0.4 * heart.r; relativeControl1X: 0.25 * heart.r; relativeControl1Y: 0.03 * heart.r; relativeControl2X: 0.4 * heart.r; relativeControl2Y: 0.2 * heart.r }
            PathCubic { relativeX: 0.45 * heart.r; relativeY: -0.4 * heart.r; relativeControl1X: 0.05 * heart.r; relativeControl1Y: -0.2 * heart.r; relativeControl2X: 0.2 * heart.r; relativeControl2Y: -0.37 * heart.r }
            PathCubic { relativeX: -0.45 * heart.r; relativeY: 1.9 * heart.r; relativeControl1X: 0.55 * heart.r; relativeControl1Y: -0.1 * heart.r; relativeControl2X: 1.05 * heart.r; relativeControl2Y: 0.85 * heart.r }
        }
    }
}
