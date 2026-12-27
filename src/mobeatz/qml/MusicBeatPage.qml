import QtQuick 2.15
import "."

// The beat of the music: where it comes from, how sure it is and which cadence fits it. Works without any device, and in
// a training it opens from "Mehr"
MobeatzPage {
    id: page
    objectName: "musicBeatPage"
    title: "Musiktakt"
    readonly property QtObject music: app ? app.live.musicBeat : null
    readonly property int source: music ? music.source : 0 // MusicBeat::Source
    readonly property bool listening: source !== 0
    readonly property bool found: music !== null && !isNaN(music.foundBpm)
    readonly property bool sure: music !== null && !isNaN(music.bpm)
    readonly property bool twoCadences: music !== null && music.cadences.length === 2
    readonly property bool still: app !== null && app.reducedMotion

    Binding { target: page.music; property: "pageOpen"; value: true }
    Component.onDestruction: if (music) music.pageOpen = false
    readonly property bool offered: music !== null && music.offered
    onOfferedChanged: if (!offered && music !== null) closeRequested()

    Connections {
        target: page.music
        function onBeat() { if (!page.still) flash.restart() }
    }

    component Note: Text {
        width: parent.width
        color: Style.dimText
        wrapMode: Text.WordWrap
        font { family: Style.textFont; pixelSize: 15 }
    }
    component Label: Text {
        color: Style.dimText
        font { family: Style.textFont; pixelSize: 16 }
    }

    Flickable {
        objectName: "musicBeatFlick"
        anchors.fill: parent
        contentHeight: content.height + 16
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        Grid {
            id: content
            width: parent.width
            columns: page.landscape ? 2 : 1
            columnSpacing: 20
            rowSpacing: 12
            readonly property real half: page.landscape ? (width - columnSpacing) / 2 : width

            Column {
                width: content.half
                spacing: 12

                Rectangle {
                    width: parent.width
                    height: values.height + 28
                    radius: 24
                    color: Style.card
                    Column {
                        id: values
                        x: 18; y: 14
                        width: parent.width - 36
                        spacing: 6
                        Item {
                            width: parent.width
                            height: number.height
                            Text {
                                id: number
                                objectName: "beatNumber"
                                text: page.sure ? Math.round(page.music.bpm) : page.found ? Math.round(page.music.foundBpm) : "–"
                                color: page.sure ? Style.text : Style.dimText
                                font { family: Style.numberFont; pixelSize: 64 }
                                Accessible.role: Accessible.StaticText
                                Accessible.name: "Takt " + (text === "–" ? "noch nicht erkannt" : text + " Schläge je Minute")
                            }
                            Text {
                                anchors { left: number.right; leftMargin: 10; right: dot.left; rightMargin: 8; baseline: number.baseline }
                                text: "Schläge je Minute"
                                color: Style.dimText
                                wrapMode: Text.WordWrap
                                font { family: Style.textFont; pixelSize: 16 }
                            }
                            Rectangle { // beats with the music, so that one sees whether it is right
                                id: dot
                                objectName: "beatDot"
                                property real stroke: 0 // 1 on the beat
                                anchors { right: parent.right; rightMargin: 6; verticalCenter: number.verticalCenter }
                                width: 36; height: 36; radius: 18
                                visible: page.sure
                                color: Style.accent
                                scale: page.still ? 1 : 0.5 + 0.5 * stroke
                                NumberAnimation { id: flash; target: dot; property: "stroke"; from: 1; to: 0; duration: 260; easing.type: Easing.OutQuad }
                            }
                        }
                        Label {
                            objectName: "beatConfidence"
                            width: parent.width
                            wrapMode: Text.WordWrap
                            text: !page.found ? (page.listening ? (page.music.asking ? "Warte auf deine Erlaubnis" : "Hört zu, das dauert ein paar Sekunden")
                                                                : page.music && page.music.taps > 0 ? "Noch " + (4 - page.music.taps) + "-mal tippen" : "Noch kein Takt")
                                  : "Sicherheit " + Math.round(page.music.confidence * 100) + " %" + (page.sure ? "" : ", noch unsicher")
                        }
                        Label {
                            objectName: "beatSource"
                            text: "Quelle: " + ["Mittippen", "Mikrofon", "Ton des Handys"][page.source]
                        }
                    }
                }

                Label {
                    objectName: "beatCadence"
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: !page.sure || page.music.cadences.length === 0 ? "Passende Trittfrequenz: –"
                          : page.twoCadences ? "Zwei Trittfrequenzen passen:"
                          : "Passende Trittfrequenz: " + Math.round(page.music.cadence) + " UPM"
                    color: Style.text
                }
                Row {
                    width: parent.width; height: 48 // also without the two: nothing moves away below a tapping finger
                    spacing: 8
                    Choice {
                        objectName: "slowButton"
                        visible: page.twoCadences
                        text: page.twoCadences ? "langsam " + Math.round(page.music.cadences[0]) : ""
                        selected: page.twoCadences && page.music.cadence === page.music.cadences[0]
                        onClicked: page.music.chooseCadence(false)
                    }
                    Choice {
                        objectName: "fastButton"
                        visible: page.twoCadences
                        text: page.twoCadences ? "schnell " + Math.round(page.music.cadences[1]) : ""
                        selected: page.twoCadences && page.music.cadence === page.music.cadences[1]
                        onClicked: page.music.chooseCadence(true)
                    }
                }
            }

            Column {
                width: content.half
                spacing: 12
                Flow {
                    width: parent.width
                    spacing: 8
                    Choice {
                        objectName: "tapsButton"
                        text: "Mittippen"
                        selected: !page.listening
                        onClicked: page.music.useTaps()
                    }
                    Choice {
                        objectName: "phoneSoundButton"
                        visible: page.music !== null && page.music.phoneSoundOffered
                        text: "Ton des Handys"
                        selected: page.source === 2
                        onClicked: page.music.usePhoneSound()
                    }
                    Choice {
                        objectName: "microphoneButton"
                        visible: page.music !== null && page.music.microphoneObstacle === ""
                        text: "Mikrofon"
                        selected: page.source === 1
                        onClicked: page.music.useMicrophone()
                    }
                }
                Note {
                    objectName: "beatNotice"
                    visible: text !== ""
                    text: page.music ? page.music.notice : ""
                    color: Style.accent
                }
                Rectangle {
                    id: pad
                    objectName: "tapPad"
                    visible: !page.listening
                    width: parent.width
                    height: 132
                    radius: 24
                    color: finger.pressed ? Qt.lighter(Style.accent, 1.2) : Style.accent
                    Accessible.role: Accessible.Button
                    Accessible.name: "Im Takt tippen"
                    Accessible.onPressAction: page.music.tap()
                    Text {
                        anchors.centerIn: parent
                        text: "Im Takt tippen"
                        color: Style.ink
                        font { family: Style.boldFont; bold: true; pixelSize: 22 }
                    }
                    MouseArea { // the moment the finger touches counts, not the one it leaves
                        id: finger
                        anchors.fill: parent
                        preventStealing: true
                        onPressed: page.music.tap()
                    }
                }
                Note {
                    objectName: "phoneSoundNote"
                    visible: page.music !== null && page.music.phoneSoundOffered
                    text: "Für den Ton des Handys starte zuerst die Musik, zum Beispiel in Spotify. Es geht mit und ohne Kopfhörer, das Mikrofon bleibt dabei aus. Android fragt trotzdem nach der Erlaubnis, Audio aufzunehmen."
                }
                Note {
                    objectName: "microphoneNote"
                    text: page.music === null ? "" : page.music.microphoneObstacle !== "" ? (page.music.notice === "" ? page.music.microphoneObstacle : "")
                          : "Für das Mikrofon muss die Musik aus einem Lautsprecher kommen und das Handy offen liegen. Es ist immer das eingebaute."
                    visible: text !== ""
                }
                Note {
                    objectName: "privacyNote"
                    text: "Der Ton bleibt im Arbeitsspeicher dieses Handys und wird sofort wieder verworfen. Mobeatz speichert und verschickt ihn nicht. Zugehört wird nur, wenn du es hier einschaltest: ohne Training nur auf dieser Seite, im Training bis zum Ende."
                }
            }
        }
    }
}
