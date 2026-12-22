import QtQuick 2.15

// Base of all views: what the frame hands over, and the time that glides along. A view reads values only from live
Item {
    id: view
    property Item frame // LiveFrame, set when the view is created
    property string viewId // from the list of views, for stored settings

    readonly property QtObject live: frame ? frame.live : null
    readonly property int timeWindow: frame ? frame.timeWindow : 300 // seconds, 0 for the whole training
    readonly property bool reducedMotion: frame ? frame.reducedMotion : false
    readonly property bool landscape: width > height

    // Keep texts inside these margins (screen edges, camera, system bars), backgrounds fill the whole view
    readonly property real marginLeft: Math.max(landscape ? 40 : 20, frame ? frame.insetLeft + 12 : 0)
    readonly property real marginRight: Math.max(landscape ? 40 : 20, frame ? frame.insetRight + 12 : 0)
    readonly property real marginTop: Math.max(12, frame ? frame.insetTop : 0)
    readonly property real marginBottom: Math.max(12, frame ? frame.insetBottom : 0)
    // Room of the buttons of the frame in the top right corner, measured from the edges of the view
    readonly property real controlsWidth: frame ? frame.controlsWidth : 0
    readonly property real controlsHeight: frame ? frame.controlsHeight : 0
    // The same with every button and the badge, whether they are visible or not: what lies below this never moves
    readonly property real controlsRoom: Math.max(8, frame ? frame.insetTop : 0) + (landscape ? 142 : 86)

    // For a view without a PlanPanel: its field of the time shows the time left in the section, and below it the target
    // and what comes next (standard and standardText of the MetricField)
    readonly property bool inPlan: live !== null && live.plan !== null && live.plan.started
    readonly property string timeMetric: inPlan ? "planRemaining" : "elapsed"
    readonly property string timeText: inPlan ? live.plan.target + ", dann " + live.plan.nextTarget : ""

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
    Component.onCompleted: { shownSeconds = live ? live.seconds : 0; lastTick = Date.now(); ready = true }
    // For animations of values: without one a view appears with the current values instead of moving there
    property bool ready: false
    readonly property bool animated: ready && !reducedMotion
}
