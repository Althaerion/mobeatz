import QtQuick 2.15
import Qt.labs.settings 1.0
import "."

// Configuration of a view, the same for all views: its display fields and its effect of the pulse. A long press on a
// MetricField or "Mehr" opens it: the view becomes smaller and a panel with "Fertig" appears beside it, so that nothing covers a field. A tap selects a
// field, a tap on a second one swaps both, the panel leads to the list of metrics
Item {
    id: editor
    property Item frame // LiveFrame
    property bool active: false
    property Item selected: null // MetricField
    property Item host: null // LiveView with the fields being changed
    property bool picking: false

    readonly property bool landscape: width > height
    // Size and place of the view: between the camera or status bar and the panel, the whole screen while there is none
    readonly property real viewScale: 1 - opened * (landscape ? (frame.insetLeft + panel.width) / Math.max(1, width)
                                                              : (frame.insetTop + panel.height) / Math.max(1, height))
    readonly property real viewX: landscape ? frame.insetLeft * opened : width * (1 - viewScale) / 2
    readonly property real viewY: landscape ? height * (1 - viewScale) / 2 : frame.insetTop * opened
    property real opened: active ? 1 : 0
    Behavior on opened { enabled: !editor.frame.reducedMotion; NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }

    // ---- Assignments: one JSON object {field: metric} for each view and orientation, only what is not standard
    Settings { id: store; category: "mobeatz/fields" }
    property int revision: 0 // makes bindings read again
    readonly property var changes: host ? assignments(host) : ({})

    function key(host) { return keyOf(host.viewId, host.landscape) }
    function keyOf(viewId, landscape) { return viewId + (landscape ? "/landscape" : "/portrait") }
    function read(key) { return store.value(key, ViewOrder.factory[key.slice(key.lastIndexOf("/") + 1)]) }

    // ---- Two more fields below the view (ExtraFields), stored next to the assignments. Off until the user wants them
    readonly property bool hostExtended: host !== null && host.extended
    function extended(viewId, landscape) {
        revision
        return String(read(keyOf(viewId, landscape) + "_extra")) === "true"
    }
    function toggleExtra() {
        selected = null // it may be one of them
        store.setValue(key(host) + "_extra", !hostExtended)
        revision++
    }

    // ---- The effect of the pulse (PulseGlow): one switch for each view and both orientations, on until the user says no
    readonly property bool hostEffect: host === null || effect(host.viewId)
    function effect(viewId) {
        revision
        return String(read(viewId + "/effect")) === "true"
    }
    function toggleEffect() {
        store.setValue(host.viewId + "/effect", !hostEffect)
        revision++
    }

    function assignments(host) {
        revision
        try {
            var stored = JSON.parse(read(key(host)))
            return stored !== null && typeof stored === "object" ? stored : {}
        } catch (error) {
            return {}
        }
    }
    function save(host, all) {
        store.setValue(key(host), JSON.stringify(all))
        revision++
    }
    // The metric the user has given to a field. It may be unknown, stored by another version of the app
    function assigned(field) { return String(assignments(field.host)[field.name] || "") }
    function assign(field, metricId) {
        var all = Object.assign({}, assignments(field.host))
        if (metricId === field.standard) delete all[field.name]
        else all[field.name] = metricId
        save(field.host, all)
    }

    // ---- Operation, called by the fields
    function open(field) {
        if (active) {
            tap(field)
            return
        }
        show(field.host, field)
    }
    function show(view, field) { // field is null without one, as from "Mehr"
        host = view
        selected = field
        active = true
        forceActiveFocus()
    }
    function tap(field) {
        if (!active) {
            if (field.metricId === "elapsed") frame.timeClicked()
            return
        }
        if (selected === null || selected === field) {
            selected = selected ? null : field
            return
        }
        var first = selected.metricId, second = field.metricId
        assign(selected, second)
        assign(field, first)
        selected = null
    }
    function close() {
        picking = false
        selected = null
        active = false
        focus = false
    }
    function choose(metricId) {
        if (selected) assign(selected, metricId)
        picking = false
        selected = null
    }
    // Another orientation has other assignments
    onLandscapeChanged: { picking = false; selected = null }

    Keys.onPressed: if (active && (event.key === Qt.Key_Back || event.key === Qt.Key_Escape)) event.accepted = true
    Keys.onReleased: {
        if (!active || (event.key !== Qt.Key_Back && event.key !== Qt.Key_Escape)) return
        event.accepted = true
        if (picking) picking = false
        else close()
    }

    Rectangle {
        id: panel
        objectName: "fieldPanel"
        visible: editor.active
        color: Style.ground
        width: editor.landscape ? 248 + editor.frame.insetRight : parent.width
        height: editor.landscape ? parent.height : content.height + 32 + editor.frame.insetBottom
        anchors { right: parent.right; bottom: parent.bottom }
        MouseArea { anchors.fill: parent }

        Column {
            id: content
            x: 20
            y: editor.landscape ? Math.max(8, editor.frame.insetTop) : 16
            width: panel.width - 40 - (editor.landscape ? editor.frame.insetRight : 0)
            spacing: editor.landscape ? 8 : 12 // landscape is low for all buttons
            Text {
                objectName: "panelTitle"
                width: parent.width; height: 28
                verticalAlignment: Text.AlignVCenter
                text: editor.selected && editor.selected.metric ? editor.selected.metric.name : "Anzeigefelder"
                color: Style.text
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: 12
                font { family: Style.numberFont; pixelSize: 22 }
            }
            Text {
                width: parent.width; height: editor.landscape ? 66 : 44 // the same for both texts
                text: editor.selected ? "Tippe auf ein zweites Feld, um beide zu tauschen, oder wähle einen Messwert."
                                      : "Tippe auf ein Feld, um es zu ändern."
                color: Style.dimText
                wrapMode: Text.WordWrap
                fontSizeMode: Text.Fit
                minimumPixelSize: 12
                font { family: Style.textFont; pixelSize: 17 }
            }
            Grid {
                id: actions
                width: parent.width
                columns: editor.landscape ? 1 : 2
                spacing: editor.landscape ? 6 : 8
                readonly property real buttonWidth: (width - (columns - 1) * spacing) / columns
                FrameButton {
                    objectName: "pickButton"
                    width: actions.buttonWidth
                    enabled: editor.selected !== null
                    opacity: enabled ? 1 : 0.45
                    text: "Messwert wählen"
                    fill: Style.card
                    onClicked: editor.picking = true
                }
                FrameButton {
                    objectName: "resetButton"
                    width: actions.buttonWidth
                    enabled: editor.selected ? editor.changes[editor.selected.name] !== undefined
                                             : Object.keys(editor.changes).length > 0
                    opacity: enabled ? 1 : 0.45
                    text: editor.selected ? "Feld zurücksetzen" : "Alle zurücksetzen"
                    fill: Style.card
                    onClicked: editor.selected ? editor.assign(editor.selected, editor.selected.standard)
                                               : editor.save(editor.host, {})
                }
                FrameButton {
                    objectName: "extraButton"
                    width: actions.buttonWidth
                    text: editor.hostExtended ? "Zwei Felder weniger" : "Zwei Felder mehr"
                    fill: Style.card
                    onClicked: editor.toggleExtra()
                }
                FrameButton {
                    objectName: "effectButton"
                    width: actions.buttonWidth
                    text: editor.hostEffect ? "Puls-Effekt: an" : "Puls-Effekt: aus"
                    fill: Style.card
                    onClicked: editor.toggleEffect()
                }
                FrameButton {
                    objectName: "doneButton"
                    width: actions.buttonWidth
                    text: "Fertig"
                    fill: Style.accent; ink: Style.ink
                    onClicked: editor.close()
                }
            }
        }
    }

    Loader {
        anchors.fill: parent
        active: editor.picking
        sourceComponent: MetricPicker {
            live: editor.frame.live
            current: editor.selected ? editor.selected.metricId : ""
            insetLeft: editor.frame.insetLeft; insetRight: editor.frame.insetRight
            insetTop: editor.frame.insetTop; insetBottom: editor.frame.insetBottom
            onChosen: editor.choose(metricId)
            onCanceled: editor.picking = false
        }
    }
}
