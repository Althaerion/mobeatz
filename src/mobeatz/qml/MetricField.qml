import QtQuick 2.15
import "."
import "trainingtext.js" as Texts

// Display field: value and name of one metric. Every number in a view is such a field. The view gives it a name and
// the standard metric, a long press opens the FieldEditor to assign another one. The view also sets width, size and
// colors; long values and names shrink to the width
Item {
    id: field
    property Item host // the LiveView
    property string name // of the field, fixed for stored settings, unique in the view: never change it
    property string standard // the metric it shows until the user assigns another

    readonly property Item editor: host && host.frame ? host.frame.fieldEditor : null
    readonly property QtObject live: host ? host.live : null
    readonly property string metricId: {
        var id = editor ? editor.assigned(field) : ""
        var given = id !== "" && live ? live.metric(id) : null
        return given && given.offered ? id : standard
    }
    readonly property bool configuring: editor !== null && editor.active
    readonly property bool selected: configuring && editor.selected === field
    property real size: 40 // of the digits
    property real labelSize: 15
    property real labelGap: 0 // for big digits: a comma reaches below them
    property string standardText // instead of the name of the standard metric
    property string family: Style.numberFont
    property bool standardLabel: true // false: the standard metric needs no name here, all others show it
    property color ink: "#ffffff"
    property color labelInk: ink
    property int alignment: Text.AlignLeft

    readonly property QtObject metric: live ? live.metric(metricId) : null
    readonly property bool available: metric !== null && metric.available
    readonly property string text: metric ? metric.text : "–"

    // The time of the training says how much of the chosen duration is left (Zielzeit)
    readonly property QtObject target: metricId === "elapsed" && live && live.targetTime && live.targetTime.minutes > 0 ? live.targetTime : null
    readonly property string targetText: !target ? "" : target.remaining > 0 ? "noch " + Texts.duration(target.remaining)
                                                                             : target.minutes + " min geschafft"

    readonly property real numberWidth: number.contentWidth
    height: number.height + (label.visible ? labelGap + label.height : 0) + (target ? 8 : 0)

    visible: configuring || metric === null || metric.offered

    Accessible.role: Accessible.StaticText
    Accessible.name: metric ? metric.name + ": " + (available ? text + " " + metric.unit : "nicht verfügbar") + (target ? ", " + targetText : "") : ""

    Rectangle {
        anchors { fill: parent; leftMargin: -6; rightMargin: -6; topMargin: -3; bottomMargin: -3 }
        visible: field.configuring
        radius: 10
        color: field.selected ? Qt.rgba(field.ink.r, field.ink.g, field.ink.b, 0.25) : "transparent"
        border { width: field.selected ? 4 : 1.5; color: field.ink }
    }
    Text {
        id: number
        objectName: "number"
        width: parent.width
        height: field.size // the digits need 0.7 of it, the line height of the font would be 1.25
        verticalAlignment: Text.AlignVCenter
        horizontalAlignment: field.alignment
        text: field.text
        color: field.ink
        opacity: field.available ? 1 : 0.7
        font { family: field.family; pixelSize: field.size }
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: 8
    }
    Text {
        id: label
        objectName: "label"
        visible: field.standardLabel || field.target !== null || field.standardText !== "" || field.metricId !== field.standard
        anchors { top: number.bottom; topMargin: field.labelGap }
        width: parent.width
        horizontalAlignment: field.alignment
        text: field.target ? field.targetText : field.metricId === field.standard && field.standardText !== "" ? field.standardText : field.metric ? field.metric.label : ""
        color: field.labelInk
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: 11
        elide: Text.ElideRight
        font { family: Style.textFont; pixelSize: field.labelSize }
    }

    Rectangle {
        visible: field.target !== null
        width: Math.min(parent.width, 140); height: 4; radius: 2
        x: field.alignment === Text.AlignRight ? parent.width - width : field.alignment === Text.AlignHCenter ? (parent.width - width) / 2 : 0
        y: parent.height - height
        color: Qt.rgba(field.labelInk.r, field.labelInk.g, field.labelInk.b, 0.3)
        Rectangle {
            objectName: "targetProgress"
            width: parent.width * (field.target ? field.target.progress : 0); height: 4; radius: 2
            color: field.labelInk
        }
    }

    MouseArea {
        anchors { fill: parent; margins: -6 }
        enabled: field.editor !== null
        // A finger that moves wants to wipe, also when it rests in between
        property point start
        property bool moved
        onPressed: { start = Qt.point(mouse.x, mouse.y); moved = false }
        onPositionChanged: if (Math.hypot(mouse.x - start.x, mouse.y - start.y) > Qt.styleHints.startDragDistance) moved = true
        onClicked: if (!moved) field.editor.tap(field)
        onPressAndHold: if (!moved) field.editor.open(field)
    }
}
