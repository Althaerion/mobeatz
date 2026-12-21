import QtQuick 2.15
import "."

// Display field: value and name of one metric. Every number in a view is such a field, so that it can be
// assigned freely later. The view sets width, size and colors; long values shrink to the width
Item {
    id: field
    property QtObject live
    property string metricId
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
}
