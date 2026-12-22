import QtQuick 2.15
import "."
import "trainingtext.js" as Texts

// All that Mobeatz shows of the stored trainings, over its start page: list, single training, entries, and the
// questions before deleting and after a crash
Item {
    id: over
    property QtObject app // MobeatzApp, takes the template
    property QtObject trainings // TrainingStore
    property bool running: false // a training runs
    property bool asksForEntries: true // after a training
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0

    property bool listOpen: false
    property bool choosing: false // the list is there to choose a template
    property bool showSimulated: false
    property string shownId: ""   // the training whose page is open
    property string editedId: ""  // the training whose form is open
    property bool editedIsNew: false
    property bool deleting: false // the question is open
    property bool deleteFailed: false
    property int revision: 0      // counts the changes, details() is no property

    // The form stays: what was typed is not lost
    function closePages() { deleting = false; shownId = ""; listOpen = false }
    // The back button of Android, see MobeatzShell.goBack(). The question after a crash needs an answer and stays
    readonly property bool canGoBack: recovery.active || editedId !== "" || shownId !== "" || listOpen
    function goBack() {
        if (recovery.active) return
        if (deleting) deleting = false
        else if (editedId !== "") editedId = ""
        else if (shownId !== "") shownId = ""
        else listOpen = false
    }
    onListOpenChanged: if (!listOpen) choosing = false
    function openTemplates() { choosing = true; listOpen = true }
    readonly property string templateId: app ? app.live.templateTraining.id : ""
    // Its page says what is wrong with a training that cannot run along
    function chooseTemplate(id) {
        if (app.chooseTemplate(id)) closePages()
        else shownId = id
    }
    function detailsOf(id) { return revision >= 0 && trainings && id !== "" ? trainings.details(id) : ({}) }

    Connections {
        target: over.trainings
        function onChanged() { over.revision++ }
        function onFinished(id) { if (over.asksForEntries) { over.editedIsNew = true; over.editedId = id } }
    }

    Loader {
        anchors.fill: parent
        active: over.listOpen
        sourceComponent: TrainingsPage {
            trainings: over.trainings
            simulated: over.showSimulated
            choosing: over.choosing
            templateId: over.templateId
            insetLeft: over.insetLeft; insetRight: over.insetRight
            insetTop: over.insetTop; insetBottom: over.insetBottom
            onOpened: over.shownId = id
            onTemplateChosen: over.chooseTemplate(id)
            onCloseRequested: over.listOpen = false
        }
    }
    Loader {
        id: trainingLoader
        anchors.fill: parent
        active: over.shownId !== ""
        sourceComponent: TrainingPage {
            training: over.detailsOf(over.shownId)
            templates: over.app !== null && over.asksForEntries // the history is on
            isTemplate: over.templateId === over.shownId
            onTemplateToggled: isTemplate ? over.app.chooseTemplate("") : over.chooseTemplate(over.shownId)
            insetLeft: over.insetLeft; insetRight: over.insetRight
            insetTop: over.insetTop; insetBottom: over.insetBottom
            onCloseRequested: over.shownId = ""
            onEditRequested: { over.editedIsNew = false; over.editedId = over.shownId }
            onDeleteRequested: { over.deleteFailed = false; over.deleting = true }
        }
    }
    Loader {
        anchors.fill: parent
        active: over.editedId !== ""
        sourceComponent: TrainingForm {
            trainings: over.trainings
            isNew: over.editedIsNew
            insetLeft: over.insetLeft; insetRight: over.insetRight
            insetTop: over.insetTop; insetBottom: over.insetBottom
            // Read once, a change from elsewhere must not overwrite what is being typed
            Component.onCompleted: training = over.trainings.details(over.editedId)
            onCloseRequested: over.editedId = ""
        }
    }

    Loader {
        anchors.fill: parent
        active: over.deleting && over.shownId !== ""
        sourceComponent: Question {
            readonly property var training: over.detailsOf(over.shownId)
            readonly property bool withRecording: training.recordings > 0 && !training.recordingWriting
            title: "Training löschen?"
            text: over.deleteFailed ? "Das hat nicht geklappt. Das Training ist noch da."
                  : "„" + training.title + "“ wird mit allen Angaben gelöscht und lässt sich nicht wiederherstellen.\n"
                    + (training.recordingWriting ? "Die Rohdaten-Aufzeichnung ist noch in Gebrauch und bleibt erhalten."
                       : withRecording ? "Die Rohdaten-Aufzeichnung kannst du behalten oder mit löschen."
                                       : "Eine Rohdaten-Aufzeichnung gibt es dazu nicht.")
            answers: withRecording ? ["Löschen, Rohdaten-Aufzeichnung behalten", "Beides löschen"] : ["Löschen"]
            cancelText: "Abbrechen"
            onCanceled: over.deleting = false
            onAnswered: {
                if (over.trainings.remove(over.shownId, index === 1)) {
                    over.deleting = false
                    over.shownId = ""
                } else {
                    over.deleteFailed = true
                }
            }
        }
    }
    Loader {
        id: recovery
        anchors.fill: parent
        active: !over.running && over.editedId === "" && over.trainings !== null && over.trainings.recoverable.title !== undefined
        sourceComponent: Question {
            readonly property var training: over.trainings.recoverable
            title: "Training wiederherstellen?"
            text: "Die App wurde während eines Trainings beendet. Gesichert sind " + Texts.duration(training.seconds || 0)
                  + " von „" + (training.title || "") + "“" + (training.simulated ? " (simuliert)" : "")
                  + ". Bis zu eine Minute am Ende kann fehlen."
            answers: ["Wiederherstellen", "Verwerfen"]
            onAnswered: index === 0 ? over.trainings.recover() : over.trainings.discardRecoverable()
        }
    }
}
