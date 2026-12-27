import QtQuick 2.15
import "."

// The Verbindungslücke over the view: another trainer after half a minute without one, and after it the button that
// lets the plan set the resistance again. The pulse control has its own bar for that
Rectangle {
    id: notice
    objectName: "gapNotice"
    property QtObject app // MobeatzApp
    signal devicesRequested()

    // The search looks once a second only, the view knows earlier that the trainer is back
    readonly property bool lost: app !== null && app.devices.lostLong && !app.live.connected
    readonly property bool stopped: app !== null && app.live.running && app.resistance.interrupted === 1 // ResistanceControl.Plan
    readonly property bool shown: lost || stopped

    height: Math.max(texts.height, buttons.height) + 24
    radius: 20
    color: Style.card

    Column {
        id: texts
        anchors { left: parent.left; leftMargin: 16; right: buttons.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
        Accessible.role: Accessible.StaticText
        Accessible.name: title.text + " " + detail.text
        Text {
            id: title
            objectName: "gapTitle"
            width: parent.width
            text: notice.lost ? "Keine Verbindung" : "Widerstand"
            color: Style.text
            wrapMode: Text.WordWrap
            font { family: Style.boldFont; bold: true; pixelSize: 17 }
        }
        Text {
            id: detail
            objectName: "gapText"
            width: parent.width
            text: !notice.lost ? "Die App stellt ihn seit der Unterbrechung nicht mehr."
                  : notice.app.live.paused ? "Das Training ist angehalten. Es geht weiter, sobald der Trainer wieder da ist und du trittst."
                  : "Mobeatz sucht weiter, die Zeit läuft."
            color: Style.dimText
            wrapMode: Text.WordWrap
            font { family: Style.textFont; pixelSize: 15 }
        }
    }
    Row {
        id: buttons
        anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
        spacing: 8
        FrameButton {
            objectName: "gapDevicesButton"
            visible: notice.lost
            text: "Gerät wählen"
            fill: Style.accent; ink: Style.ink
            onClicked: notice.devicesRequested()
        }
        FrameButton {
            objectName: "gapOffButton"
            visible: !notice.lost
            text: "Aus"
            Accessible.name: "Widerstand selbst einstellen"
            onClicked: notice.app.resistance.allow(0)
        }
        FrameButton {
            objectName: "gapContinueButton"
            visible: !notice.lost
            text: "Weiter"
            Accessible.name: "Widerstand wieder von der App stellen lassen"
            fill: Style.accent; ink: Style.ink
            onClicked: notice.app.resistance.allow(1)
        }
    }
}
