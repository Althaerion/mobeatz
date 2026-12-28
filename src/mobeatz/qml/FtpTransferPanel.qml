import QtQuick 2.15
import "."

// Beta function "FTP ans Rad senden" (FtpTransfer): what became of the FTP and the button for a bike of ICG, else how to
// enter the value at the bike
Column {
    id: panel
    objectName: "ftpTransfer"
    property QtObject transfer // MobeatzApp.ftpTransfer
    readonly property bool possible: transfer !== null && transfer.possible
    readonly property bool ready: possible && transfer.obstacle === ""
    readonly property bool busy: possible && (transfer.state === "connecting" || transfer.state === "checking")
    property bool asking: false // whether a gap in the training is all right

    function send() {
        asking = transfer.interrupts && !asking
        if (!asking)
            transfer.send()
    }
    onBusyChanged: asking = false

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
        objectName: "ftpTransferObstacle"
        text: panel.possible ? panel.transfer.obstacle + (panel.ready ? "" : " Du findest alles unter „Pulszonen“ im Menü.") : ""
    }
    Note {
        objectName: "ftpTransferContents"
        text: panel.ready ? "Gesendet wird: " + panel.transfer.contents + "." : ""
    }
    Note {
        visible: panel.ready
        text: "Das Rad fragt nur beim Verbinden danach. Zum Senden verbindet die App es neu, am besten auf dem "
              + "Startbildschirm des Rads. Fragt es nach der App, wähle dort „Ja“."
    }
    Note {
        objectName: "ftpTransferGap"
        visible: panel.asking
        color: Style.text
        text: "Dein Training läuft. Beim Verbinden fehlen einige Sekunden lang die Werte, die Zeit läuft weiter."
    }
    FrameButton {
        objectName: "ftpTransferButton"
        width: parent.width
        visible: panel.ready
        enabled: panel.ready && !panel.busy
        opacity: enabled ? 1 : 0.5
        text: panel.asking ? "Trotzdem neu verbinden" : !panel.busy ? "Ans Rad senden"
              : panel.transfer.state === "connecting" ? "Verbinde neu" : "Wird geprüft"
        fill: Style.card
        onClicked: panel.send()
    }
    FrameButton {
        objectName: "ftpTransferCancel"
        width: parent.width
        visible: panel.asking
        text: "Abbrechen"
        fill: "transparent"
        onClicked: panel.asking = false
    }
    Note {
        objectName: "ftpTransferManual"
        text: panel.transfer === null || panel.possible ? ""
              : "Dieses Rad hat sich noch nicht als Rad von ICG gemeldet. Trage den Wert am Computer des Rads ein:\n"
                + "IC5: im Feld „FTP“, 0 bis 2500 W.\n"
                + "Mit Farbdisplay (IC6, TFT 2.0): „Direct FTP Entry“. Fehlt das, muss es dort unter „Settings“, „System“ eingeschaltet werden."
    }
}
