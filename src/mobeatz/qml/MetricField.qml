import QtQuick 2.15
import "."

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
    readonly property string metricId: standard
    property real size: 40 // of the digits
    property real labelSize: 15 // 0 without a name
    property color ink: "#ffffff"
    property color labelInk: ink
    property int alignment: Text.AlignLeft

    readonly property QtObject metric: live ? live.metric(metricId) : null
    readonly property bool available: metric !== null && metric.available
    readonly property string text: metric ? metric.text : "–"

    readonly property real numberWidth: number.contentWidth
    height: number.height + (labelSize > 0 ? label.height : 0)

    Accessible.role: Accessible.StaticText
    Accessible.name: metric ? metric.name + ": " + (available ? text + " " + metric.unit : "nicht verfügbar") : ""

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
        font { family: Style.numberFont; pixelSize: field.size }
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: 8
    }
    Text {
        id: label
        visible: field.labelSize > 0
        anchors.top: number.bottom
        width: parent.width
        horizontalAlignment: field.alignment
        text: field.metric ? field.metric.label : ""
        color: field.labelInk
        elide: Text.ElideRight
        font { family: Style.textFont; pixelSize: field.labelSize }
    }

    MouseArea {
        anchors { fill: parent; margins: -6 }
        enabled: field.editor !== null
        // A finger that moves wants to wipe, also when it rests in between
        property point start
        property bool moved
        onPressed: { start = Qt.point(mouse.x, mouse.y); moved = false }
        onPositionChanged: if (Math.hypot(mouse.x - start.x, mouse.y - start.y) > Qt.styleHints.startDragDistance) moved = true
        onPressAndHold: if (!moved) field.editor.open(field)
    }
}
