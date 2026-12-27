import QtQuick 2.15
import "."

// Two more display fields below a view, on its ground. The user switches them on in the FieldEditor for each view and
// orientation. LiveFrame makes the view less high for them, so every view has them without doing anything
Rectangle {
    id: extra
    objectName: "extraGround"
    property Item view // LiveView, null while it is loaded
    property bool landscape
    property real insetBottom: 0
    readonly property real fieldSize: landscape ? 38 : 44
    readonly property real gap: 24
    readonly property var boxes: view ? view.extraBoxes : []
    readonly property real above: boxes.length > 0 ? 8 : 4
    readonly property real fieldWidth: view ? (width - view.marginLeft - view.marginRight - gap) / 2 : 0

    height: above + fieldSize + 20 + Math.max(12, insetBottom) // the name below the digits needs 20
    color: view ? view.extraGround : Style.ground

    Repeater {
        model: extra.boxes
        Rectangle {
            objectName: "extraBox" + (index + 1)
            x: extra.view.marginLeft - 6 + index * (width + 12); y: 2
            width: extra.fieldWidth + 12; height: extra.above + extra.fieldSize + 24
            color: modelData
            border { width: 4; color: extra.view.extraInk }
        }
    }
    Repeater {
        model: ["distance", "calories"]
        MetricField {
            objectName: "extraField" + (index + 1)
            host: extra.view; name: "extra" + (index + 1); standard: modelData
            x: (extra.view ? extra.view.marginLeft : 0) + index * (extra.fieldWidth + extra.gap) + (extra.boxes.length > 0 ? 6 : 0)
            y: extra.above
            width: extra.fieldWidth - (extra.boxes.length > 0 ? 12 : 0)
            size: extra.fieldSize
            labelSize: 15
            alignment: index === 1 && extra.view && extra.view.extraOutside ? Text.AlignRight : Text.AlignLeft
            family: extra.view ? extra.view.extraFamily : Style.numberFont
            ink: extra.view ? extra.view.extraInk : Style.text
            labelInk: extra.view ? extra.view.extraDimInk : Style.text
        }
    }
}
