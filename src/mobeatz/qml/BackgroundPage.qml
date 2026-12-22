import QtQuick 2.15
import "."

// The switch of the floating window over other apps, and why Android has to allow it
MobeatzPage {
    id: page
    objectName: "backgroundPage"
    title: "Neben anderen Apps"
    property QtObject background: app ? app.background : null // BackgroundDisplay
    readonly property bool explaining: background !== null && background.permissionMissing

    component Note: Text {
        width: parent.width
        color: Style.dimText
        wrapMode: Text.WordWrap
        font { family: Style.textFont; pixelSize: 16 }
    }

    Flickable {
        anchors { top: parent.top; topMargin: 4; bottom: parent.bottom; horizontalCenter: parent.horizontalCenter }
        width: Math.min(parent.width, 560)
        contentHeight: content.height + 16
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        Column {
            id: content
            width: parent.width
            spacing: 14

            FunctionRow {
                objectName: "windowSwitch"
                width: parent.width
                text: "Schwebendes Fenster"
                note: "Zeigt Puls, Pulszone, Watt und Zeit über der anderen App, sobald du Mobeatz im Training verlässt. Ziehen verschiebt es, Antippen öffnet Mobeatz."
                readonly property bool windowOn: page.background !== null && page.background.windowOn
                checked: windowOn
                onClicked: {
                    page.background.switchWindow(!windowOn && !page.explaining)
                    checked = Qt.binding(function() { return windowOn }) // the click has set it, but Android decides too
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
                        font { family: Style.boldFont; bold: true; pixelSize: 17 }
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
