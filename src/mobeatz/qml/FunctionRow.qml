import QtQuick 2.15
import QtQuick.Templates 2.15 as T
import "."

// One function in the wizard: name, what it is for, switch
T.AbstractButton {
    id: row
    property string note
    checkable: true
    implicitHeight: Math.max(64, texts.height + 20)
    Accessible.role: Accessible.CheckBox
    Accessible.name: text + ". " + note
    Accessible.checkable: true
    Accessible.checked: checked
    Accessible.onPressAction: { toggle(); clicked() }
    Accessible.onToggleAction: { toggle(); clicked() }

    background: Rectangle {
        radius: 16
        color: row.down ? Qt.darker(Style.card, 1.2) : Style.card
        border { width: row.visualFocus ? 3 : 0; color: Style.accent }
    }
    contentItem: Item {
        Column {
            id: texts
            anchors { left: parent.left; right: track.left; leftMargin: 16; rightMargin: 12; verticalCenter: parent.verticalCenter }
            Text {
                width: parent.width
                text: row.text
                color: Style.text
                wrapMode: Text.WordWrap
                font { family: Style.boldFont; bold: true; pixelSize: 17 }
            }
            Text {
                width: parent.width
                text: row.note
                color: Style.dimText
                wrapMode: Text.WordWrap
                font { family: Style.textFont; pixelSize: 14 }
            }
        }
        Rectangle {
            id: track
            anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
            width: 48; height: 28; radius: 14
            color: row.checked ? Style.accent : "transparent"
            border { width: 2; color: row.checked ? Style.accent : Style.dimText }
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                x: row.checked ? 24 : 6
                width: row.checked ? 20 : 16; height: width; radius: width / 2
                color: row.checked ? Style.ink : Style.dimText
            }
        }
    }
}
