import QtQuick 2.15
import QtQuick.Templates 2.15 as T
import "."

// One found device: name, what is known about it, signal
T.Button {
    id: row
    property string name: ""
    property string detail: ""
    property bool known: false
    property int bars: 0

    implicitHeight: 64
    Accessible.name: name + ", " + (known ? "bekannt, " : "") + detail + ", Signal " + bars + " von 4"
    Accessible.onPressAction: clicked()

    background: Rectangle {
        radius: 16
        color: row.down ? Qt.darker(Style.card, 1.3) : Style.card
        border { width: row.known || row.visualFocus ? 2 : 0; color: Style.accent }
    }
    contentItem: Item {
        Column {
            anchors { left: parent.left; leftMargin: 16; right: signalBars.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
            spacing: 2
            Item {
                width: parent.width; height: title.height
                Text {
                    id: title
                    objectName: "deviceName"
                    width: Math.min(implicitWidth, parent.width - (mark.visible ? mark.width + 8 : 0))
                    text: row.name
                    elide: Text.ElideRight
                    color: Style.text
                    font { family: Style.boldFont; bold: true; pixelSize: 18 }
                }
                Rectangle {
                    id: mark
                    objectName: "knownMark"
                    visible: row.known
                    anchors { left: title.right; leftMargin: 8; verticalCenter: title.verticalCenter }
                    width: markText.width + 16; height: 20; radius: 10
                    color: Style.accent
                    Text {
                        id: markText
                        anchors.centerIn: parent
                        text: "Bekannt"
                        color: Style.ink
                        font { family: Style.boldFont; bold: true; pixelSize: 13 }
                    }
                }
            }
            Text {
                width: parent.width
                text: row.detail
                elide: Text.ElideRight
                color: Style.dimText
                font { family: Style.textFont; pixelSize: 15 }
            }
        }
        Row {
            id: signalBars
            anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
            spacing: 3
            Repeater {
                model: 4
                Rectangle {
                    anchors.bottom: parent.bottom
                    width: 5; height: 7 + index * 5; radius: 2
                    color: index < row.bars ? Style.accent : "#59495f"
                }
            }
        }
    }
}
