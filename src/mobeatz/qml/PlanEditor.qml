import QtQuick 2.15
import "."
import "trainingtext.js" as Texts

// Editor of a plan: groups that repeat, in them sections with a duration and one target. Over the page of the plans
MobeatzPage {
    id: editor
    objectName: "planEditor"
    property QtObject plans // PlanStore
    property string planId  // empty for a new one
    property alias name: nameField.text
    property var groups: [{ times: 1, sections: [{ seconds: 300, kind: "zone", value: 1 }] }]
    property int revision: 0 // the entries of groups are changed in place, this tells the bindings
    property bool changed: false
    property string error
    signal discardRequested()

    title: planId === "" ? "Neue Vorgabe" : "Vorgabe ändern"
    closeText: "Speichern"

    readonly property var kinds: [
        { id: "zone", name: "Pulszone", first: 2, step: 1 }, { id: "power", name: "Watt", first: 120, step: 5 },
        { id: "resistance", name: "Stufe", first: 8, step: 1 }, { id: "cadence", name: "UPM", first: 65, step: 1 }
    ]
    function kindOf(id) { return kinds.filter(function (kind) { return kind.id === id })[0] }

    // Copies, the plans in the list stay as they are
    function edit(id, name, groups) {
        planId = id
        nameField.text = name
        editor.groups = JSON.parse(JSON.stringify(groups))
        changed = false
        revision++
    }
    function touch() { changed = true; error = ""; revision++ }
    function save() {
        error = plans.save(planId, nameField.text, groups)
        return error === ""
    }

    function sectionAt(g, s) {
        revision
        var group = groups[g]
        return group && group.sections[s] ? group.sections[s] : { seconds: 60, kind: "zone", value: 1 }
    }
    function addGroup() {
        groups.push({ times: 1, sections: [{ seconds: 300, kind: "zone", value: 2 }] })
        touch()
    }
    function addSection(g) {
        var sections = groups[g].sections, last = sections[sections.length - 1]
        sections.push({ seconds: last.seconds, kind: last.kind, value: last.value })
        touch()
    }
    function removeSection(g, s) {
        groups[g].sections.splice(s, 1)
        if (groups[g].sections.length === 0) groups.splice(g, 1)
        touch()
    }
    function moveUp(list, i) {
        list.splice(i - 1, 0, list.splice(i, 1)[0])
        touch()
    }
    function stepTimes(g, direction) {
        groups[g].times = Math.max(1, Math.min(99, groups[g].times + direction))
        touch()
    }
    function stepSeconds(g, s, direction) {
        var section = groups[g].sections[s]
        var at = section.seconds, step = at + direction > 300 ? 60 : at + direction > 60 ? 15 : 5
        section.seconds = Math.max(5, Math.min(18000, direction > 0 ? Math.floor(at / step + 1) * step : Math.ceil(at / step - 1) * step))
        touch()
    }
    function stepValue(g, s, direction) {
        var section = groups[g].sections[s]
        section.value = Math.max(1, Math.min(plans.maximum(section.kind), section.value + direction * kindOf(section.kind).step))
        touch()
    }
    function setKind(g, s, id) {
        var section = groups[g].sections[s]
        if (section.kind === id) return
        section.kind = id
        section.value = kindOf(id).first
        touch()
    }

    Flickable {
        id: flick
        objectName: "editorFlick"
        anchors.fill: parent
        contentHeight: column.height + 24
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        Column {
            id: column
            width: parent.width
            spacing: 12

            Rectangle {
                width: parent.width; height: 48; radius: 12
                color: Style.card
                border { width: nameField.activeFocus ? 2 : 0; color: Style.accent }
                TextInput {
                    id: nameField
                    objectName: "nameField"
                    anchors { fill: parent; leftMargin: 14; rightMargin: 14 }
                    verticalAlignment: TextInput.AlignVCenter
                    maximumLength: 60
                    selectByMouse: true
                    clip: true
                    color: Style.text
                    font { family: Style.boldFont; bold: true; pixelSize: 18 }
                    Accessible.role: Accessible.EditableText
                    Accessible.name: "Name der Vorgabe"
                    onTextEdited: { editor.changed = true; editor.error = "" }
                }
                Text {
                    anchors { fill: nameField }
                    verticalAlignment: Text.AlignVCenter
                    visible: nameField.text === ""
                    text: "Name der Vorgabe"
                    color: Style.dimText
                    font { family: Style.textFont; pixelSize: 18 }
                }
            }
            Text {
                objectName: "editorError"
                width: parent.width
                visible: text !== ""
                text: editor.error
                color: "#ff9a8a"
                wrapMode: Text.WordWrap
                font { family: Style.boldFont; bold: true; pixelSize: 15 }
                Accessible.role: Accessible.AlertMessage
                Accessible.name: text
            }

            Repeater {
                model: { editor.revision; return editor.groups.length }
                Rectangle {
                    id: groupCard
                    readonly property int g: index
                    readonly property var group: { editor.revision; return editor.groups[g] || { times: 1, sections: [] } }
                    readonly property int times: { editor.revision; return group.times }
                    width: column.width
                    height: groupColumn.height + 20
                    radius: 18
                    color: Style.card

                    Column {
                        id: groupColumn
                        x: 12; y: 10
                        width: parent.width - 24
                        spacing: 10

                        Item {
                            width: parent.width; height: 48
                            Text {
                                anchors { left: parent.left; right: timesStepper.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
                                text: groupCard.times > 1 ? "Gruppe, " + groupCard.times + " Mal" : "Einmal"
                                color: Style.dimText
                                elide: Text.ElideRight
                                font { family: Style.textFont; pixelSize: 16 }
                            }
                            PlanStepper {
                                id: timesStepper
                                objectName: "times" + groupCard.g
                                anchors.right: groupUp.left
                                anchors.rightMargin: 6
                                width: 146
                                label: "Wiederholungen"
                                text: groupCard.times + " ×"
                                onStepped: editor.stepTimes(groupCard.g, direction)
                            }
                            FrameButton {
                                id: groupUp
                                anchors.right: parent.right
                                enabled: groupCard.g > 0
                                opacity: enabled ? 1 : 0.35
                                text: "↑"
                                Accessible.name: "Gruppe nach oben"
                                onClicked: editor.moveUp(editor.groups, groupCard.g)
                            }
                        }

                        Repeater {
                            model: { editor.revision; return groupCard.group.sections.length }
                            Rectangle {
                                id: row
                                readonly property int s: index
                                readonly property var section: editor.sectionAt(groupCard.g, s)
                                // The entries are changed in place: these three follow
                                readonly property int seconds: { editor.revision; return section.seconds }
                                readonly property string kind: { editor.revision; return section.kind }
                                readonly property int value: { editor.revision; return section.value }
                                readonly property string where: groupCard.g + "_" + s
                                width: groupColumn.width
                                height: controls.height + 16
                                radius: 12
                                color: Style.ground

                                Flow {
                                    id: controls
                                    x: 8; y: 8
                                    width: parent.width - 16
                                    spacing: 8
                                    Row {
                                        spacing: 4
                                        Repeater {
                                            model: editor.kinds
                                            Choice {
                                                objectName: "kind" + row.where + "_" + modelData.id
                                                // Four side by side in portrait
                                                width: Math.min(implicitWidth, (controls.width - 12) / 4 + (modelData.id === "zone" ? 14 : -5))
                                                text: modelData.name
                                                selected: row.kind === modelData.id
                                                onClicked: editor.setKind(groupCard.g, row.s, modelData.id)
                                            }
                                        }
                                    }
                                    Row {
                                        spacing: 6
                                        PlanStepper {
                                            objectName: "seconds" + row.where
                                            width: Math.min(168, (controls.width - 6) / 2)
                                            label: "Dauer"
                                            text: Texts.duration(row.seconds)
                                            onStepped: editor.stepSeconds(groupCard.g, row.s, direction)
                                        }
                                        PlanStepper {
                                            objectName: "value" + row.where
                                            width: Math.min(178, (controls.width - 6) / 2)
                                            label: "Ziel"
                                            text: editor.plans ? editor.plans.targetText(row.kind, row.value) : ""
                                            onStepped: editor.stepValue(groupCard.g, row.s, direction)
                                        }
                                    }
                                    Row {
                                        spacing: 6
                                        FrameButton {
                                            enabled: row.s > 0
                                            opacity: enabled ? 1 : 0.35
                                            text: "↑"
                                            Accessible.name: "Abschnitt nach oben"
                                            onClicked: editor.moveUp(editor.groups[groupCard.g].sections, row.s)
                                        }
                                        FrameButton {
                                            objectName: "remove" + row.where
                                            text: "Entfernen"
                                            onClicked: editor.removeSection(groupCard.g, row.s)
                                        }
                                    }
                                }
                            }
                        }
                        FrameButton {
                            objectName: "addSection" + groupCard.g
                            text: "Abschnitt dazu"
                            onClicked: editor.addSection(groupCard.g)
                        }
                    }
                }
            }
            FrameButton {
                objectName: "addGroup"
                width: parent.width
                text: "Neue Gruppe"
                onClicked: editor.addGroup()
            }
            FrameButton {
                objectName: "discardButton"
                width: parent.width
                fill: "transparent"
                text: "Ohne Speichern schließen"
                onClicked: editor.discardRequested()
            }
        }
    }
}
