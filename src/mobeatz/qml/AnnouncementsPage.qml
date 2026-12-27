import QtQuick 2.15
import QtQuick.Templates 2.15 as T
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
                objectName: "silentNote"
                text: "Ohne Vorgabe und ohne Zielzeit bleiben die Ansagen stumm: Im freien Training gibt es nichts anzusagen."
                color: Style.text
                font { family: Style.boldFont; bold: true; pixelSize: 16 }
            }

            Note {
                objectName: "serviceNote"
                visible: page.app !== null && !page.app.announcements.hasService()
                color: Style.accent
                text: "In den Einstellungen von QZ ist „Benachrichtigung von Android“ ausgeschaltet. Solange eine andere App vorne ist, können die Ansagen deshalb ausbleiben."
            }

            Rectangle {
                width: parent.width
                height: loudness.height + 24
                radius: 16
                color: Style.card
                Column {
                    id: loudness
                    x: 16; y: 12
                    width: parent.width - 32
                    Text {
                        width: parent.width
                        text: "Lautstärke der Stimme: " + volume.value + " %"
                        color: Style.text
                        wrapMode: Text.WordWrap
                        font { family: Style.boldFont; bold: true; pixelSize: 17 }
                    }
                    T.Slider {
                        id: volume
                        objectName: "volumeSlider"
                        width: parent.width
                        height: 48
                        from: 10; to: 100; stepSize: 10
                        snapMode: T.Slider.SnapAlways
                        value: page.app !== null ? page.app.announcements.volume : from
                        // Heard at once, as nobody can tell from a number how loud it is
                        function take() {
                            if (pressed || value === page.app.announcements.volume) return
                            page.app.announcements.volume = value
                            page.app.announcements.playSample()
                        }
                        onPressedChanged: take()
                        onMoved: take() // by keys
                        Accessible.role: Accessible.Slider
                        Accessible.name: "Lautstärke der Stimme"
                        background: Rectangle {
                            y: (volume.height - height) / 2
                            width: volume.width; height: 6; radius: 3
                            color: Style.ground
                            Rectangle { width: volume.handle.x + volume.handle.width / 2; height: parent.height; radius: 3; color: Style.accent }
                        }
                        handle: Rectangle {
                            x: volume.visualPosition * (volume.width - width)
                            y: (volume.height - height) / 2
                            width: 28; height: 28; radius: 14
                            color: volume.pressed ? Qt.lighter(Style.accent, 1.2) : Style.accent
                            border { width: volume.visualFocus ? 3 : 0; color: Style.text }
                        }
                    }
                    Note { text: "Bei leiser Stimme wird auch die Musik während der Ansage deutlich leiser."; font.pixelSize: 14 }
                }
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
