import QtQuick 2.15
import "."

// The switch of the announcements, what they say, and a sample. Opens by itself once for those who had QZ read out values
MobeatzPage {
    id: page
    objectName: "announcementsPage"
    title: "Ansagen"

    readonly property bool on: app !== null && app.functions.list.some(function (entry) { return entry.id === "announcements" && entry.on })
    readonly property bool replaced: app !== null && app.functions.voiceReplaced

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

            Rectangle {
                objectName: "voiceReplacedCard"
                visible: page.replaced
                width: parent.width
                height: replacedText.height + 32
                radius: 16
                color: "transparent"
                border { width: 2; color: Style.accent }
                Column {
                    id: replacedText
                    x: 16; y: 16
                    width: parent.width - 32
                    spacing: 8
                    Text {
                        width: parent.width
                        text: "Ansagen ersetzen die Sprachansagen"
                        color: Style.text
                        wrapMode: Text.WordWrap
                        font { family: Style.boldFont; bold: true; pixelSize: 17 }
                    }
                    Note { text: "Du hattest „Sprachansagen“ eingeschaltet. Mobeatz liest im Training keine Werte mehr vor. Wenn du stattdessen die neuen Ansagen hören möchtest, schalte sie hier ein." }
                }
            }

            FunctionRow {
                objectName: "announcementsSwitch"
                width: parent.width
                text: "Ansagen im Training"
                note: "Eine Stimme sagt dir an, was kommt. Deine Musik wird dabei kurz leiser."
                checked: page.on
                onClicked: {
                    page.on ? page.app.functions.switchOff("announcements") : page.app.functions.switchOn("announcements")
                    checked = Qt.binding(function () { return page.on }) // the click has set it
                }
            }

            Note {
                objectName: "serviceNote"
                visible: page.app !== null && !page.app.announcements.hasService()
                color: Style.accent
                text: "In den Einstellungen von QZ ist „Benachrichtigung von Android“ ausgeschaltet. Solange eine andere App vorne ist, können die Ansagen deshalb ausbleiben."
            }

            FrameButton {
                objectName: "sampleButton"
                width: parent.width
                text: "Probe hören"
                fill: Style.card; ink: Style.text
                onClicked: page.app.announcements.playSample()
            }

            Note { text: "Mit einer Vorgabe hörst du zehn Sekunden vorher, dass ein Wechsel kommt, beim Wechsel das neue Ziel und die Dauer, dazu die Hälfte, den letzten Abschnitt und das Ende." }
            Note { text: "Mit einer Zielzeit hörst du die Hälfte, die letzten fünf Minuten und das Ende. Die fünf Minuten gibt es ab einer Viertelstunde." }
            Note { text: "Die Aufnahmen brauchen kein Internet. Für krumme Werte wie 155 Watt gibt es keine, dann spricht die deutsche Stimme deines Handys." }
        }
    }
}
