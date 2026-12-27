import QtQuick 2.15
import QtQuick.Templates 2.15 as T
import "."

// One of several values to choose, or a filter that is on or off. Clicking it only asks, the page changes selected
T.AbstractButton {
    id: choice
    property bool selected: false
    property color fill: Style.card // while it is not selected

    implicitWidth: Math.max(48, label.implicitWidth + 28)
    implicitHeight: 48
    Accessible.role: Accessible.CheckBox
    Accessible.name: text
    Accessible.checked: selected
    Accessible.onPressAction: clicked()

    background: Item {
        Rectangle {
            anchors { fill: parent; topMargin: 3; bottomMargin: 3 } // 48 for the finger, 42 for the eye
            radius: height / 2
            color: choice.selected ? Style.accent : choice.down ? Qt.lighter(choice.fill, 1.5) : choice.fill
            border { width: choice.visualFocus ? 3 : 0; color: Style.text }
        }
    }
    contentItem: Item {
        Text {
            id: label
            anchors.centerIn: parent
            text: choice.text
            color: choice.selected ? Style.ink : Style.text
            font { family: Style.boldFont; bold: true; pixelSize: 16 }
        }
    }
}
