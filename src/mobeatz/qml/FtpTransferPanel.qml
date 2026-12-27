import QtQuick 2.15
import "."

// Beta function "FTP ans Rad senden" (FtpTransfer): the button for a bike of ICG, else how to enter the value at the bike
Column {
    id: panel
    objectName: "ftpTransfer"
    property QtObject transfer // MobeatzApp.ftpTransfer
    readonly property bool possible: transfer !== null && transfer.possible
    readonly property bool ready: possible && transfer.obstacle === ""

    visible: transfer !== null && transfer.offered
    spacing: 8

    component Note: Text {
        width: parent.width
        visible: text !== ""
        color: Style.dimText
        wrapMode: Text.WordWrap
        font { family: Style.textFont; pixelSize: 15 }
    }

    Text {
        width: parent.width
        text: "FTP ans Rad senden (Beta)"
        color: Style.text
        wrapMode: Text.WordWrap
        font { family: Style.boldFont; bold: true; pixelSize: 17 }
        Accessible.role: Accessible.Heading
        Accessible.name: text
    }
    Note {
        objectName: "ftpTransferObstacle"
        text: panel.possible ? panel.transfer.obstacle + (panel.ready ? "" : " Du findest alles unter „Pulszonen“ im Menü.") : ""
    }
    Note {
        objectName: "ftpTransferContents"
        text: panel.ready ? "Gesendet wird: " + panel.transfer.contents + "." : ""
    }
    Note {
        visible: panel.ready
        text: "Wie das Rad diese Nachricht liest und was es zurückmeldet, ist eine Vermutung und noch an keinem Rad erprobt. "
              + "Unklare Stellen bleiben wie in der einzigen bekannten Nachricht."
    }
    FrameButton {
        objectName: "ftpTransferButton"
        width: parent.width
        visible: panel.ready
        enabled: panel.ready && panel.transfer.state !== "checking"
        opacity: enabled ? 1 : 0.5
        text: enabled ? "Ans Rad senden" : "Wird geprüft"
        fill: Style.card
        onClicked: panel.transfer.send()
    }
    Text {
        objectName: "ftpTransferResult"
        width: parent.width
        visible: text !== ""
        text: panel.transfer ? panel.transfer.result : ""
        color: Style.text
        wrapMode: Text.WordWrap
        font { family: Style.boldFont; bold: true; pixelSize: 15 }
        Accessible.role: Accessible.AlertMessage
        Accessible.name: text
    }
    Note {
        objectName: "ftpTransferManual"
        text: panel.transfer === null || panel.possible ? ""
              : "Dieses Rad bietet den Dienst von ICG nicht an. Trage den Wert am Computer des Rads ein:\n"
                + "IC5: im Feld „FTP“, 0 bis 2500 W.\n"
                + "Mit Farbdisplay (IC6, TFT 2.0): „Direct FTP Entry“. Fehlt das, muss es dort unter „Settings“, „System“ eingeschaltet werden."
    }
}
