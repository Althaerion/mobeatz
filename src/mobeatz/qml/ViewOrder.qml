pragma Singleton
import QtQuick 2.15
import Qt.labs.settings 1.0

// The designs, and the views the user has made of them: in which order, and which of them are shown
QtObject {
    id: order

    // id: fixed name for stored settings and for the picture previews/<id>.png, never change it, no "-" in it.
    // timeAxis: false for a design without one, then the frame hides the button for it
    readonly property var designs: [
        { id: "landscape", name: "Landschaft", source: "LandscapeView.qml" },
        { id: "orbit", name: "Orbit", source: "OrbitView.qml", timeAxis: false },
        { id: "poster", name: "Plakat", source: "PosterView.qml", timeAxis: false },
        { id: "core", name: "Kern", source: "CoreView.qml", timeAxis: false },
        { id: "mountains", name: "Gebirge", source: "MountainsView.qml", timeAxis: false },
        { id: "ladder", name: "Leiter", source: "LadderView.qml" },
        { id: "map", name: "Karte", source: "MapView.qml" },
        { id: "cycling", name: "Cycling", source: "CyclingView.qml", timeAxis: false },
        { id: "comic", name: "Comic", source: "ComicView.qml", timeAxis: false },
        { id: "horizont", name: "Horizont", source: "HorizonView.qml", timeAxis: false }
    ]

    // What the user can set for each view (FieldEditor), and how it is until then. Stored below the id of the view
    readonly property var factory: ({ landscape: "{}", portrait: "{}", landscape_extra: false, portrait_extra: false, effect: true })

    // A view is one use of a design. The first one has the id of the design, the others "poster-2", "poster-3" and so
    // on. null for an id that means nothing
    function view(id) {
        var dash = id.indexOf("-"), number = dash < 0 ? 1 : parseInt(id.slice(dash + 1), 10)
        if (dash >= 0 && (!(number >= 2) || String(number) !== id.slice(dash + 1))) return null
        var design = designs.filter(function (design) { return design.id === (dash < 0 ? id : id.slice(0, dash)) })[0]
        return design ? { id: id, design: design.id, name: design.name + (number > 1 ? " " + number : ""),
                          source: design.source, timeAxis: design.timeAxis } : null
    }

    // Designs the user has not sorted yet (new in this version) come last, unless the user has removed them: then
    // stored.view_order has "-poster". Never empty
    readonly property var sorted: {
        var known = stored.view_order.split(","), all = []
        function take(id) {
            var next = view(id)
            if (next && ids(all).indexOf(id) < 0) all.push(next)
        }
        known.forEach(take)
        designs.forEach(function (design) { if (known.indexOf("-" + design.id) < 0) take(design.id) })
        return all.length > 0 ? all : designs.map(function (design) { return view(design.id) })
    }
    // Never empty: with nothing left all are shown
    readonly property var shown: {
        var hidden = stored.hidden_views.split(",")
        var rest = sorted.filter(function (view) { return hidden.indexOf(view.id) < 0 })
        return rest.length > 0 ? rest : sorted
    }

    function ids(list) { return list.map(function (view) { return view.id }) }
    function isShown(id) { return ids(shown).indexOf(id) >= 0 }
    function has(design) { return sorted.some(function (view) { return view.design === design }) }
    // Id of the first shown view of this design, "" without one
    function firstShown(design) { return ids(shown.filter(function (view) { return view.design === design }))[0] || "" }
    // The last shown view stays
    function setShown(id, on) {
        var next = ids(sorted).filter(function (other) { return other === id ? on : isShown(other) })
        if (next.length > 0)
            write("hidden_views", ids(sorted).filter(function (other) { return next.indexOf(other) < 0 }))
    }
    // step: -1 one place to the front, 1 to the back
    function move(id, step) {
        var all = ids(sorted), from = all.indexOf(id), to = from + step
        if (from < 0 || to < 0 || to >= all.length) return
        all.splice(to, 0, all.splice(from, 1)[0])
        store(all)
    }
    function store(all) {
        var removed = ids(designs).filter(function (id) { return all.indexOf(id) < 0 })
        write("view_order", all.concat(removed.map(function (id) { return "-" + id })))
    }

    // Another view of this design at the end, as from the factory. Returns its id
    function add(design) {
        var all = ids(sorted), number = 1, id = design
        while (all.indexOf(id) >= 0) id = design + "-" + ++number
        writeSettings(id, factory)
        unhide(id)
        store(all.concat(id))
        return id
    }

    // Takes a view off the list. Returns what putBack() needs to undo it: its settings are gone, because the next view
    // of the design gets the same id. The last shown view stays (null)
    function canRemove(id) { return !isShown(id) || shown.length > 1 }
    function remove(id) {
        var all = ids(sorted), place = all.indexOf(id), values = {}
        if (place < 0 || !canRemove(id)) return null
        for (var key in factory) values[key] = fields.value(id + "/" + key, factory[key])
        var removed = { id: id, design: sorted[place].design, name: sorted[place].name, place: place, shown: isShown(id), values: values }
        all.splice(place, 1)
        store(all)
        unhide(id)
        writeSettings(id, factory)
        return removed
    }
    function putBack(removed) {
        var all = ids(sorted)
        if (all.indexOf(removed.id) >= 0) return
        writeSettings(removed.id, removed.values)
        all.splice(removed.place, 0, removed.id)
        store(all)
        setShown(removed.id, removed.shown)
    }

    function unhide(id) {
        write("hidden_views", stored.hidden_views.split(",").filter(function (other) { return other !== id }))
    }
    // The property alone is stored half a second later. An app that ends in between would keep the view without its settings
    function write(key, ids) {
        stored[key] = ids.join(",")
        stored.setValue(key, stored[key])
    }
    function writeSettings(id, values) {
        for (var key in factory) fields.setValue(id + "/" + key, values[key])
    }

    readonly property Settings stored: Settings {
        category: "mobeatz"
        property string view_order
        property string hidden_views
    }
    readonly property Settings fields: Settings { category: "mobeatz/fields" }
}
