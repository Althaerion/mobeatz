import QtQuick 2.15
import "."

// Asks for the FTP over the view, the Cycling view needs it for its colors. The same value is on the page of the body.
// Later it comes from "Mehr", with the suggestion of a higher one and the way to the bike
Rectangle {
    id: card
    objectName: "ftpCard"
    property QtObject body // BodyData
    property QtObject suggestion: null // FtpSuggestion
    property QtObject transfer: null // FtpTransfer
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0
    signal closeRequested()

    function accept() {
        Qt.inputMethod.commit() // what is still being typed
        errorText.text = field.text.trim() === "" ? "Bitte gib deinen FTP zwischen 50 und 600 Watt ein." : body.saveFtp(field.text)
        if (errorText.text !== "")
            return
        if (transferPanel.visible) { // the new value can be sent
            Qt.inputMethod.hide()
            scroll.contentY = Math.max(0, scroll.contentHeight - scroll.height)
        } else {
            closeRequested()
        }
    }
    Component.onDestruction: Qt.inputMethod.hide()

    color: "#99100a12"
    MouseArea { anchors.fill: parent; hoverEnabled: true; onClicked: card.closeRequested(); onWheel: wheel.accepted = true } // nothing reaches the page below

    Item {
        anchors {
            fill: parent
            leftMargin: card.insetLeft + 16; rightMargin: card.insetRight + 16
            topMargin: card.insetTop + 8; bottomMargin: card.insetBottom + 8
        }
        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width, 460)
            height: Math.min(column.height + 40, parent.height)
            radius: 24
            color: Style.ground
            MouseArea { anchors.fill: parent }
            Flickable {
                id: scroll
                anchors { fill: parent; topMargin: 20; bottomMargin: 20 }
                contentHeight: column.height
                boundsBehavior: Flickable.StopAtBounds
                clip: true
                Column {
                    id: column
                    x: 24
                    width: parent.width - 48
                    spacing: 10
                    Text {
                        width: parent.width
                        text: "Dein FTP"
                        color: Style.text
                        font { family: Style.numberFont; pixelSize: 24 }
                    }
                    Text {
                        width: parent.width
                        text: "Die höchste Leistung, die du etwa eine Stunde lang halten kannst. Später änderst du sie unter „Pulszonen“."
                        color: Style.dimText
                        wrapMode: Text.WordWrap
                        font { family: Style.textFont; pixelSize: 16 }
                    }
                    FtpSuggestionPanel {
                        width: parent.width
                        suggestion: card.suggestion
                    }
                    NumberField {
                        id: field
                        objectName: "ftpCardField"
                        width: parent.width
                        label: "FTP"
                        hint: "in Watt"
                        text: card.body ? card.body.ftp : ""
                        onAccepted: card.accept()
                    }
                    Text {
                        id: errorText
                        objectName: "ftpCardError"
                        width: parent.width
                        visible: text !== ""
                        color: "#ff9a8a"
                        wrapMode: Text.WordWrap
                        font { family: Style.boldFont; bold: true; pixelSize: 15 }
                        Accessible.role: Accessible.AlertMessage
                        Accessible.name: text
                    }
                    FrameButton {
                        objectName: "ftpCardAccept"
                        width: parent.width
                        text: "Übernehmen"
                        fill: Style.accent; ink: Style.ink
                        onClicked: card.accept()
                    }
                    FtpTransferPanel {
                        id: transferPanel
                        width: parent.width
                        transfer: card.transfer
                    }
                    FrameButton {
                        objectName: "ftpCardLater"
                        width: parent.width
                        text: card.body && card.body.ftp !== "" ? "Schließen" : "Später"
                        fill: "transparent"
                        onClicked: card.closeRequested()
                    }
                }
            }
        }
    }
}
