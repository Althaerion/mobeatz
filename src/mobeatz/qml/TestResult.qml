import QtQuick 2.15
import "."
import "trainingtext.js" as Texts

// The result of a Standardtest, what it says beside the earlier ones, and the list of those
Rectangle {
    id: card
    objectName: "testResult"
    property var test: ({}) // StandardTests.result()
    signal opened(string id) // of another test
    readonly property bool counts: test.counts === true

    height: column.height + 28
    radius: 16
    color: Style.card

    // Of the rounded values, they stand beside it
    function rise(test) {
        var bpm = Math.round(test.secondHeart) - Math.round(test.firstHeart)
        return isNaN(bpm) ? "–" : (bpm < 0 ? "−" : "+") + Math.abs(bpm)
    }

    component Line: Text {
        width: parent.width
        color: Style.dimText
        wrapMode: Text.WordWrap
        font { family: Style.textFont; pixelSize: 15 }
    }

    Column {
        id: column
        x: 14; y: 14
        width: parent.width - 28
        spacing: 8

        Line {
            text: "Standardtest, Stufe " + (card.test.level || 0)
            color: Style.text
            font { family: Style.boldFont; bold: true; pixelSize: 17 }
        }
        Line {
            objectName: "testStatement"
            text: card.counts ? card.test.comparison || "" : "Nicht gewertet"
            color: card.counts ? Style.text : Style.accent
            font { family: Style.numberFont; pixelSize: 19 }
        }
        Line {
            objectName: "testReasons"
            visible: !card.counts
            text: (card.test.reasons || []).join("\n")
            color: Style.text
        }
        Grid {
            id: values
            width: parent.width
            visible: card.test.power > 0 || card.test.heart > 0
            columns: 2
            spacing: 8
            Repeater {
                model: [
                    { name: "Effizienz", value: Texts.number(card.test.efficiency, 2), unit: "W je bpm" },
                    { name: "Leistung", value: Texts.number(card.test.power), unit: "W im Schnitt" },
                    { name: "Puls", value: Texts.number(card.test.heart), unit: "bpm im Schnitt" },
                    { name: "Pulsanstieg", value: card.rise(card.test),
                      unit: "bpm, von " + Texts.number(card.test.firstHeart) + " auf " + Texts.number(card.test.secondHeart) }
                ]
                Column {
                    width: (values.width - values.spacing) / 2
                    Line { text: modelData.name; font.pixelSize: 14 }
                    Line {
                        objectName: "test-" + modelData.name
                        text: modelData.value
                        color: Style.text
                        font { family: Style.numberFont; pixelSize: 21 }
                    }
                    Line { text: modelData.unit; font.pixelSize: 13 }
                }
            }
        }
        Line {
            visible: values.visible
            text: "Gewertet sind nur die 20 Minuten nach dem Aufwärmen. Der Pulsanstieg vergleicht ihre erste und zweite Hälfte."
            font.pixelSize: 14
        }
        Line {
            objectName: "testLevelNote"
            visible: values.visible && card.test.levelReported === false
            text: "Der Trainer hat keine Stufe gemeldet. Ob wirklich Stufe " + (card.test.level || 0) + " eingestellt war, weiß die App nicht."
            color: Style.accent
        }
        Line {
            objectName: "testTrend"
            visible: text !== ""
            text: card.test.trend || ""
        }

        Line {
            visible: others.count > 0
            topPadding: 6
            text: "Andere Tests auf dieser Stufe"
            color: Style.text
            font { family: Style.boldFont; bold: true; pixelSize: 16 }
        }
        Repeater {
            id: others
            model: card.test.others || []
            Rectangle {
                id: other
                objectName: "otherTest" + index
                readonly property var entry: modelData
                width: column.width
                height: otherColumn.height + 16
                radius: 12
                color: mouse.pressed ? Qt.darker(Style.ground, 1.2) : Style.ground
                Accessible.role: Accessible.Button
                Accessible.name: date.text + ". " + numbers.text + " " + remark.text
                Accessible.onPressAction: card.opened(entry.id)
                Column {
                    id: otherColumn
                    x: 12; y: 8
                    width: parent.width - 24
                    Line {
                        id: date
                        text: Qt.formatDateTime(other.entry.start, "dd.MM.yyyy")
                              + (other.entry.efficiency > 0 ? ": " + Texts.number(other.entry.efficiency, 2) + " W je bpm" : "")
                        color: Style.text
                        font { family: Style.boldFont; bold: true; pixelSize: 16 }
                    }
                    Line {
                        id: numbers
                        visible: text !== ""
                        text: other.entry.power > 0 ? Texts.number(other.entry.power) + " W, " + Texts.number(other.entry.heart)
                                                      + " bpm, Pulsanstieg " + card.rise(other.entry) + " bpm" : ""
                    }
                    Line {
                        id: remark
                        objectName: "otherRemark" + index
                        visible: text !== ""
                        text: !other.entry.counts ? "Nicht gewertet: " + other.entry.reasons.join(" ")
                              : other.entry.difference !== "" ? "Nicht vergleichbar: " + other.entry.difference : ""
                        color: Style.accent
                    }
                }
                MouseArea { id: mouse; anchors.fill: parent; onClicked: card.opened(other.entry.id) }
            }
        }
    }
}
