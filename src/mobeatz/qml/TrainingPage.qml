import QtQuick 2.15
import "."
import "trainingtext.js" as Texts

// One stored training: values, courses, time in the zones and what the person has said about it
Rectangle {
    id: page
    objectName: "trainingPage"
    property var training // TrainingStore.details()
    property QtObject health // HealthConnect, null hides what became of the transfer
    readonly property var shown: training || ({})
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0
    property var test: ({}) // StandardTests.result(), empty if it was none
    signal testRequested(string id) // another test
    property bool templates: false // it can run along with the next or current training
    property bool isTemplate: false
    signal templateToggled()
    property bool replays: false // it can be trained again with its levels
    property bool isReplayed: false
    signal replayToggled()
    signal closeRequested()
    signal editRequested()
    signal deleteRequested()
    signal sendRequested()
    signal correctRequested()
    signal excludeRequested(bool excluded)

    readonly property bool landscape: width > height
    readonly property bool hasPulse: shown.averageHeart > 0
    readonly property int longestZone: Math.max.apply(null, [1].concat(shown.zoneSeconds || []))
    readonly property int zoneTotal: (shown.zoneSeconds || []).reduce(function (a, b) { return a + b }, 0)
    color: Style.ground

    MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: wheel.accepted = true } // nothing reaches the page below

    component Heading: Text {
        color: Style.text
        font { family: Style.boldFont; bold: true; pixelSize: 17 }
    }
    component Note: Text {
        color: Style.dimText
        wrapMode: Text.WordWrap
        font { family: Style.textFont; pixelSize: 15 }
    }

    Item {
        anchors {
            fill: parent
            leftMargin: page.insetLeft + 16; rightMargin: page.insetRight + 16
            topMargin: page.insetTop + 8; bottomMargin: page.insetBottom + 8
        }

        FrameButton {
            id: backButton
            objectName: "closeTrainingButton"
            text: "Zurück"
            onClicked: page.closeRequested()
        }
        FrameButton {
            objectName: "editButton"
            anchors.right: parent.right
            text: "Bearbeiten"
            onClicked: page.editRequested()
        }

        Flickable {
            anchors { fill: parent; topMargin: 56 }
            contentHeight: content.height
            boundsBehavior: Flickable.StopAtBounds
            clip: true

            Grid {
                id: content
                width: parent.width
                columns: page.landscape ? 2 : 1
                columnSpacing: 32
                rowSpacing: 20
                readonly property real columnWidth: page.landscape ? (width - columnSpacing) / 2 : width

                Column {
                    width: content.columnWidth
                    spacing: 8
                    Text {
                        objectName: "trainingTitle"
                        width: parent.width
                        text: page.shown.title || ""
                        color: Style.text
                        wrapMode: Text.Wrap
                        font { family: Style.numberFont; pixelSize: 24 }
                    }
                    Note {
                        width: parent.width
                        visible: text !== ""
                        text: [page.shown.name ? Qt.formatDateTime(page.shown.start, "dd.MM.yyyy, HH:mm") : "",
                               Texts.deviceName(page.shown.device),
                               Texts.kindName(page.shown.kind || ""),
                               page.shown.effort > 0 ? "Anstrengung " + page.shown.effort + " von 10" : "",
                               (page.shown.tags || []).join(", ")].filter(function (part) { return part !== "" }).join(" · ")
                    }
                    TestResult {
                        width: parent.width
                        visible: page.test.level !== undefined
                        test: page.test
                        onOpened: page.testRequested(id)
                    }
                    Note {
                        objectName: "correctedNote"
                        width: parent.width
                        visible: page.shown.corrected === true
                        text: "Korrigiert: Watt × " + Texts.number(page.shown.powerFactor, 2) + ", Tritte × " + Texts.number(page.shown.cadenceFactor, 2)
                        color: Style.accent
                    }
                    Note {
                        objectName: "excludedNote"
                        width: parent.width
                        visible: page.shown.excluded === true
                        text: "Vom Vergleich ausgeschlossen. Es zählt nicht in Vergleichen und Trends."
                        color: Style.accent
                    }
                    Flow {
                        width: parent.width
                        spacing: 8
                        FrameButton {
                            objectName: "templateToggle"
                            visible: !page.isReplayed && (page.isTemplate || page.templates && page.shown.valid === true && !page.shown.excluded)
                            text: page.isTemplate ? "Vorlage ausschalten" : "Als Vorlage mitlaufen lassen"
                            fill: Style.card
                            onClicked: page.templateToggled()
                        }
                        FrameButton {
                            objectName: "replayButton"
                            visible: page.isReplayed || (page.replays && page.shown.valid === true)
                            text: page.isReplayed ? "Nachfahren beenden" : "Nachfahren"
                            fill: Style.card
                            onClicked: page.replayToggled()
                        }
                        FrameButton {
                            objectName: "correctButton"
                            visible: page.shown.valid === true
                            text: "Werte korrigieren"
                            fill: Style.card
                            onClicked: page.correctRequested()
                        }
                        FrameButton {
                            objectName: "excludeButton"
                            text: page.shown.excluded === true ? "Wieder vergleichen" : "Vom Vergleich ausschließen"
                            fill: Style.card
                            onClicked: page.excludeRequested(page.shown.excluded !== true)
                        }
                    }
                    Note {
                        objectName: "evaluationText"
                        width: parent.width
                        visible: (page.shown.modes || []).length > 0
                        text: "Auswertung: " + (page.shown.modes || []).map(function (mode, i) {
                            return (i > 0 ? "ab " + Texts.duration(mode.second) + " " : "") + mode.name
                        }).join(", ")
                    }
                    Note {
                        objectName: "pulseControlText"
                        width: parent.width
                        visible: (page.shown.pulseControl || []).length > 0
                        text: "Pulsregelung:\n" + (page.shown.pulseControl || []).map(function (event) {
                            return Texts.duration(event.second) + " " + event.text
                        }).join("\n")
                    }
                    Note {
                        width: parent.width
                        visible: page.shown.simulated === true
                        text: "Simuliertes Training. Es zählt in keiner Statistik."
                        color: Style.accent
                    }
                    Note {
                        objectName: "fileMissing"
                        width: parent.width
                        visible: page.shown.valid === false
                        text: "Die Trainingsdatei fehlt oder ist beschädigt. Deshalb gibt es hier keine Verläufe und Zonen."
                        color: "#ff9a8a"
                    }

                    Grid {
                        id: values
                        width: parent.width
                        columns: 3
                        spacing: 8
                        Repeater {
                            model: [
                                { name: "Dauer", value: Texts.duration(page.shown.seconds || 0), unit: "" },
                                { name: "Leistung", value: Texts.number(page.shown.averagePower), unit: "W im Schnitt" },
                                { name: "Puls", value: Texts.number(page.shown.averageHeart), unit: "bpm im Schnitt" },
                                { name: "Effizienz", value: Texts.number(page.shown.efficiency, 2), unit: "W je bpm" },
                                { name: "Widerstand", value: Texts.number(page.shown.averageResistance, 1), unit: "im Schnitt" },
                                { name: "Tritte", value: Texts.number(page.shown.averageCadence), unit: "UPM im Schnitt" }
                            ]
                            Rectangle {
                                width: (values.width - 2 * values.spacing) / 3
                                height: 78
                                radius: 14
                                color: Style.card
                                Column {
                                    x: 12
                                    anchors.verticalCenter: parent.verticalCenter
                                    Note { text: modelData.name; font.pixelSize: 14 }
                                    Text {
                                        objectName: "value-" + modelData.name
                                        text: modelData.value
                                        color: Style.text
                                        font { family: Style.numberFont; pixelSize: 21 }
                                    }
                                    Note { text: modelData.unit; font.pixelSize: 12; visible: text !== "" }
                                }
                            }
                        }
                    }
                    Text {
                        width: parent.width
                        visible: text !== ""
                        topPadding: 4
                        text: page.shown.note || ""
                        textFormat: Text.PlainText
                        color: Style.text
                        wrapMode: Text.Wrap
                        font { family: Style.textFont; pixelSize: 17 }
                    }

                    Heading { text: "Health Connect"; topPadding: 8; visible: page.health !== null }
                    Note {
                        objectName: "transferText"
                        width: parent.width
                        visible: page.health !== null
                        readonly property string state: page.shown.transferState || ""
                        text: page.shown.simulated === true ? "Simulierte Trainings werden nie übertragen."
                              : state === "waiting" ? "Wird übertragen."
                              : state === "sent" ? ("Übertragen. " + page.shown.transferError).trim()
                              : state === "failed" ? "Fehlgeschlagen: " + page.shown.transferError
                              : "Nicht übertragen."
                        color: state === "failed" ? "#ff9a8a" : Style.dimText
                    }
                    FrameButton {
                        objectName: "sendButton"
                        visible: page.health !== null && page.shown.simulated !== true && page.shown.transferState !== "waiting"
                        text: page.shown.transferState ? "Erneut senden" : "Senden"
                        fill: Style.card
                        onClicked: page.sendRequested()
                    }

                    Heading { text: "Zeit je Pulszone"; topPadding: 8; visible: page.shown.valid === true }
                    Note {
                        visible: page.shown.valid === true && !page.hasPulse
                        width: parent.width
                        text: "In diesem Training wurde kein Puls gemessen."
                    }
                    Repeater {
                        model: page.hasPulse && page.shown.valid ? 5 : 0
                        Item {
                            id: zoneRow
                            readonly property int zone: 5 - index // the hardest on top, as on a scale
                            readonly property int seconds: page.shown.zoneSeconds[zone - 1]
                            width: parent.width
                            height: 34
                            Column {
                                width: 104
                                anchors.verticalCenter: parent.verticalCenter
                                Text {
                                    text: zoneRow.zone + " " + Texts.zoneNames[zoneRow.zone - 1]
                                    color: Style.text
                                    font { family: Style.textFont; pixelSize: 15 }
                                }
                                Note { text: "ab " + (page.shown.zoneLimits[zoneRow.zone - 1] || 0) + " bpm"; font.pixelSize: 12 }
                            }
                            Rectangle {
                                x: 108
                                anchors.verticalCenter: parent.verticalCenter
                                width: zoneRow.seconds > 0 ? Math.max(3, (parent.width - 108 - 104) * zoneRow.seconds / page.longestZone) : 0
                                height: 18
                                radius: 4
                                color: Style.zoneColors[zoneRow.zone - 1]
                            }
                            Text {
                                objectName: "zoneTime" + zoneRow.zone
                                anchors { right: percent.left; rightMargin: 6; verticalCenter: parent.verticalCenter }
                                text: Texts.duration(zoneRow.seconds)
                                color: Style.text
                                font { family: Style.boldFont; bold: true; pixelSize: 15 }
                            }
                            Note {
                                id: percent
                                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                                width: 40
                                horizontalAlignment: Text.AlignRight
                                text: Math.round(100 * zoneRow.seconds / Math.max(1, page.zoneTotal)) + " %"
                            }
                        }
                    }
                }

                Column {
                    width: content.columnWidth
                    spacing: 14
                    visible: page.shown.valid === true
                    TrainingChart { width: parent.width; label: "Leistung"; unit: "W"; values: page.shown.power || []; ink: "#d9774f"; area: true }
                    TrainingChart { width: parent.width; label: "Puls"; unit: "bpm"; values: page.shown.heart || []; ink: "#fffbe9" }
                    TrainingChart { width: parent.width; label: "Widerstand"; values: page.shown.resistance || []; ink: "#a08bb0"; steps: true }
                    Item {
                        width: parent.width
                        height: 18
                        Note { text: "0:00"; font.pixelSize: 13 }
                        Note { anchors.horizontalCenter: parent.horizontalCenter; text: Texts.duration(Math.round((page.shown.seconds || 0) / 2)); font.pixelSize: 13 }
                        Note { anchors.right: parent.right; text: Texts.duration(page.shown.seconds || 0); font.pixelSize: 13 }
                    }
                    PulsePowerPanel { objectName: "curvePanel"; width: parent.width; curve: page.shown.curve || ({}) }
                }

                FrameButton {
                    objectName: "deleteButton"
                    text: "Training löschen"
                    fill: Style.card
                    onClicked: page.deleteRequested()
                }
            }
        }
    }
}
