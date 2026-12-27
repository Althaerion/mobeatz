import QtQuick 2.15
import QtQuick.Shapes 1.15
import "."

// Plakat: a huge pulse on the color of its zone. In the zones 4 and 5 flames rise behind the texts
LiveView {
    id: view
    objectName: "posterView"
    gliding: false

    // Without a pulse, then the zones 1 to 5
    readonly property var papers: ["#d3d3cd", "#bfe3f2", "#8fdc7c", "#ffd91f", "#ff7a1f", "#ff2f3f"]
    readonly property color ink: "#111111"

    readonly property QtObject heart: live ? live.metric("heart") : null
    readonly property bool beating: heart !== null && heart.available
    property color paper: Style.zoneColor(papers, live ? live.zone : 0, heart ? heart.value : 0, live ? live.zoneLimits : [])
    Behavior on paper { enabled: view.animated; ColorAnimation { duration: 800 } }

    // ---- The flames: low in zone 4, in zone 5 higher the farther the pulse is above its limit
    readonly property int zone: beating ? live.zone : 0
    readonly property bool burning: pulseEffect && zone > 3
    readonly property real flameTop: {
        if (zone < 5) return 0.2
        var from = live.zoneLimits[4], to = live.zoneLimits[5]
        return 0.465 + 0.275 * Math.max(0, Math.min(1, (heart.value - from) / Math.max(1, to - from)))
    }
    readonly property var flameColors: zone > 4 ? ["#ff6a2a", "#ff9a2e", "#ffc93f"] : ["#ff9433", "#ffb347"]

    topColor: paper
    extraGround: burning ? flameColors[flameColors.length - 1] : paper // the front flames reach the bottom
    extraInk: ink
    extraFamily: Style.posterFont

    // Of the font, in parts of its size
    readonly property real digitHeight: 0.9
    readonly property real threeDigits: widest.advanceWidth / widest.font.pixelSize
    TextMetrics { id: widest; font { family: Style.posterFont; pixelSize: 100 } text: "188" } // more than 199 becomes a little smaller

    // Landscape: the pulse on the left, the rest in a column. Portrait: one below the other
    readonly property real columnX: landscape ? Math.min(Math.max(width * 0.665, marginLeft + width * 0.6), width - timeRight - (inPlan ? 116 : 80)) : marginLeft // with a plan room for its targets
    // Landscape: the time is left of the buttons and of the badge under them
    readonly property real timeRight: landscape ? controlsWidth + 8 : marginRight
    readonly property real columnWidth: width - marginRight - columnX
    readonly property real pulseTop: landscape ? marginTop : controlsRoom + height * 0.02
    readonly property real pulseSize: landscape ? Math.min((columnX - 24 - marginLeft) / threeDigits, (height - marginTop - marginBottom) / digitHeight)
                                                : Math.min((width - marginLeft - marginRight) / threeDigits, height * 0.36)

    Rectangle {
        anchors.fill: parent
        color: view.paper
    }
    PosterFlames {
        anchors.fill: parent
        visible: opacity > 0
        opacity: view.burning ? 1 : 0
        Behavior on opacity { enabled: view.animated; NumberAnimation { duration: 400 } }
        colors: view.flameColors
        tall: view.flameTop
        Behavior on tall { enabled: view.animated; NumberAnimation { duration: 800 } }
        swell: heartBeat.swell
        still: view.reducedMotion
        landscape: view.landscape
    }
    Rectangle { // how much of the section is over
        objectName: "sectionProgress"
        visible: view.inPlan
        width: view.inPlan ? parent.width * view.live.plan.progress : 0
        height: view.frame ? view.frame.height : parent.height // also over the extra fields below
        color: "#11000000" // darker takes the texts below a contrast of 4.5 on red
    }

    HeartBeat {
        id: heartBeat
        objectName: "heartBeat"
        heart: view.beating ? view.heart.value : 0
        active: !view.reducedMotion
    }
    // Drawn as an outline: letters of this size out of the glyph texture of Text have dents
    Shape {
        id: pulse
        objectName: "pulse"
        property string text: view.heart ? view.heart.text : "–"
        property color color: view.ink
        readonly property real size: Math.min(view.pulseSize, width / shownText.advanceWidth * shownText.font.pixelSize)
        readonly property real contentWidth: shownText.advanceWidth / shownText.font.pixelSize * size
        x: view.marginLeft
        y: view.landscape ? (view.height - height) / 2 : view.pulseTop
        width: view.pulseSize * view.threeDigits
        height: view.pulseSize * view.digitHeight
        scale: 1 + 0.012 * heartBeat.beat
        layer.enabled: true // drawn once per number, a beat only scales the picture
        layer.samples: 4
        layer.smooth: true
        Accessible.role: Accessible.StaticText
        Accessible.name: "Puls: " + text

        TextMetrics { id: shownText; font { family: Style.posterFont; pixelSize: 1000 } text: pulse.text }
        ShapePath {
            fillColor: pulse.color
            strokeWidth: -1
            PathText {
                // Its place is that of the ink, not of the line of text
                readonly property rect ink: Qt.rect(shownText.tightBoundingRect.x / 1000, shownText.tightBoundingRect.y / 1000, 0, 0)
                x: (view.landscape ? 0 : (pulse.width - pulse.contentWidth) / 2) + ink.x * pulse.size
                y: pulse.height / 2 + (0.43 + ink.y) * pulse.size // digits are 0.86 high
                text: pulse.text
                font { family: Style.posterFont; pixelSize: pulse.size }
            }
        }
    }

    Text {
        id: zoneName
        objectName: "zoneName"
        x: view.columnX
        y: view.landscape ? view.marginTop : pulse.y + pulse.height + view.height * 0.03
        width: view.landscape ? view.width - view.upperControlsWidth - 8 - x : view.columnWidth * 0.56
        height: view.landscape ? 48 : view.height * 0.062
        verticalAlignment: Text.AlignVCenter
        text: view.beating ? view.live.zoneName : "kein Puls"
        color: view.ink
        font { family: Style.posterFont; pixelSize: height }
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: 20
    }

    // ---- Display fields
    MetricField { // time left of the section, without a plan the time of the training
        id: time
        objectName: "fieldTime"
        host: view; name: "time"; standard: view.timeMetric; standardText: view.timeText
        x: view.landscape ? view.columnX : zoneName.x + zoneName.width + 12
        y: view.landscape ? Math.max(view.height * 0.23, zoneName.y + zoneName.height + 4) : zoneName.y
        width: view.width - x - view.timeRight
        size: view.landscape ? 40 : zoneName.height
        standardLabel: false
        family: Style.posterFont
        alignment: view.landscape ? Text.AlignLeft : Text.AlignRight
        ink: view.ink
    }
    Repeater {
        model: ["power", "cadence", "resistance", "efficiency"]
        MetricField {
            objectName: "field" + index
            host: view; name: "value" + (index + 1); standard: modelData
            readonly property real firstRow: view.landscape ? Math.max(time.y + Math.max(40 + 24, time.height + 6), view.controlsRoom + 4) : zoneName.y + zoneName.height + 36
            readonly property real rowSpace: (view.height - view.marginBottom - firstRow + 14) / 2 // of a row with the gap below
            readonly property real step: Math.min(rowSpace, size + 32 + view.height * 0.045)
            x: view.columnX + index % 2 * (view.columnWidth + 14) / 2
            y: firstRow + Math.floor(index / 2) * step
            width: (view.columnWidth - 14) / 2
            size: Math.min(rowSpace - 14 - 32, view.landscape ? view.height * 0.18 : view.height * 0.12)
            labelSize: 20
            labelGap: 6
            family: Style.posterFont
            ink: view.ink
        }
    }
}
