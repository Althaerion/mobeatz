import QtQuick 2.15
import "."

// Configuration of the display fields, the same for all views. A long press on a MetricField opens it: the view
// becomes smaller and a panel with "Fertig" appears beside it, so that nothing covers a field
Item {
    id: editor
    property Item frame // LiveFrame
    property bool active: false

    readonly property bool landscape: width > height
    // Size of the view while the panel is there, 1 while it is not
    readonly property real viewScale: 1 - (landscape ? panel.width / Math.max(1, width) : panel.height / Math.max(1, height)) * opened
    property real opened: active ? 1 : 0
    Behavior on opened { enabled: !editor.frame.reducedMotion; NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }

    function open(field) { active = true }
    function close() { active = false }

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
            y: editor.landscape ? Math.max(20, editor.frame.insetTop) : 16
            width: panel.width - 40 - (editor.landscape ? editor.frame.insetRight : 0)
            spacing: 12
            Text {
                width: parent.width
                text: "Anzeigefelder"
                color: Style.text
                font { family: Style.numberFont; pixelSize: 24 }
            }
            FrameButton {
                objectName: "doneButton"
                width: parent.width
                text: "Fertig"
                fill: Style.accent; ink: Style.ink
                onClicked: editor.close()
            }
        }
    }
}
