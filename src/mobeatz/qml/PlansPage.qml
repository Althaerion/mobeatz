import QtQuick 2.15
import "."
import "trainingtext.js" as Texts

// The plans: choose one for the training, allow the app to set the resistance, change own ones
MobeatzPage {
    id: page
    objectName: "plansPage"
    title: "Vorgaben"

    readonly property QtObject plan: app ? app.live.plan : null
    readonly property QtObject resistance: app ? app.resistance : null
    readonly property bool active: plan !== null && plan.active
    property var asked: null // the plan whose deletion is asked for
    property bool leaving: false // the changes in the editor would be lost

    function edit(entry, copy) {
        editorLoader.active = true
        editorLoader.item.edit(copy ? "" : entry.id, copy ? entry.name + " (Kopie)" : entry.name, entry.groups)
    }
    function goBack() {
        if (asked !== null || leaving) {
            asked = null
            leaving = false
        } else if (editorLoader.active) {
            if (editorLoader.item.changed) leaving = true
            else editorLoader.active = false
        } else {
            return false
        }
        return true
    }
    Component.onCompleted: if (app) app.plans.refresh()

    Flickable {
        objectName: "plansFlick"
        anchors.fill: parent
        contentHeight: column.height + 24
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        Column {
            id: column
            width: parent.width
            spacing: 12

            // The loaded one, or a program that was opened in QZ
            Column {
                width: parent.width
                spacing: 8
                visible: page.active || (page.app !== null && page.app.programLoaded)
                Text {
                    objectName: "loadedText"
                    width: parent.width
                    text: !page.active ? "Ein Programm aus QZ ist geladen."
                          : page.plan.started ? page.plan.name + ", Abschnitt " + (page.plan.index + 1) + " von " + page.plan.count
                          : page.plan.name + " beginnt mit dem Training."
                    color: Style.text
                    wrapMode: Text.WordWrap
                    font { family: Style.boldFont; bold: true; pixelSize: 17 }
                }
                FunctionRow {
                    objectName: "allowRow"
                    width: parent.width
                    text: "Widerstand von der App stellen lassen"
                    readonly property bool possible: page.resistance !== null && page.resistance.controllable
                    note: !page.app.live.connected ? "Geht, sobald ein Trainer verbunden ist, der sich steuern lässt."
                          : !possible ? "Dieser Trainer lässt sich nicht steuern. Mobeatz zeigt nur das Ziel an."
                          : "Gilt bis zum Ende der Vorgabe. Was du selbst am Trainer einstellst, bleibt bis zum nächsten Abschnitt."
                    enabled: possible || checked
                    opacity: enabled ? 1 : 0.6
                    // ResistanceControl.Owner: 0 nobody, 1 plan
                    checked: page.resistance !== null && page.resistance.owner === 1
                    onClicked: {
                        page.resistance.allow(page.resistance.owner === 1 ? 0 : 1)
                        checked = Qt.binding(function () { return page.resistance !== null && page.resistance.owner === 1 })
                    }
                }
                FrameButton {
                    objectName: "abortButton"
                    width: parent.width
                    visible: page.active
                    text: page.plan && page.plan.started ? "Vorgabe abbrechen" : "Ohne Vorgabe trainieren"
                    onClicked: page.plan.abort()
                }
            }

            Rectangle {
                width: parent.width
                height: testColumn.height + 24
                radius: 18
                color: Style.card
                border { width: page.active && page.app.standardTests.levelOf(page.plan.id) > 0 ? 3 : 0; color: Style.accent }
                Column {
                    id: testColumn
                    x: 14; y: 12
                    width: parent.width - 28
                    spacing: 6
                    Text {
                        width: parent.width
                        text: "Standardtest"
                        color: Style.text
                        font { family: Style.boldFont; bold: true; pixelSize: 18 }
                    }
                    Text {
                        width: parent.width
                        text: "30 Minuten, davon 20 bei einer festen Stufe. Zeigt, wie du im Vergleich zu früheren Tests stehst."
                        color: Style.dimText
                        wrapMode: Text.WordWrap
                        font { family: Style.textFont; pixelSize: 15 }
                    }
                    FrameButton {
                        objectName: "standardTestButton"
                        text: "Stufe und Ergebnisse"
                        fill: Style.accent; ink: Style.ink
                        onClicked: page.pageRequested("StandardTestPage.qml")
                    }
                }
            }

            Grid {
                id: list
                width: parent.width
                columns: page.landscape ? 2 : 1
                spacing: 12
                Repeater {
                    model: page.app ? page.app.plans.plans : []
                    Rectangle {
                        id: card
                        readonly property var entry: modelData
                        readonly property bool loaded: page.active && page.plan.id === entry.id
                        objectName: "plan_" + entry.id
                        width: (list.width - (list.columns - 1) * list.spacing) / list.columns
                        height: Math.max(cardColumn.height + 24, 150)
                        radius: 18
                        color: Style.card
                        border { width: loaded ? 3 : 0; color: Style.accent }
                        Column {
                            id: cardColumn
                            x: 14; y: 12
                            width: parent.width - 28
                            spacing: 6
                            Text {
                                width: parent.width
                                text: card.entry.name
                                color: Style.text
                                elide: Text.ElideRight
                                font { family: Style.boldFont; bold: true; pixelSize: 18 }
                            }
                            Text {
                                width: parent.width
                                text: card.entry.error !== "" ? card.entry.error
                                      : Texts.duration(card.entry.seconds) + (card.entry.sections.length === 1 ? ", 1 Abschnitt" : ", " + card.entry.sections.length + " Abschnitte")
                                        + (card.entry.foreign ? ", Programm aus QZ" : "")
                                color: Style.dimText
                                wrapMode: Text.WordWrap
                                font { family: Style.textFont; pixelSize: 15 }
                            }
                            PlanBars {
                                width: parent.width
                                visible: card.entry.error === ""
                                sections: card.entry.sections
                            }
                            Flow {
                                width: parent.width
                                spacing: 6
                                FrameButton {
                                    objectName: "load_" + card.entry.id
                                    visible: card.entry.error === ""
                                    enabled: !card.loaded
                                    text: card.loaded ? "Gewählt" : "Wählen"
                                    fill: card.loaded ? "transparent" : Style.accent
                                    ink: card.loaded ? Style.text : Style.ink
                                    onClicked: page.app.loadPlan(card.entry.id)
                                }
                                FrameButton {
                                    objectName: "edit_" + card.entry.id
                                    visible: card.entry.error === ""
                                    text: card.entry.builtin || card.entry.foreign ? "Kopieren" : "Ändern"
                                    onClicked: page.edit(card.entry, card.entry.builtin || card.entry.foreign)
                                }
                                FrameButton {
                                    objectName: "delete_" + card.entry.id
                                    visible: !card.entry.builtin
                                    text: "Löschen"
                                    onClicked: page.asked = card.entry
                                }
                            }
                        }
                    }
                }
            }
            FrameButton {
                objectName: "newButton"
                width: parent.width
                text: "Neue Vorgabe"
                onClicked: editorLoader.active = true
            }
        }
    }

    // Over the whole page, not only its content
    Loader {
        id: editorLoader
        parent: page
        z: 1
        anchors.fill: parent
        active: false
        sourceComponent: PlanEditor {
            plans: page.app.plans
            insetLeft: page.insetLeft; insetRight: page.insetRight
            insetTop: page.insetTop; insetBottom: page.insetBottom
            onCloseRequested: if (save()) editorLoader.active = false
            onDiscardRequested: page.goBack()
        }
    }
    Loader {
        parent: page
        z: 2
        anchors.fill: parent
        active: page.asked !== null || page.leaving
        sourceComponent: Question {
            title: page.leaving ? "Änderungen verwerfen?" : "Vorgabe löschen?"
            text: page.leaving ? "Die Vorgabe bleibt dann, wie sie war."
                               : page.asked ? "„" + page.asked.name + "“ wird gelöscht. Trainings mit dieser Vorgabe bleiben." : ""
            answers: [page.leaving ? "Verwerfen" : "Löschen"]
            cancelText: page.leaving ? "Weiter bearbeiten" : "Abbrechen"
            onCanceled: { page.asked = null; page.leaving = false }
            onAnswered: {
                if (page.leaving) editorLoader.active = false
                else page.app.plans.remove(page.asked.id)
                page.asked = null
                page.leaving = false
            }
        }
    }
}
