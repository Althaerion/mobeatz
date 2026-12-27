.pragma library

// Texts of the pages of the trainings

// The ids are stored (TrainingInfo::kind), never change them
var kinds = [{ id: "grundlage", name: "Grundlage" }, { id: "intervall", name: "Intervall" },
             { id: "test", name: "Test" }, { id: "locker", name: "Locker" }]
var zoneNames = ["Locker", "Grundlage", "Ausdauer", "Schwelle", "Maximum"] // as HeartZones::name()

function kindName(id) {
    for (var i = 0; i < kinds.length; i++)
        if (kinds[i].id === id) return kinds[i].name
    return ""
}
var devices = [{ id: "crosstrainer", name: "Crosstrainer" }, { id: "laufband", name: "Laufband" },
               { id: "cycling", name: "Cycling" }] // TrainingInfo::device
function deviceName(id) {
    for (var i = 0; i < devices.length; i++)
        if (devices[i].id === id) return devices[i].name
    return devices[0].name
}
function duration(seconds) {
    function two(n) { return (n < 10 ? "0" : "") + n }
    var h = Math.floor(seconds / 3600), m = Math.floor(seconds / 60) % 60, s = seconds % 60
    return h > 0 ? h + ":" + two(m) + ":" + two(s) : m + ":" + two(s)
}
// Of TrainingResume.offer
function offer(training) {
    function time(date) { return date.getHours() + ":" + (date.getMinutes() < 10 ? "0" : "") + date.getMinutes() }
    if (training.id === undefined) return ""
    return time(training.start) + " bis " + time(training.end) + " Uhr, " + duration(training.seconds) + " trainiert"
           + (training.trainer ? "\n" + training.trainer : "")
}
function number(value, decimals) {
    return value === undefined || isNaN(value) ? "–" : value.toFixed(decimals || 0).replace(".", ",").replace("-", "−")
}
// Whole, with a real minus and no -0
function signed(value) {
    var whole = Math.round(value)
    return isNaN(value) ? "–" : (whole < 0 ? "−" : "") + Math.abs(whole)
}
