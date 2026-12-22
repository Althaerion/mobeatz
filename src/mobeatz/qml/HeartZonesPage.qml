import QtQuick 2.15
import "."

// The page of the heart rate zones: what the person enters, also weight and height, and the five zones with their movable limits
Rectangle {
    id: page
    objectName: "heartZonesPage"
    property QtObject app // MobeatzApp
    property QtObject zones: app ? app.zones : null // HeartZoneEditor
    property QtObject body: app ? app.body : null // BodyData
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0
    signal closeRequested()

    readonly property bool landscape: width > height
    color: Style.ground

    function save() {
        Qt.inputMethod.commit() // what is still being typed
        errorText.text = zones.save(ageField.text, restingField.text, maximumField.text)
        bodyError.text = body ? bodyFields.save() : ""
        if (errorText.text === "" && bodyError.text === "") {
            Qt.inputMethod.hide()
            return true
        }
        var wrong = errorText.text !== "" ? pulseColumn : bodyColumn
        scroll.contentY = Math.max(0, Math.min(wrong.mapToItem(content, 0, 0).y, scroll.contentHeight - scroll.height))
        return false
    }
    function typed(value) { return value > 0 ? String(value) : "" }

    MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: wheel.accepted = true } // nothing reaches the page below

    component Heading: Text {
        color: Style.text
        font { family: Style.numberFont; pixelSize: 24 }
    }
    component Note: Text {
        color: Style.dimText
        wrapMode: Text.WordWrap
        font { family: Style.textFont; pixelSize: 15 }
    }
    component ErrorText: Text {
        width: parent.width
        visible: text !== ""
        color: "#ff9a8a"
        wrapMode: Text.WordWrap
        font { family: Style.boldFont; bold: true; pixelSize: 15 }
        Accessible.role: Accessible.AlertMessage
        Accessible.name: text
    }

    Item {
        anchors {
            fill: parent
            leftMargin: page.insetLeft + 16; rightMargin: page.insetRight + 16
            topMargin: page.insetTop + 8; bottomMargin: page.insetBottom + 8
        }

        Heading {
            anchors.verticalCenter: doneButton.verticalCenter
            text: "Pulszonen und Körper"
        }
        FrameButton {
            id: doneButton
            objectName: "doneButton"
            anchors.right: parent.right
            text: "Fertig"
            fill: Style.accent; ink: Style.ink
            onClicked: if (page.save()) page.closeRequested()
        }

        Flickable {
            id: scroll
            anchors { fill: parent; topMargin: doneButton.height + 8 }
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
                    id: pulseColumn
                    width: content.columnWidth
                    spacing: 8
                    NumberField {
                        id: ageField
                        objectName: "ageField"
                        width: parent.width
                        label: "Alter"
                        hint: "in Jahren"
                        text: page.zones ? page.typed(page.zones.age) : ""
                        onAccepted: page.save()
                    }
                    NumberField {
                        id: restingField
                        objectName: "restingField"
                        width: parent.width
                        label: "Ruhepuls"
                        hint: "bpm, leer wenn unbekannt"
                        text: page.zones ? page.typed(page.zones.restingHeartRate) : ""
                        onAccepted: page.save()
                    }
                    NumberField {
                        id: maximumField
                        objectName: "maximumField"
                        width: parent.width
                        label: "Maximalpuls"
                        hint: "bpm, leer wird geschätzt"
                        text: page.zones ? page.typed(page.zones.maximumHeartRate) : ""
                        onAccepted: page.save()
                    }
                    ErrorText { id: errorText; objectName: "errorText" }
                    FrameButton {
                        objectName: "saveButton"
                        width: parent.width
                        text: "Übernehmen"
                        onClicked: page.save()
                    }
                    FrameButton {
                        objectName: "resetButton"
                        width: parent.width
                        visible: page.zones !== null && page.zones.moved
                        text: "Verschobene Grenzen zurücksetzen"
                        onClicked: page.zones.reset()
                    }
                }

                Column {
                    width: content.columnWidth
                    spacing: 4
                    Repeater {
                        model: 5
                        Rectangle {
                            id: row
                            readonly property int zone: index + 1
                            readonly property int limit: page.zones ? page.zones.limits[index] : 0
                            width: parent.width
                            height: 52
                            radius: 14
                            color: Style.card
                            Rectangle {
                                x: 8
                                anchors.verticalCenter: parent.verticalCenter
                                width: 12; height: 36; radius: 6
                                color: Style.zoneColors[index]
                            }
                            Column {
                                x: 30
                                anchors.verticalCenter: parent.verticalCenter
                                Text {
                                    text: "Zone " + row.zone + " · " + (page.zones ? page.zones.zoneName(row.zone) : "")
                                    color: Style.dimText
                                    font { family: Style.textFont; pixelSize: 14 }
                                }
                                Text {
                                    objectName: "limit" + row.zone
                                    text: "ab " + row.limit + " bpm"
                                    color: Style.text
                                    font { family: Style.numberFont; pixelSize: 19 }
                                }
                            }
                            Row {
                                anchors { right: parent.right; rightMargin: 2; verticalCenter: parent.verticalCenter }
                                spacing: 4
                                FrameButton {
                                    objectName: "lower" + row.zone
                                    text: "−"
                                    Accessible.name: "Zone " + row.zone + " niedriger"
                                    autoRepeat: true
                                    onClicked: page.zones.moveLimit(row.zone, row.limit - 1)
                                }
                                FrameButton {
                                    objectName: "higher" + row.zone
                                    text: "+"
                                    Accessible.name: "Zone " + row.zone + " höher"
                                    autoRepeat: true
                                    onClicked: page.zones.moveLimit(row.zone, row.limit + 1)
                                }
                            }
                        }
                    }
                    Note {
                        objectName: "maximumText"
                        width: parent.width
                        topPadding: 4
                        text: !page.zones ? "" : "Maximalpuls " + page.zones.maximum
                                                 + (page.zones.estimated ? ", geschätzt aus dem Alter" : "")
                    }
                    Note { width: parent.width; text: "Was unter Zone 1 liegt, zählt als Zone 1." }
                }

                // Below age and resting heart rate, in portrait below the zones
                Column {
                    id: bodyColumn
                    parent: page.landscape ? pulseColumn : content
                    width: content.columnWidth
                    visible: page.body !== null
                    topPadding: 8
                    spacing: 8
                    Heading { text: "Körper" }
                    Note { width: parent.width; text: "Damit rechnet Mobeatz deine Kalorien." }
                    ErrorText { id: bodyError; objectName: "bodyError" }
                    BodyFields {
                        id: bodyFields
                        width: parent.width
                        body: page.body
                        onAccepted: page.save()
                    }
                    Note {
                        width: parent.width
                        topPadding: 8
                        text: "Nach dem Gewicht fragen, wenn du es so lange nicht geprüft hast"
                    }
                    Flow {
                        width: parent.width
                        spacing: 8
                        Repeater {
                            model: [{ days: 14, text: "2 Wochen" }, { days: 30, text: "1 Monat" }, { days: 60, text: "2 Monate" },
                                    { days: 90, text: "3 Monate" }, { days: 0, text: "Aus" }]
                            Choice {
                                objectName: "interval" + modelData.days
                                text: modelData.text
                                selected: page.body !== null && page.body.reminderDays === modelData.days
                                onClicked: page.body.reminderDays = modelData.days
                            }
                        }
                    }
                }
            }
        }
    }
}
