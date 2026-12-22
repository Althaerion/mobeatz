import QtQuick 2.15
import "."

// Compares what the trainer sends with what is shown, and switches the evaluation mode. Lies over the views
Rectangle {
    id: page
    objectName: "evaluationPage"
    property QtObject live       // LiveState
    property QtObject evaluation // EvaluationState
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0
    signal closed()

    readonly property bool wide: width > height
    readonly property real margin: 20
    color: Style.ground

    MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: wheel.accepted = true } // nothing reaches the view below

    Item {
        id: header
        x: page.insetLeft + page.margin
        y: Math.max(8, page.insetTop)
        width: page.width - page.insetLeft - page.insetRight - 2 * page.margin
        height: 48
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "Werte prüfen"
            color: Style.text
            font { family: Style.numberFont; pixelSize: 26 }
        }
        FrameButton {
            objectName: "closeEvaluation"
            anchors.right: parent.right
            text: "Fertig"
            fill: Style.card
            onClicked: page.closed()
        }
    }

    Flickable {
        anchors { top: header.bottom; topMargin: 12; bottom: parent.bottom; left: header.left; right: header.right }
        contentHeight: content.height + page.insetBottom + 16
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        Grid {
            id: content
            width: parent.width
            columns: page.wide ? 2 : 1
            columnSpacing: 20
            rowSpacing: 16
            readonly property real half: page.wide ? (width - columnSpacing) / 2 : width

            Column {
                width: content.half
                spacing: 12

                Rectangle { // the comparison
                    width: parent.width
                    height: table.height + 28
                    radius: 20
                    color: Style.card
                    Column {
                        id: table
                        x: 18; y: 14
                        width: parent.width - 36
                        spacing: 8
                        readonly property real numberWidth: Math.min(120, width * 0.3)
                        Row {
                            Item { width: table.width - 2 * table.numberWidth; height: 1 }
                            Repeater {
                                model: ["Rohwert", "Angezeigt"]
                                Text {
                                    width: table.numberWidth
                                    horizontalAlignment: Text.AlignRight
                                    text: modelData
                                    color: Style.dimText
                                    font { family: Style.textFont; pixelSize: 15 }
                                }
                            }
                        }
                        Repeater {
                            model: page.evaluation ? page.evaluation.values.length : 0
                            Row {
                                id: row
                                readonly property var entry: page.evaluation.values[index] || ({ metric: "", raw: "–", source: "" })
                                readonly property QtObject metric: page.live ? page.live.metric(entry.metric) : null
                                Accessible.role: Accessible.StaticText
                                Accessible.name: name.text + ": Rohwert " + raw.text + ", angezeigt " + shown.text + ", " + source.text
                                Column {
                                    width: table.width - 2 * table.numberWidth
                                    anchors.verticalCenter: parent.verticalCenter
                                    Text {
                                        id: name
                                        text: row.metric ? row.metric.label : ""
                                        color: Style.text
                                        font { family: Style.boldFont; bold: true; pixelSize: 18 }
                                    }
                                    Text {
                                        id: source
                                        objectName: "source_" + row.entry.metric
                                        width: parent.width
                                        text: row.entry.source
                                        color: Style.dimText
                                        wrapMode: Text.WordWrap
                                        font { family: Style.textFont; pixelSize: 14 }
                                    }
                                }
                                Text {
                                    id: raw
                                    objectName: "raw_" + row.entry.metric
                                    width: table.numberWidth
                                    anchors.verticalCenter: parent.verticalCenter
                                    horizontalAlignment: Text.AlignRight
                                    text: row.entry.raw
                                    color: Style.dimText
                                    fontSizeMode: Text.HorizontalFit
                                    minimumPixelSize: 10
                                    font { family: Style.numberFont; pixelSize: 28 }
                                }
                                Text {
                                    id: shown
                                    objectName: "shown_" + row.entry.metric
                                    width: table.numberWidth
                                    anchors.verticalCenter: parent.verticalCenter
                                    horizontalAlignment: Text.AlignRight
                                    text: row.metric ? row.metric.text : "–"
                                    color: Style.text
                                    fontSizeMode: Text.HorizontalFit
                                    minimumPixelSize: 10
                                    font { family: Style.numberFont; pixelSize: 28 }
                                }
                            }
                        }
                    }
                }
                Rectangle { // old gains of QZ
                    objectName: "gainsWarning"
                    width: parent.width
                    height: warning.height + 24
                    visible: page.evaluation !== null && page.evaluation.gains.length > 0
                    radius: 16
                    color: Style.accent
                    Text {
                        id: warning
                        x: 18; y: 12
                        width: parent.width - 36
                        text: page.evaluation ? "In den QZ-Einstellungen verändern alte Faktoren die Werte: "
                                                + page.evaluation.gains.join(", ") + ". „Rohwerte“ umgeht sie." : ""
                        color: Style.ink
                        wrapMode: Text.WordWrap
                        font { family: Style.textFont; pixelSize: 16 }
                    }
                }
                Text {
                    width: parent.width
                    text: "Bei der Trittfrequenz senden viele Trainer Schritte pro Minute. Zwei Schritte sind eine Umdrehung."
                    color: Style.dimText
                    wrapMode: Text.WordWrap
                    font { family: Style.textFont; pixelSize: 15 }
                }
            }

            Column {
                width: content.half
                spacing: 8
                Repeater {
                    model: page.evaluation ? page.evaluation.modes : [] // constant, a new list would replace a pressed button
                    FrameButton {
                        objectName: "mode_" + modelData.id
                        readonly property bool chosen: page.evaluation.mode === modelData.id
                        visible: page.evaluation.enabled
                        width: parent.width
                        text: modelData.name
                        fill: chosen ? Style.accent : Style.card
                        ink: chosen ? Style.ink : Style.text
                        Accessible.role: Accessible.RadioButton
                        Accessible.checked: chosen
                        onClicked: page.evaluation.setMode(modelData.id)
                    }
                }
                Text {
                    width: parent.width
                    text: !page.evaluation || !page.evaluation.enabled ? "Für diesen Trainer gibt es nur die Automatik."
                          : "Gilt ab jetzt" + (page.evaluation.remembered ? " und wird für diesen Trainer gemerkt" : "")
                            + ". Frühere Werte bleiben, wie sie sind."
                    color: Style.dimText
                    wrapMode: Text.WordWrap
                    font { family: Style.textFont; pixelSize: 15 }
                }
                Text {
                    objectName: "driver"
                    width: parent.width
                    text: "Treiber: " + (page.evaluation && page.evaluation.driver || "–")
                    color: Style.dimText
                    wrapMode: Text.WordWrap
                    font { family: Style.textFont; pixelSize: 15 }
                }
            }
        }
    }
}
