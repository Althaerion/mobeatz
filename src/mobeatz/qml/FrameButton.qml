import QtQuick 2.15
import QtQuick.Templates 2.15 as T
import "."

// Button of Mobeatz, at least 48 high for a finger. Without a text it shows its children (an icon)
T.Button {
    id: button
    property color fill: "#73000000"
    property color ink: "#ffffff"
    default property alias symbol: iconBox.data

    implicitWidth: Math.max(48, label.implicitWidth + 32)
    implicitHeight: 48
    Accessible.name: text
    Accessible.onPressAction: clicked()

    background: Rectangle {
        radius: height / 2
        color: button.down ? Qt.darker(button.fill, 1.3) : button.fill
        border { width: button.visualFocus ? 3 : 0; color: button.ink }
    }
    contentItem: Item {
        Text {
            id: label
            anchors.centerIn: parent
            text: button.text
            visible: iconBox.children.length === 0
            color: button.ink
            font { family: Style.boldFont; bold: true; pixelSize: 17 }
        }
        Item { id: iconBox; anchors.centerIn: parent; width: 18; height: 18 }
    }
}
