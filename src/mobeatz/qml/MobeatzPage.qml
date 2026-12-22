import QtQuick 2.15
import "."

// Base of the pages that the start page (MobeatzShell) opens from the menu: title, button to close, room for the
// content. A page may have goBack(): true when it only went a step back inside
Rectangle {
    id: page
    property QtObject app // MobeatzApp
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0
    property string title
    property alias closeText: closeButton.text
    property alias closeButton: closeButton
    default property alias content: area.data
    signal closeRequested()
    signal pageRequested(string source) // another page over this one

    readonly property bool landscape: width > height
    color: Style.ground

    MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: wheel.accepted = true } // nothing reaches the page below

    Item {
        id: frame
        anchors {
            fill: parent
            leftMargin: page.insetLeft + 16; rightMargin: page.insetRight + 16
            topMargin: page.insetTop + 8; bottomMargin: page.insetBottom + 8
        }
        Text {
            anchors { left: parent.left; right: closeButton.left; rightMargin: 12; verticalCenter: closeButton.verticalCenter }
            text: page.title
            color: Style.text
            elide: Text.ElideRight
            font { family: Style.numberFont; pixelSize: 24 }
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }
        FrameButton {
            id: closeButton
            objectName: "closeButton"
            anchors.right: parent.right
            text: "Fertig"
            fill: Style.accent; ink: Style.ink
            onClicked: page.closeRequested()
        }
        Item {
            id: area
            anchors { fill: parent; topMargin: closeButton.height + 8 }
        }
    }
}
