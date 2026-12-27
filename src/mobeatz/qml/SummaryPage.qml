import QtQuick 2.15
import "."
import "trainingtext.js" as Texts

// What the training that has just ended has brought (Zusammenfassung). It is stored already, the page can be left at
// any time. The form with name and Trainingsart follows
MobeatzPage {
    id: page
    objectName: "summaryPage"
    property var summary: ({}) // TrainingSummary.result
    readonly property bool read: summary.read === true // the file, what is known without it is there before
    readonly property var similar: summary.similar || ({})
    readonly property bool compares: similar.id !== undefined
    readonly property bool hasPulse: summary.averageHeart > 0
    readonly property var bestNames: ({ best5: "Beste 5 Minuten", best20: "Beste 20 Minuten", longest: "Längstes Training",
                                        efficiency: "Beste Effizienz" })

    title: "Zusammenfassung"
    closeText: "Weiter"
    closeButton.objectName: "continueButton"

    function valueText(key, value) {
        return key === "seconds" || key === "longest" ? Texts.duration(Math.round(value || 0))
             : key === "efficiency" ? Texts.number(value, 2)
             : key === "efficiencyDrop" ? Texts.signed(value) : Texts.number(value)
    }
    function bestText(id, value) {
        return valueText(id, value) + (id === "longest" ? "" : id === "efficiency" ? " W je bpm" : " W")
    }

    component Heading: Text {
        color: Style.text
        font { family: Style.boldFont; bold: true; pixelSize: 17 }
        Accessible.role: Accessible.Heading
        Accessible.name: text
    }
    component Note: Text {
        width: parent.width
        color: Style.dimText
        wrapMode: Text.WordWrap
        font { family: Style.textFont; pixelSize: 15 }
    }

    Flickable {
        anchors.fill: parent
        contentHeight: content.height + 16
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        Column {
            id: content
            width: parent.width
            spacing: 16

            Note {
                objectName: "savedNote"
                text: page.summary.id === undefined ? "" : "Gespeichert: " + page.summary.title + (page.summary.simulated ? " (simuliert)" : "")
            }

            PulseRecoveryPanel {
                width: parent.width
                recovery: page.app ? page.app.recovery : null
                trainingId: page.summary.id || ""
                landscape: page.landscape
            }

            FtpSuggestionPanel {
                width: page.landscape ? columns.columnWidth : parent.width
                suggestion: page.app && page.summary.simulated === false ? page.app.ftpSuggestion : null
            }

            Grid {
                id: columns
                width: parent.width
                columns: page.landscape ? 2 : 1
                columnSpacing: 32
                rowSpacing: 20
                readonly property real columnWidth: page.landscape ? (width - columnSpacing) / 2 : width

                Column {
                    width: columns.columnWidth
                    spacing: 10
                    Text {
                        objectName: "comparisonText"
                        width: parent.width
                        visible: text !== ""
                        text: page.summary.comparison || ""
                        color: page.compares ? Style.text : Style.dimText
                        wrapMode: Text.WordWrap
                        font { family: page.compares ? Style.boldFont : Style.textFont; bold: page.compares; pixelSize: page.compares ? 18 : 15 }
                    }
                    Column {
                        id: table
                        width: parent.width
                        readonly property real valueWidth: 88
                        Item {
                            width: parent.width
                            height: 24
                            visible: page.compares
                            Note {
                                objectName: "beforeDate"
                                anchors.right: parent.right
                                width: table.valueWidth
                                horizontalAlignment: Text.AlignRight
                                text: page.compares ? Qt.formatDate(page.similar.start, "dd.MM.yy") : ""
                                font.pixelSize: 13
                            }
                            Note {
                                anchors { right: parent.right; rightMargin: table.valueWidth }
                                width: table.valueWidth
                                horizontalAlignment: Text.AlignRight
                                text: "Jetzt"
                                font.pixelSize: 13
                            }
                        }
                        Repeater {
                            model: [
                                { key: "seconds", name: "Dauer", unit: "" },
                                { key: "averagePower", name: "Leistung", unit: "W im Schnitt" },
                                { key: "averageHeart", name: "Puls", unit: "bpm im Schnitt" },
                                { key: "efficiency", name: "Effizienz", unit: "W je bpm" }
                            ].concat(page.read && !isNaN(page.summary.efficiencyDrop)
                                     ? [{ key: "efficiencyDrop", name: "Effizienzabfall", unit: "%, zweite Hälfte gegen erste" }] : [],
                                     page.read && !isNaN(page.summary.pulseAtPower)
                                     ? [{ key: "pulseAtPower", name: "Puls bei 150 Watt", unit: "bpm" }] : [])
                            Item {
                                width: table.width
                                height: 46
                                Accessible.role: Accessible.StaticText
                                Accessible.name: modelData.name + " " + now.text + " " + modelData.unit
                                                 + (page.compares ? ", beim ähnlichen Training " + before.text : "")
                                Rectangle { width: parent.width; height: 1; color: Style.dimText; opacity: 0.25 }
                                Column {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: parent.width - (page.compares ? 2 : 1) * table.valueWidth
                                    Text {
                                        text: modelData.name
                                        color: Style.text
                                        font { family: Style.textFont; pixelSize: 16 }
                                    }
                                    Note { visible: text !== ""; text: modelData.unit; font.pixelSize: 12 }
                                }
                                Text {
                                    id: now
                                    objectName: "summary-" + modelData.key
                                    anchors { right: parent.right; rightMargin: page.compares ? table.valueWidth : 0; verticalCenter: parent.verticalCenter }
                                    text: page.valueText(modelData.key, page.summary[modelData.key])
                                    color: Style.text
                                    font { family: Style.numberFont; pixelSize: 20 }
                                }
                                Text {
                                    id: before
                                    objectName: "before-" + modelData.key
                                    visible: page.compares
                                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                                    text: page.valueText(modelData.key, page.similar[modelData.key])
                                    color: Style.dimText
                                    font { family: Style.boldFont; bold: true; pixelSize: 17 }
                                }
                            }
                        }
                    }
                    Note {
                        visible: page.compares
                        text: "Ähnlich heißt: gleiches Gerät, ähnliche Dauer und dieselbe Vorgabe oder etwa dieselbe Pulszone. "
                              + "Ein einzelner Unterschied sagt wenig, Schlaf, Hitze und Tagesform spielen mit."
                        font.pixelSize: 14
                    }
                }

                Column {
                    width: columns.columnWidth
                    spacing: 10
                    Heading { text: "Neue Bestwerte"; visible: bests.count > 0 }
                    Repeater {
                        id: bests
                        model: page.summary.bests || []
                        Rectangle {
                            objectName: "newBest-" + modelData.id
                            width: columns.columnWidth
                            height: bestTexts.height + 18
                            radius: 14
                            color: Style.card
                            Accessible.role: Accessible.StaticText
                            Accessible.name: page.bestNames[modelData.id] + ", " + value.text + ", " + earlier.text
                            Column {
                                id: bestTexts
                                x: 14
                                anchors.verticalCenter: parent.verticalCenter
                                width: parent.width - 42 - value.width
                                Text { text: page.bestNames[modelData.id]; color: Style.text; font { family: Style.textFont; pixelSize: 16 } }
                                Note {
                                    id: earlier
                                    objectName: "newBestBefore-" + modelData.id
                                    text: (modelData.id === "efficiency" ? "Unter ähnlichen bisher " + page.valueText(modelData.id, modelData.before)
                                                                           : "Bisher " + page.bestText(modelData.id, modelData.before))
                                          + " am " + Qt.formatDate(modelData.date, "dd.MM.yyyy")
                                    font.pixelSize: 14
                                }
                            }
                            Text {
                                id: value
                                anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
                                text: page.bestText(modelData.id, modelData.value)
                                color: Style.accent
                                font { family: Style.boldFont; bold: true; pixelSize: 18 }
                            }
                        }
                    }
                    Note { objectName: "bestsNote"; visible: text !== ""; text: page.summary.bestsNote || "" }

                    Heading { text: "Zeit je Pulszone"; topPadding: 6; visible: page.summary.valid !== false }
                    Note { visible: !page.read; text: "Wird ausgewertet." }
                    Note {
                        objectName: "noPulseNote"
                        visible: page.read && page.summary.valid === true && !page.hasPulse
                        text: "In diesem Training wurde kein Puls gemessen."
                    }
                    ZoneTimes {
                        width: parent.width
                        visible: seconds.length > 0
                        seconds: page.summary.valid === true && page.hasPulse ? page.summary.zoneSeconds : []
                        limits: page.summary.zoneLimits || []
                    }
                }
            }
        }
    }
}
