import QtQuick 2.15
import "."

// A higher FTP is possible (FtpSuggestion). Nothing changes without a yes
Rectangle {
    id: panel
    objectName: "ftpSuggestion"
    property QtObject suggestion // MobeatzApp.ftpSuggestion
    readonly property int watts: suggestion ? suggestion.watts : 0

    visible: watts > 0
    height: column.height + 28
    radius: 14
    color: Style.card

    Column {
        id: column
        x: 14; y: 14
        width: parent.width - 28
        spacing: 8
        Text {
            width: parent.width
            text: "Dein FTP könnte höher sein"
            color: Style.text
            wrapMode: Text.WordWrap
            font { family: Style.boldFont; bold: true; pixelSize: 17 }
        }
        Text {
            objectName: "ftpSuggestionText"
            width: parent.width
            text: panel.watts === 0 ? "" : "95 % deiner besten 20 Minuten auf dem Rad (" + panel.suggestion.best + " W am "
                                           + Qt.formatDate(panel.suggestion.date, "dd.MM.yyyy") + ") sind " + panel.watts
                                           + " W. Eingetragen sind " + panel.suggestion.current + " W."
            color: Style.dimText
            wrapMode: Text.WordWrap
            font { family: Style.textFont; pixelSize: 15 }
        }
        Row {
            width: parent.width
            spacing: 8
            FrameButton {
                objectName: "ftpSuggestionAccept"
                width: (parent.width - 8) * 0.65
                text: "Ja, " + panel.watts + " W"
                Accessible.name: "Ja, FTP auf " + panel.watts + " Watt ändern"
                fill: Style.accent; ink: Style.ink
                onClicked: panel.suggestion.accept()
            }
            FrameButton {
                objectName: "ftpSuggestionDecline"
                width: (parent.width - 8) * 0.35
                text: "Nein"
                Accessible.name: "Nein, FTP so lassen"
                fill: Style.ground
                onClicked: panel.suggestion.decline()
            }
        }
    }
}
