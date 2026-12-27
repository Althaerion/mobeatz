import QtQuick 2.15

// Beats in time with the pulse. beat goes from 0 to 1 twice per heartbeat, a strong and a weak stroke
Item {
    id: heartBeat
    property real heart: 0 // bpm, 0 or NaN without a pulse
    property bool active: true
    readonly property real beat: Math.pow(Math.max(0, 1 - phase * 2.6), 2)
                                 + 0.45 * Math.pow(Math.max(0, 1 - Math.abs(phase - 0.3) * 7), 2)

    // One soft swell in the same time, 0 to 1. For large things, the two strokes would be restless there
    readonly property real swell: phase < 0.45 ? Math.sin(phase / 0.45 * Math.PI) : 0

    property real phase: 1
    readonly property bool beating: active && visible && heart > 0
    onBeatingChanged: {
        if (beating) {
            next()
        } else {
            stroke.stop()
            rest.stop()
            phase = 1
        }
    }
    Component.onCompleted: if (beating) next()

    // One beat at a time: each takes the pulse of its start
    function next() {
        stroke.duration = 60000 / heart * stroke.to
        rest.interval = 60000 / heart * (1 - stroke.to)
        stroke.restart()
    }

    // Only the strokes are animated. In the rest between them nothing has to be drawn
    NumberAnimation {
        id: stroke
        target: heartBeat
        property: "phase"
        from: 0; to: 0.45
        onFinished: if (beating) rest.start()
    }
    Timer {
        id: rest
        onTriggered: heartBeat.next()
    }
}
