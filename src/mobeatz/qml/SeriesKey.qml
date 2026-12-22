import QtQuick 2.15
import QtQuick.Shapes 1.15
import "."

// Letter and line of one of the trainings that lie over each other
Item {
    id: key
    property int number: 0 // 0 to 3
    property bool line: true
    implicitWidth: line ? 58 : 20
    implicitHeight: 20
    Rectangle {
        width: 20; height: 20; radius: 10
        color: Style.seriesColors[key.number]
        Text {
            anchors.centerIn: parent
            text: "ABCD".charAt(key.number)
            color: Style.inkOn(parent.color)
            font { family: Style.boldFont; bold: true; pixelSize: 14 }
        }
    }
    Shape {
        x: 26
        width: 32; height: parent.height
        visible: key.line
        layer.enabled: true
        layer.samples: 4
        ShapePath {
            strokeColor: Style.seriesColors[key.number]
            strokeWidth: 2.5
            fillColor: "transparent"
            strokeStyle: key.number === 0 ? ShapePath.SolidLine : ShapePath.DashLine
            dashPattern: Style.seriesDashes[key.number]
            capStyle: ShapePath.FlatCap
            startX: 0; startY: 10
            PathLine { x: 32; y: 10 }
        }
    }
}
