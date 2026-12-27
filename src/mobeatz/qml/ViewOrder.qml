pragma Singleton
import QtQuick 2.15
import Qt.labs.settings 1.0

// All views, and which of them the user wants to see in which order
QtObject {
    id: order

    // id: fixed name for stored settings, never change it. timeAxis: false for a view without one, then the frame
    // hides the button for it
    readonly property var views: [
        { id: "landscape", name: "Landschaft", source: "LandscapeView.qml" },
        { id: "orbit", name: "Orbit", source: "OrbitView.qml", timeAxis: false },
        { id: "poster", name: "Plakat", source: "PosterView.qml", timeAxis: false },
        { id: "core", name: "Kern", source: "CoreView.qml", timeAxis: false },
        { id: "mountains", name: "Gebirge", source: "MountainsView.qml", timeAxis: false },
        { id: "ladder", name: "Leiter", source: "LadderView.qml" },
        { id: "map", name: "Karte", source: "MapView.qml" },
        { id: "cycling", name: "Cycling", source: "CyclingView.qml", timeAxis: false }
    ]

    // Views the user has not sorted yet (new in this version) come last
    readonly property var sorted: {
        var known = stored.view_order.split(",")
        function place(view) {
            var i = known.indexOf(view.id)
            return i < 0 ? known.length + views.indexOf(view) : i
        }
        return views.slice().sort(function (a, b) { return place(a) - place(b) })
    }
    // Never empty: with nothing left all are shown
    readonly property var shown: {
        var hidden = stored.hidden_views.split(",")
        var rest = sorted.filter(function (view) { return hidden.indexOf(view.id) < 0 })
        return rest.length > 0 ? rest : sorted
    }

    function ids(list) { return list.map(function (view) { return view.id }) }
    function isShown(id) { return ids(shown).indexOf(id) >= 0 }
    // The last shown view stays
    function setShown(id, on) {
        var next = ids(sorted).filter(function (other) { return other === id ? on : isShown(other) })
        if (next.length > 0)
            stored.hidden_views = ids(sorted).filter(function (other) { return next.indexOf(other) < 0 }).join(",")
    }
    // step: -1 one place to the front, 1 to the back
    function move(id, step) {
        var all = ids(sorted), from = all.indexOf(id), to = from + step
        if (from < 0 || to < 0 || to >= all.length) return
        all.splice(to, 0, all.splice(from, 1)[0])
        stored.view_order = all.join(",")
    }

    readonly property Settings stored: Settings {
        category: "mobeatz"
        property string view_order
        property string hidden_views
    }
}
