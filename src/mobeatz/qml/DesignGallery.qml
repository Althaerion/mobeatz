import QtQuick 2.15
import QtQuick.Templates 2.15 as T
import "."

// All designs with name and picture, over ViewsPage. A tap on one of them adds a view
Rectangle {
    id: gallery
    objectName: "designGallery"
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0
    signal chosen(string design)
    signal closeRequested()

    color: Style.ground
    MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: wheel.accepted = true } // nothing reaches the list below

    Item {
        anchors {
            fill: parent
            leftMargin: gallery.insetLeft + 16; rightMargin: gallery.insetRight + 16
            topMargin: gallery.insetTop + 8; bottomMargin: gallery.insetBottom + 8
        }
        Text {
            anchors { left: parent.left; right: closeButton.left; rightMargin: 12; verticalCenter: closeButton.verticalCenter }
            text: "Ansicht hinzufügen"
            color: Style.text
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: 16
            font { family: Style.numberFont; pixelSize: 24 }
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }
        FrameButton {
            id: closeButton
            objectName: "closeGallery"
            anchors.right: parent.right
            text: "Abbrechen"
            fill: Style.card
            onClicked: gallery.closeRequested()
        }
        Flickable {
            objectName: "designList"
            anchors { fill: parent; topMargin: closeButton.height + 8 }
            contentHeight: grid.height
            boundsBehavior: Flickable.StopAtBounds
            clip: true

            Grid {
                id: grid
                width: parent.width
                columns: Math.max(2, Math.floor(width / 220))
                spacing: 10
                Repeater {
                    model: ViewOrder.designs
                    T.AbstractButton {
                        id: card
                        objectName: "design_" + modelData.id
                        width: (grid.width - (grid.columns - 1) * grid.spacing) / grid.columns
                        height: picture.height + 6 + 38
                        text: modelData.name
                        Accessible.name: modelData.name + " hinzufügen"
                        Accessible.onPressAction: clicked()
                        onClicked: gallery.chosen(modelData.id)
                        background: Rectangle {
                            radius: 14
                            color: card.down ? Qt.lighter(Style.card, 1.5) : Style.card
                            border { width: card.visualFocus ? 3 : 0; color: Style.text }
                        }
                        contentItem: Item {
                            Image {
                                id: picture
                                objectName: "picture"
                                x: 6; y: 6
                                width: parent.width - 12
                                height: width * 213 / 476 // as the pictures in previews
                                source: "../previews/" + modelData.id + ".png"
                                smooth: true
                                mipmap: true
                            }
                            Text {
                                anchors { left: parent.left; right: parent.right; leftMargin: 12; rightMargin: 12; bottom: parent.bottom }
                                height: 38
                                verticalAlignment: Text.AlignVCenter
                                text: card.text
                                color: Style.text
                                elide: Text.ElideRight
                                font { family: Style.numberFont; pixelSize: 17 }
                            }
                        }
                    }
                }
            }
        }
    }
}
