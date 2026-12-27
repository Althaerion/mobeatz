import QtQuick 2.15
import QtQuick.Templates 2.15 as T
import "."

// The page for the views of the training: add, sort, hide and remove them
Rectangle {
    id: page
    objectName: "viewsPage"
    property QtObject app // MobeatzApp, as every page of the menu
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0
    signal closeRequested()

    color: Style.ground
    focus: true
    Component.onCompleted: forceActiveFocus()
    Keys.onPressed: if (event.key === Qt.Key_Back || event.key === Qt.Key_Escape) event.accepted = true
    Keys.onReleased: {
        if (event.key !== Qt.Key_Back && event.key !== Qt.Key_Escape) return
        event.accepted = true
        if (!page.goBack()) page.closeRequested()
    }

    property bool choosing: false // a design, for another view
    property var removed: [] // views taken off the list since the page is open, the last one first
    readonly property var lastRemoved: removed[0] || null
    // The back button of Android, see MobeatzShell.goBack()
    function goBack() {
        if (!choosing) return false
        choosing = false
        return true
    }
    function remove(id) { // here and not in the row, which is gone in between
        var last = ViewOrder.remove(id)
        if (last) removed = [last].concat(removed)
    }
    function add(design) {
        choosing = false
        removed = [] // one may have had the id of the new one
        ViewOrder.add(design)
        list.contentY = Math.max(0, list.contentHeight - list.height) // there it is
    }

    MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: wheel.accepted = true } // nothing reaches the page below

    component Arrow: FrameButton {
        id: arrow
        property bool up: true
        fill: enabled ? "#73000000" : "transparent"
        ink: enabled ? Style.text : "#6f6076"
        Item {
            anchors.fill: parent
            rotation: arrow.up ? 0 : 180
            Rectangle { x: 1; y: 7.5; width: 10; height: 3; radius: 1; color: arrow.ink; rotation: -45 }
            Rectangle { x: 7; y: 7.5; width: 10; height: 3; radius: 1; color: arrow.ink; rotation: 45 }
        }
    }

    Item {
        anchors {
            fill: parent
            leftMargin: page.insetLeft + 16; rightMargin: page.insetRight + 16
            topMargin: page.insetTop + 8; bottomMargin: page.insetBottom + 8
        }

        Text {
            anchors.verticalCenter: doneButton.verticalCenter
            text: "Ansichten"
            color: Style.text
            font { family: Style.numberFont; pixelSize: 24 }
        }
        FrameButton {
            id: doneButton
            objectName: "doneButton"
            anchors.right: parent.right
            text: "Fertig"
            fill: Style.accent; ink: Style.ink
            onClicked: page.closeRequested()
        }
        FrameButton { // stays in its place while the list moves. Landscape is too low for a row of its own
            id: addButton
            objectName: "addButton"
            readonly property bool beside: page.width > page.height
            x: beside ? doneButton.x - width - 8 : 0
            y: beside ? 0 : doneButton.height + 8
            width: beside ? implicitWidth : parent.width
            text: "Ansicht hinzufügen"
            fill: Style.card
            onClicked: page.choosing = true
        }

        Flickable {
            id: list
            objectName: "viewList"
            anchors { fill: parent; topMargin: addButton.y + addButton.height + 8; bottomMargin: undoBar.visible ? undoBar.height + 8 : 0 }
            contentHeight: content.height
            boundsBehavior: Flickable.StopAtBounds
            clip: true

            Column {
                id: content
                width: Math.min(parent.width, 560)
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 6
                Text {
                    width: parent.width
                    bottomPadding: 4
                    text: "In dieser Reihenfolge wischst du beim Training durch die Ansichten."
                    color: Style.dimText
                    wrapMode: Text.WordWrap
                    font { family: Style.textFont; pixelSize: 17 }
                }
                Repeater {
                    model: ViewOrder.sorted.length // the rows stay while they are sorted
                    Rectangle {
                        id: row
                        readonly property var entry: ViewOrder.sorted[index] || { id: "", name: "" } // the row goes, too
                        readonly property string name: entry.name
                        readonly property bool shown: ViewOrder.isShown(entry.id)
                        objectName: "row_" + entry.id
                        width: content.width
                        height: 56
                        radius: 14
                        color: Style.card

                        T.Switch {
                            id: toggle
                            objectName: "shown_" + row.entry.id
                            anchors { left: parent.left; right: arrows.left; top: parent.top; bottom: parent.bottom }
                            enabled: !row.shown || ViewOrder.shown.length > 1
                            checked: row.shown
                            onToggled: {
                                ViewOrder.setShown(row.entry.id, checked)
                                checked = Qt.binding(function () { return row.shown })
                            }
                            Accessible.name: row.entry.name + " anzeigen"
                            indicator: Rectangle {
                                x: 14
                                anchors.verticalCenter: parent.verticalCenter
                                width: 48; height: 28; radius: 14
                                opacity: toggle.enabled ? 1 : 0.5
                                color: toggle.checked ? Style.accent : "transparent"
                                border { width: toggle.visualFocus ? 3 : 2; color: toggle.visualFocus ? Style.text : toggle.checked ? Style.accent : Style.dimText }
                                Rectangle {
                                    x: toggle.checked ? 24 : 4
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 20; height: 20; radius: 10
                                    color: toggle.checked ? Style.ink : Style.dimText
                                }
                            }
                            contentItem: Text {
                                leftPadding: 76
                                verticalAlignment: Text.AlignVCenter
                                text: row.entry.name
                                color: toggle.checked ? Style.text : Style.dimText
                                elide: Text.ElideRight
                                font { family: Style.numberFont; pixelSize: 19 }
                            }
                        }
                        Row {
                            id: arrows
                            anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter }
                            spacing: 4
                            Arrow {
                                objectName: "up_" + row.entry.id
                                enabled: index > 0
                                Accessible.name: row.entry.name + " nach oben"
                                onClicked: ViewOrder.move(row.entry.id, -1)
                            }
                            Arrow {
                                objectName: "down_" + row.entry.id
                                up: false
                                enabled: index < ViewOrder.sorted.length - 1
                                Accessible.name: row.entry.name + " nach unten"
                                onClicked: ViewOrder.move(row.entry.id, 1)
                            }
                            FrameButton {
                                id: removeButton
                                objectName: "remove_" + row.entry.id
                                enabled: ViewOrder.canRemove(row.entry.id)
                                fill: "transparent"
                                ink: enabled ? Style.text : "#6f6076"
                                Accessible.name: row.entry.name + " entfernen"
                                onClicked: page.remove(row.entry.id)
                                Rectangle { anchors.centerIn: parent; width: 20; height: 3; radius: 1; color: removeButton.ink; rotation: 45 }
                                Rectangle { anchors.centerIn: parent; width: 20; height: 3; radius: 1; color: removeButton.ink; rotation: -45 }
                            }
                        }
                    }
                }
                Text {
                    width: parent.width
                    topPadding: 4
                    text: "Mindestens eine Ansicht bleibt sichtbar."
                    color: Style.dimText
                    wrapMode: Text.WordWrap
                    font { family: Style.textFont; pixelSize: 15 }
                }
            }
        }

        Rectangle {
            id: undoBar
            objectName: "undoBar"
            visible: page.lastRemoved !== null
            anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter }
            width: Math.min(parent.width, 560)
            height: 60
            radius: 14
            color: Style.text
            Text {
                objectName: "undoText"
                anchors { left: parent.left; leftMargin: 16; right: undoButton.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
                text: !page.lastRemoved ? "" : page.lastRemoved.name + " entfernt."
                      + (page.lastRemoved.design === "cycling" && !ViewOrder.has("cycling") ? " Am Rad erscheint sie trotzdem einmal." : "")
                color: Style.ink
                wrapMode: Text.WordWrap
                font { family: Style.textFont; pixelSize: 16 }
            }
            FrameButton {
                id: undoButton
                objectName: "undoButton"
                anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter }
                text: "Rückgängig"
                fill: Style.ground
                onClicked: {
                    ViewOrder.putBack(page.lastRemoved)
                    page.removed = page.removed.slice(1)
                }
            }
        }
    }

    Loader {
        anchors.fill: parent
        active: page.choosing
        sourceComponent: DesignGallery {
            insetLeft: page.insetLeft; insetRight: page.insetRight
            insetTop: page.insetTop; insetBottom: page.insetBottom
            onChosen: page.add(design)
            onCloseRequested: page.choosing = false
        }
    }
}
