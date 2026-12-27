import QtQuick 2.15
import "."

// The Verbindungslücke over the view: another trainer after half a minute without one. For trainers without the bar
// beside the view, which shows the same and covers nothing (ResistanceBar.qml)
Rectangle {
    id: notice
    objectName: "gapNotice"
    property QtObject app // MobeatzApp
    signal devicesRequested()

    // The search looks once a second only, the view knows earlier that the trainer is back
    readonly property bool lost: app !== null && app.devices.lostLong && !app.live.connected
    readonly property string explanation: app !== null && app.live.paused
        ? "Das Training ist angehalten. Es geht weiter, sobald der Trainer wieder da ist und du trittst."
        : "Mobeatz sucht weiter, die Zeit läuft."

    height: Math.max(texts.height, button.height) + 24
    radius: 20
    color: Style.card

    Column {
        id: texts
        anchors { left: parent.left; leftMargin: 16; right: button.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
        Accessible.role: Accessible.StaticText
        Accessible.name: title.text + " " + detail.text
        Text {
            id: title
            objectName: "gapTitle"
            width: parent.width
            text: "Keine Verbindung"
            color: Style.text
            wrapMode: Text.WordWrap
            font { family: Style.boldFont; bold: true; pixelSize: 17 }
        }
        Text {
            id: detail
            objectName: "gapText"
            width: parent.width
            text: notice.explanation
            color: Style.dimText
            wrapMode: Text.WordWrap
            font { family: Style.textFont; pixelSize: 15 }
        }
    }
    FrameButton {
        id: button
        objectName: "gapDevicesButton"
        anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
        text: "Gerät wählen"
        fill: Style.accent; ink: Style.ink
        onClicked: notice.devicesRequested()
    }
}
