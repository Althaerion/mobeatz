import QtQuick 2.15
import "."
import "trainingtext.js" as Texts

// What a person says about a training: after it, and later from its page. All of it can stay empty
Rectangle {
    id: form
    objectName: "trainingForm"
    property QtObject trainings // TrainingStore
    property var training: ({}) // TrainingStore.details()
    property bool isNew: false
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0
    signal closeRequested()

    property string kind: training.kind || ""
    property int effort: training.effort || 0
    property string device: training.device || "crosstrainer"
    readonly property bool landscape: width > height
    readonly property var usedTags: trainings ? trainings.tags : []
    color: Style.ground

    function typedTags() {
        return tagsBox.input.text.split(",").map(function (tag) { return tag.trim() }).filter(function (tag) { return tag !== "" })
    }
    function hasTag(tag) {
        return typedTags().some(function (typed) { return typed.toLowerCase() === tag.toLowerCase() })
    }
    function toggleTag(tag) {
        var tags = typedTags()
        tagsBox.input.text = (hasTag(tag) ? tags.filter(function (typed) { return typed.toLowerCase() !== tag.toLowerCase() })
                                      : tags.concat([tag])).join(", ")
    }
    function save() {
        Qt.inputMethod.commit()
        Qt.inputMethod.hide()
        if (trainings.edit(training.id, { name: nameBox.input.text, kind: kind, effort: effort, device: device, tags: tagsBox.input.text, note: noteBox.input.text }))
            closeRequested()
        else
            errorText.visible = true
    }

    MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: wheel.accepted = true } // nothing reaches the page below

    component Label: Text {
        color: Style.text
        font { family: Style.boldFont; bold: true; pixelSize: 16 }
    }
    component Field: Rectangle {
        property alias input: edit
        property string hint
        property string name
        height: Math.max(48, edit.contentHeight + 24)
        radius: 12
        color: Style.card
        border { width: edit.activeFocus ? 2 : 0; color: Style.accent }
        TextEdit {
            id: edit
            anchors { fill: parent; leftMargin: 14; rightMargin: 14; topMargin: 12; bottomMargin: 12 }
            color: Style.text
            selectionColor: Style.accent
            selectedTextColor: Style.ink
            selectByMouse: true
            wrapMode: TextEdit.Wrap
            textFormat: TextEdit.PlainText
            font { family: Style.textFont; pixelSize: 17 }
            Accessible.role: Accessible.EditableText
            Accessible.name: parent.name
        }
        Text {
            anchors { fill: edit }
            visible: edit.text === "" && edit.preeditText === ""
            text: parent.hint
            color: Style.dimText
            elide: Text.ElideRight
            font: edit.font
        }
    }

    Item {
        anchors {
            fill: parent
            leftMargin: form.insetLeft + 16; rightMargin: form.insetRight + 16
            topMargin: form.insetTop + 8; bottomMargin: form.insetBottom + 8
        }

        Text {
            id: heading
            anchors { left: parent.left; right: form.landscape ? buttons.left : parent.right; rightMargin: form.landscape ? 12 : 0 }
            height: 48
            verticalAlignment: Text.AlignVCenter
            text: form.isNew ? "Training gespeichert" : "Angaben zum Training"
            elide: Text.ElideRight
            color: Style.text
            font { family: Style.numberFont; pixelSize: 24 }
        }
        Row {
            id: buttons
            anchors.right: parent.right
            y: form.landscape ? 0 : parent.height - height
            spacing: 8
            readonly property real wide: (parent.width - spacing) / 2
            FrameButton {
                objectName: "cancelButton"
                width: form.landscape ? implicitWidth : buttons.wide
                text: form.isNew ? "Überspringen" : "Abbrechen"
                onClicked: { Qt.inputMethod.hide(); form.closeRequested() }
            }
            FrameButton {
                objectName: "saveButton"
                width: form.landscape ? implicitWidth : buttons.wide
                text: form.isNew ? "Übernehmen" : "Speichern"
                fill: Style.accent; ink: Style.ink
                onClicked: form.save()
            }
        }

        Flickable {
            anchors { fill: parent; topMargin: 56; bottomMargin: form.landscape ? 0 : 56 }
            contentHeight: content.height
            boundsBehavior: Flickable.StopAtBounds
            clip: true

            Grid {
                id: content
                width: parent.width
                columns: form.landscape ? 2 : 1
                columnSpacing: 32
                rowSpacing: 16
                readonly property real columnWidth: form.landscape ? (width - columnSpacing) / 2 : width

                Column {
                    width: content.columnWidth
                    spacing: 6
                    Text {
                        width: parent.width
                        visible: form.isNew
                        text: Texts.duration(form.training.seconds || 0) + " Trainingszeit. Alle Angaben sind freiwillig und später änderbar."
                        color: Style.dimText
                        wrapMode: Text.WordWrap
                        bottomPadding: 6
                        font { family: Style.textFont; pixelSize: 15 }
                    }
                    Text {
                        id: errorText
                        visible: false
                        width: parent.width
                        text: "Das ließ sich nicht speichern. Versuche es noch einmal."
                        color: "#ff9a8a"
                        wrapMode: Text.WordWrap
                        font { family: Style.boldFont; bold: true; pixelSize: 15 }
                        Accessible.role: Accessible.AlertMessage
                        Accessible.name: text
                    }
                    Label { text: "Name" }
                    Field {
                        id: nameBox
                        width: parent.width
                        name: "Name"
                        hint: form.training.name ? "" : (form.training.title || "")
                        input { objectName: "nameField"; text: form.training.name || "" }
                    }
                    Label { text: "Trainingsart"; topPadding: 8 }
                    Flow {
                        width: parent.width
                        spacing: 8
                        Repeater {
                            model: Texts.kinds
                            Choice {
                                objectName: "kind-" + modelData.id
                                text: modelData.name
                                selected: form.kind === modelData.id
                                onClicked: form.kind = selected ? "" : modelData.id
                            }
                        }
                    }
                    Label { text: "Anstrengung" + (form.effort > 0 ? ": " + form.effort + " von 10" : ""); topPadding: 8 }
                    Grid {
                        id: efforts
                        columns: width >= 516 ? 10 : 5
                        width: parent.width
                        spacing: 4
                        Repeater {
                            model: 10
                            Choice {
                                objectName: "effort-" + (index + 1)
                                width: Math.min(72, (efforts.width - (efforts.columns - 1) * efforts.spacing) / efforts.columns)
                                text: index + 1
                                Accessible.name: "Anstrengung " + (index + 1)
                                selected: form.effort === index + 1
                                onClicked: form.effort = selected ? 0 : index + 1
                            }
                        }
                    }
                    Text {
                        text: "1 ist sehr leicht, 10 ist alles gegeben."
                        color: Style.dimText
                        font { family: Style.textFont; pixelSize: 14 }
                    }
                }

                Column {
                    width: content.columnWidth
                    spacing: 6
                    Label { text: "Schlagworte" }
                    Field {
                        id: tagsBox
                        width: parent.width
                        name: "Schlagworte, mit Komma getrennt"
                        hint: "mit Komma getrennt"
                        input { objectName: "tagsField"; text: (form.training.tags || []).join(", ") }
                    }
                    Flow {
                        width: parent.width
                        spacing: 8
                        Repeater {
                            model: form.usedTags
                            Choice {
                                objectName: "suggestion-" + modelData
                                text: modelData
                                selected: tagsBox.input.text !== "" && form.hasTag(modelData)
                                onClicked: form.toggleTag(modelData)
                            }
                        }
                    }
                    Label { text: "Gerät"; topPadding: 8; visible: !form.isNew }
                    Flow {
                        width: parent.width
                        spacing: 8
                        visible: !form.isNew
                        Repeater {
                            model: ["crosstrainer", "laufband"]
                            Choice {
                                objectName: "device-" + modelData
                                text: Texts.deviceName(modelData)
                                selected: form.device === modelData
                                onClicked: form.device = modelData
                            }
                        }
                    }
                    Label { text: "Notiz"; topPadding: 8 }
                    Field {
                        id: noteBox
                        width: parent.width
                        height: Math.max(96, input.contentHeight + 24)
                        name: "Notiz"
                        hint: "Was willst du dir merken?"
                        input { objectName: "noteField"; text: form.training.note || "" }
                    }
                }
            }
        }
    }
}
