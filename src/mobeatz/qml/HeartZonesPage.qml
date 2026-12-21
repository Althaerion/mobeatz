import QtQuick 2.15
import "."

// The page of the heart rate zones: what the person enters and the five zones with their movable limits
Rectangle {
    id: page
    objectName: "heartZonesPage"
    property QtObject app // MobeatzApp
    property QtObject zones: app ? app.zones : null // HeartZoneEditor
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0
    signal closeRequested()

    readonly property bool landscape: width > height
    readonly property var zoneColors: ["#9fd0cf", "#7cc3a8", "#f3b25e", "#ea6f4c", "#b32650"]
    color: Style.ground

    function save() {
        errorText.text = zones.save(ageField.text, restingField.text, maximumField.text)
        if (errorText.text === "") {
            Qt.inputMethod.hide()
            return true
        }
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
    component Field: Item {
        property alias text: input.text
        property string label
        property string hint
        property Item box: input
        height: 48
        Column {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - 108
            Text { text: label; color: Style.text; font { family: Style.boldFont; bold: true; pixelSize: 17 } }
            Note { text: hint; width: parent.width; font.pixelSize: 13 }
        }
        Rectangle {
            anchors.right: parent.right
            width: 96; height: 48
            radius: 12
            color: Style.card
            border { width: input.activeFocus ? 2 : 0; color: Style.accent }
            TextInput {
                id: input
                anchors.fill: parent
                horizontalAlignment: TextInput.AlignHCenter
                verticalAlignment: TextInput.AlignVCenter
                inputMethodHints: Qt.ImhDigitsOnly
                maximumLength: 3
                selectByMouse: true
                color: Style.text
                font { family: Style.numberFont; pixelSize: 22 }
                Accessible.role: Accessible.EditableText
                Accessible.name: label
                onActiveFocusChanged: if (activeFocus) selectAll()
                onAccepted: page.save()
            }
        }
    }

    Item {
        anchors {
            fill: parent
            leftMargin: page.insetLeft + 16; rightMargin: page.insetRight + 16
            topMargin: page.insetTop + 8; bottomMargin: page.insetBottom + 8
        }

        Heading {
            anchors.verticalCenter: doneButton.verticalCenter
            text: "Pulszonen"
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
                    width: content.columnWidth
                    spacing: 8
                    Field {
                        id: ageField
                        objectName: "ageField"
                        width: parent.width
                        label: "Alter"
                        hint: "in Jahren"
                        text: page.zones ? page.typed(page.zones.age) : ""
                    }
                    Field {
                        id: restingField
                        objectName: "restingField"
                        width: parent.width
                        label: "Ruhepuls"
                        hint: "bpm, leer wenn unbekannt"
                        text: page.zones ? page.typed(page.zones.restingHeartRate) : ""
                    }
                    Field {
                        id: maximumField
                        objectName: "maximumField"
                        width: parent.width
                        label: "Maximalpuls"
                        hint: "bpm, leer wird geschätzt"
                        text: page.zones ? page.typed(page.zones.maximumHeartRate) : ""
                    }
                    Text {
                        id: errorText
                        objectName: "errorText"
                        width: parent.width
                        visible: text !== ""
                        color: "#ff9a8a"
                        wrapMode: Text.WordWrap
                        font { family: Style.boldFont; bold: true; pixelSize: 15 }
                        Accessible.role: Accessible.AlertMessage
                        Accessible.name: text
                    }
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
                                color: page.zoneColors[index]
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
            }
        }
    }
}
