import QtQuick 2.15
import "."

// A number of the person with its name and a hint
Item {
    id: field
    property alias text: input.text
    property alias input: input
    property string label
    property string hint
    property bool decimal: false
    signal accepted()

    height: Math.max(48, texts.height)
    Column {
        id: texts
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width - 108
        Text { text: field.label; color: Style.text; font { family: Style.boldFont; bold: true; pixelSize: 17 } }
        Text {
            width: parent.width
            text: field.hint
            color: Style.dimText
            wrapMode: Text.WordWrap
            font { family: Style.textFont; pixelSize: 13 }
        }
    }
    Rectangle {
        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
        width: 96; height: 48
        radius: 12
        color: Style.card
        border { width: input.activeFocus ? 2 : 0; color: Style.accent }
        TextInput {
            id: input
            anchors.fill: parent
            horizontalAlignment: TextInput.AlignHCenter
            verticalAlignment: TextInput.AlignVCenter
            inputMethodHints: field.decimal ? Qt.ImhFormattedNumbersOnly : Qt.ImhDigitsOnly
            maximumLength: field.decimal ? 5 : 3
            selectByMouse: true
            color: Style.text
            font { family: Style.numberFont; pixelSize: 22 }
            Accessible.role: Accessible.EditableText
            Accessible.name: field.label
            onActiveFocusChanged: if (activeFocus) selectAll()
            onAccepted: field.accepted()
        }
    }
}
