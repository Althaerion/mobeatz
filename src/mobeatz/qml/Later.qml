pragma Singleton
import QtQuick 2.15

// Qt.callLater for the functions of a LiveView. A view can be unloaded before its turn comes, for example when Cycling
// takes the place of a view that has just begun. Qt would still call the function then, and the app can crash
QtObject {
    id: later
    property var waiting: [] // [view, name of the function], each only once

    function run(view, name) {
        if (!waiting.some(function (job) { return job[0] === view && job[1] === name })) waiting.push([view, name])
        Qt.callLater(work)
    }
    function work() {
        var jobs = waiting
        waiting = []
        jobs.forEach(function (job) { if (job[0] && job[0].alive) job[0][job[1]]() })
    }
}
