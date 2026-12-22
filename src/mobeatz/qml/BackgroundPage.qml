import QtQuick 2.15
import QtQuick.Templates 2.15 as T
import "."

// The switch of the floating window over other apps, and why Android has to allow it
Rectangle {
    id: page
    objectName: "backgroundPage"
    property QtObject app // MobeatzApp
    property QtObject background: app ? app.background : null // BackgroundDisplay
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0
    signal closeRequested()

    readonly property bool explaining: background !== null && background.permissionMissing
    color: Style.ground

    MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: wheel.accepted = true } // nothing reaches the page below

    component Note: Text {
        width: parent.width
        color: Style.dimText
        wrapMode: Text.WordWrap
        font { family: Style.textFont; pixelSize: 16 }
    }

    Item {
        id: header
        x: page.insetLeft + 16
        y: page.insetTop + 8
        width: page.width - page.insetLeft - page.insetRight - 32
        height: 48
        Text {
            anchors { left: parent.left; right: closeButton.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
            text: "Neben anderen Apps"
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
    }

    Flickable {
        anchors { top: header.bottom; topMargin: 12; bottom: parent.bottom; horizontalCenter: header.horizontalCenter }
        width: Math.min(header.width, 560)
        contentHeight: content.height + page.insetBottom + 16
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        Column {
            id: content
            width: parent.width
            spacing: 14

            T.AbstractButton {
                id: windowSwitch
                objectName: "windowSwitch"
                width: parent.width
                height: texts.height + 28
                readonly property bool selected: page.background !== null && page.background.windowOn
                Accessible.role: Accessible.CheckBox
                Accessible.name: "Schwebendes Fenster"
                Accessible.description: note.text
                Accessible.checkable: true
                Accessible.checked: selected
                Accessible.onPressAction: clicked()
                Accessible.onToggleAction: clicked()
                onClicked: page.background.switchWindow(!selected && !page.explaining)

                background: Rectangle {
                    radius: 16
                    color: windowSwitch.down ? Qt.darker(Style.card, 1.2) : Style.card
                    border { width: windowSwitch.visualFocus ? 3 : 0; color: Style.accent }
                }
                contentItem: Item {
                    Column {
                        id: texts
                        anchors { left: parent.left; right: track.left; leftMargin: 16; rightMargin: 12; verticalCenter: parent.verticalCenter }
                        spacing: 4
                        Text {
                            width: parent.width
                            text: "Schwebendes Fenster"
                            color: Style.text
                            wrapMode: Text.WordWrap
                            font { family: Style.boldFont; bold: true; pixelSize: 18 }
                        }
                        Note {
                            id: note
                            text: "Zeigt Puls, Pulszone, Watt und Zeit über der anderen App, sobald du Mobeatz im Training verlässt. Ziehen verschiebt es, Antippen öffnet Mobeatz."
                        }
                    }
                    Rectangle {
                        id: track
                        anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
                        width: 48; height: 28; radius: 14
                        color: windowSwitch.selected ? Style.accent : "transparent"
                        border { width: 2; color: windowSwitch.selected ? Style.accent : Style.dimText }
                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            x: windowSwitch.selected ? 24 : 6
                            width: windowSwitch.selected ? 20 : 16; height: width; radius: width / 2
                            color: windowSwitch.selected ? Style.ink : Style.dimText
                        }
                    }
                }
            }

            Rectangle {
                objectName: "permissionCard"
                visible: page.explaining
                width: parent.width
                height: permission.height + 32
                radius: 16
                color: "transparent"
                border { width: 2; color: Style.accent }
                Column {
                    id: permission
                    x: 16; y: 16
                    width: parent.width - 32
                    spacing: 12
                    Text {
                        width: parent.width
                        text: "Android muss das Fenster erst erlauben"
                        color: Style.text
                        wrapMode: Text.WordWrap
                        font { family: Style.boldFont; bold: true; pixelSize: 18 }
                    }
                    Note {
                        text: "Tippe auf den Knopf, wähle in der Liste Mobeatz und schalte „Einblendung über anderen Apps zulassen“ ein. Danach kommst du mit „Zurück“ wieder hierher und das Fenster ist an."
                    }
                    FrameButton {
                        objectName: "permissionButton"
                        width: parent.width
                        text: "Android-Einstellung öffnen"
                        fill: Style.accent; ink: Style.ink
                        onClicked: page.background.askForPermission()
                    }
                }
            }

            Note {
                text: "Verbindung und Aufzeichnung laufen neben anderen Apps und bei ausgeschaltetem Bildschirm weiter. Die Werte stehen dann auch in der Benachrichtigung."
            }
        }
    }
}
