import QtQuick 2.15
import "."

// Base of all views: what the frame hands over, and the time that glides along. A view reads values only from live
Item {
    id: view
    property Item frame // LiveFrame, set when the view is created
    property string viewId // from the list of views, for stored settings

    readonly property QtObject live: frame ? frame.live : null
    readonly property int timeWindow: frame ? frame.timeWindow : 300 // seconds, 0 for the whole training
    readonly property bool reducedMotion: frame ? frame.reducedMotion : false
    readonly property bool landscape: frame ? frame.landscape : width > height // of the screen, also with the extra fields below
    property color topColor: Style.ground // behind the status bar
    readonly property bool pulseEffect: frame === null || frame.fieldEditor.effect(viewId) // PulseGlow of the view reads it

    // Keep texts inside these margins (screen edges, camera, system bars), backgrounds fill the whole view
    readonly property real marginLeft: Math.max(landscape ? 40 : 20, frame ? frame.insetLeft + 12 : 0)
    readonly property real marginRight: Math.max(landscape ? 40 : 20, frame ? frame.insetRight + 12 : 0)
    readonly property real marginTop: Math.max(12, frame ? frame.insetTop : 0)
    readonly property real marginBottom: extended ? 8 : Math.max(12, frame ? frame.insetBottom : 0)
    // Two more display fields stand below the view (ExtraFields), the view is less high then. They stand on this color
    readonly property bool extended: frame !== null && frame.fieldEditor.extended(viewId, landscape)
    property color extraGround: topColor
    property color extraInk: Style.inkOn(extraGround)
    property color extraDimInk: extraInk
    property string extraFamily: Style.numberFont
    property bool extraOutside: false // the second one ends at the right edge
    property var extraBoxes: [] // two colors: every one stands in a box
    // Room of the buttons of the frame in the top right corner, measured from the edges of the view
    readonly property real controlsWidth: frame ? frame.controlsWidth : 0
    readonly property real upperControlsWidth: frame ? frame.upperControlsWidth : 0 // landscape: down to 48 below marginTop
    // From the top, with the badge whether it is visible or not: what lies below this never moves
    readonly property real controlsRoom: frame ? frame.controlsHeight : 0

    // For a view without a PlanPanel: its field of the time shows the time left in the section, and below it the target
    // and what comes next (standard and standardText of the MetricField)
    readonly property bool inPlan: live !== null && live.plan !== null && live.plan.started
    readonly property string timeMetric: inPlan ? "planRemaining" : "elapsed"
    readonly property string timeText: inPlan ? live.plan.target + ", dann " + live.plan.nextTarget : ""

    // The earlier training that runs along (Vorlage), and what the fields of watts and efficiency say about it
    readonly property QtObject templateTraining: live ? live.templateTraining : null
    readonly property bool withTemplate: templateTraining !== null && templateTraining.active
    readonly property string powerText: gapText("templateGap", function (gap) {
        return gap === "0" ? "Watt wie die Vorlage" : "Watt, " + gap + " zur Vorlage"
    })
    readonly property string efficiencyText: gapText("templateEfficiency", function (gap) { return "Effizienz " + gap + " %" })
    function gapText(id, write) {
        var gap = live ? live.metric(id) : null
        return gap && gap.offered && gap.available ? write(gap.text) : ""
    }

    // The pieces of a course (points of second and value) between its gaps, each point where place(second, value) puts it
    function pieces(points, place) {
        var all = [], piece = []
        for (var i = 0; i <= points.length; i++) {
            if (i < points.length && !isNaN(points[i].y)) {
                piece.push(place(points[i].x, points[i].y))
            } else { // a gap or the end
                if (piece.length > 1) all.push(piece)
                piece = []
            }
        }
        return all
    }

    // The second of the training shown now. Runs smoothly behind live.seconds and arrives with the next value
    property real shownSeconds: 0
    property bool gliding: true // false: the view does not show it, saves 60 pictures a second
    // Time in ms until the next value, for animations of values that belong to the curve
    property int tick: 1000
    property double lastTick: 0

    function follow() {
        var now = Date.now()
        tick = Math.max(100, Math.min(1200, now - lastTick))
        lastTick = now
        glide.stop()
        var target = live ? live.seconds : 0
        if (reducedMotion || !gliding || target < shownSeconds || target - shownSeconds > 60) {
            shownSeconds = target
        } else {
            glide.to = target
            glide.duration = tick
            glide.start()
        }
    }

    NumberAnimation { id: glide; target: view; property: "shownSeconds" }
    Connections {
        target: view.live
        function onSecondsChanged() { view.follow() }
    }
    property bool alive: true // see Later
    Component.onDestruction: alive = false
    Component.onCompleted: { shownSeconds = live ? live.seconds : 0; lastTick = Date.now(); ready = true }
    // For animations of values: without one a view appears with the current values instead of moving there
    property bool ready: false
    readonly property bool animated: ready && !reducedMotion
}
