import QtQuick 2.15
import "."
import "trainingtext.js" as Texts

// Factors on watts and cadence for a training with wrong values, shown before they are applied
Rectangle {
    id: page
    objectName: "correctionPage"
    property QtObject trainings // TrainingStore
    property var training: ({}) // TrainingStore.details()
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0
    signal closeRequested()

    property real powerFactor: training.powerFactor || 1
    property real cadenceFactor: training.cadenceFactor || 1
    readonly property var preview: trainings && training.id ? trainings.preview(training.id, powerFactor, cadenceFactor) : ({})
    readonly property bool landscape: width > height
    color: Style.ground

    function stepped(factor, by) { return Math.min(10, Math.max(0.1, Math.round((factor + by) * 100) / 100)) }
    function apply(power, cadence) {
        if (trainings.correct(training.id, power, cadence))
            closeRequested()
        else
            errorText.visible = true
    }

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
    component Factor: Column {
        id: factor
        property string name
        property string label
        property real value
        signal chosen(real value)
        spacing: 4
        Heading { text: factor.label }
        Row {
            spacing: 8
            FrameButton { objectName: factor.name + "-less"; text: "−"; fill: Style.card; Accessible.name: factor.label + " kleiner"; onClicked: factor.chosen(page.stepped(factor.value, -0.05)) }
            Text {
                objectName: factor.name + "Value"
                width: 84
                height: 48
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                text: "× " + Texts.number(factor.value, 2)
                color: Style.text
                font { family: Style.numberFont; pixelSize: 21 }
            }
            FrameButton { objectName: factor.name + "-more"; text: "+"; fill: Style.card; Accessible.name: factor.label + " größer"; onClicked: factor.chosen(page.stepped(factor.value, 0.05)) }
        }
        Flow {
            width: parent.width
            spacing: 6
            Repeater {
                model: [{ id: "half", name: "Halbieren", value: 0.5 }, { id: "one", name: "Wie gemessen", value: 1 }, { id: "double", name: "Verdoppeln", value: 2 }]
                Choice {
                    objectName: factor.name + "-" + modelData.id
                    text: modelData.name
                    selected: factor.value === modelData.value
                    onClicked: factor.chosen(modelData.value)
                }
            }
        }
    }

    Item {
        anchors {
            fill: parent
            leftMargin: page.insetLeft + 16; rightMargin: page.insetRight + 16
            topMargin: page.insetTop + 8; bottomMargin: page.insetBottom + 8
        }
        Text {
            anchors.verticalCenter: cancelButton.verticalCenter
            text: "Werte korrigieren"
            color: Style.text
            font { family: Style.numberFont; pixelSize: 24 }
        }
        FrameButton {
            id: cancelButton
            objectName: "cancelCorrectionButton"
            anchors.right: page.landscape ? applyButton.left : parent.right
            anchors.rightMargin: page.landscape ? 8 : 0
            text: "Abbrechen"
            onClicked: page.closeRequested()
        }
        FrameButton {
            id: applyButton
            objectName: "applyCorrectionButton"
            x: page.landscape ? parent.width - width : 0
            y: page.landscape ? 0 : parent.height - height
            width: page.landscape ? implicitWidth : parent.width
            text: "Übernehmen"
            fill: Style.accent; ink: Style.ink
            onClicked: page.apply(page.powerFactor, page.cadenceFactor)
        }

        Flickable {
            anchors { fill: parent; topMargin: 56; bottomMargin: page.landscape ? 0 : 56 }
            contentHeight: content.height
            boundsBehavior: Flickable.StopAtBounds
            clip: true

            Grid {
                id: content
                width: parent.width
                columns: page.landscape ? 2 : 1
                columnSpacing: 32
                rowSpacing: 16
                readonly property real columnWidth: page.landscape ? (width - columnSpacing) / 2 : width

                Column {
                    width: content.columnWidth
                    spacing: 10
                    Note { width: parent.width; text: "Die Datei bleibt, wie sie ist. Du kannst die Korrektur jederzeit zurücknehmen." }
                    Text {
                        id: errorText
                        visible: false
                        text: "Das ließ sich nicht speichern."
                        color: "#ff9a8a"
                        font { family: Style.boldFont; bold: true; pixelSize: 15 }
                    }
                    Factor { width: parent.width; name: "powerFactor"; label: "Leistung (Watt)"; value: page.powerFactor; onChosen: page.powerFactor = value }
                    Factor { width: parent.width; name: "cadenceFactor"; label: "Tritte (UPM)"; value: page.cadenceFactor; onChosen: page.cadenceFactor = value }
                    FrameButton {
                        objectName: "resetCorrectionButton"
                        visible: page.training.corrected === true
                        text: "Korrektur zurücknehmen"
                        fill: Style.card
                        onClicked: page.apply(1, 1)
                    }
                }

                Column {
                    width: content.columnWidth
                    spacing: 8
                    Heading { text: "Vorschau" }
                    Note { width: parent.width; text: "in der Datei → nach der Korrektur"; font.pixelSize: 14 }
                    Repeater {
                        model: [{ id: "previewPower", name: "Leistung im Schnitt", key: "averagePower", unit: " W", decimals: 0 },
                                { id: "previewHighest", name: "Höchste Leistung", key: "highestPower", unit: " W", decimals: 0 },
                                { id: "previewCadence", name: "Tritte im Schnitt", key: "averageCadence", unit: " UPM", decimals: 0 },
                                { id: "previewEfficiency", name: "Effizienz", key: "efficiency", unit: " W je bpm", decimals: 2 }]
                        Rectangle {
                            width: parent.width
                            height: 46
                            radius: 12
                            color: Style.card
                            Note { x: 12; anchors.verticalCenter: parent.verticalCenter; text: modelData.name }
                            Text {
                                objectName: modelData.id
                                anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
                                text: Texts.number(page.preview[modelData.key + "Before"], modelData.decimals) + " → "
                                      + Texts.number(page.preview[modelData.key], modelData.decimals) + modelData.unit
                                color: Style.text
                                font { family: Style.boldFont; bold: true; pixelSize: 16 }
                            }
                        }
                    }
                    TrainingChart { width: parent.width; label: "Leistung korrigiert"; unit: "W"; values: page.preview.power || []; ink: "#d9774f"; area: true }
                }
            }
        }
    }
}
