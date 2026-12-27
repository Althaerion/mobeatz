import QtQuick 2.15
import "."
import "trainingtext.js" as Texts

// All that Mobeatz shows of the stored trainings, over its start page: list, single training, summary and entries after
// a training, and the questions before deleting and after a crash
Item {
    id: over
    objectName: "trainingsLayer"
    property QtObject app // MobeatzApp, takes the template
    property QtObject trainings // TrainingStore
    property QtObject health // HealthConnect, null without
    readonly property QtObject standardTests: app ? app.standardTests : null
    property bool running: false // a training runs
    property bool begun: false   // also in a pause of it
    property bool asksForEntries: true // after a training
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0

    property bool listOpen: false
    property bool choosing: false // the list is there to choose a template
    property bool showSimulated: false
    property string shownId: ""   // the training whose page is open
    property string summaryId: "" // the training that has just ended, its summary is open
    property string editedId: ""  // the training whose form is open
    property bool editedIsNew: false
    property bool deleting: false // the question is open
    property bool deleteFailed: false
    property bool importOpen: false
    property bool comparisonOpen: false
    property var replayOffer: null // of Replay.offer(): the question is open
    property string correctingId: "" // the training whose correction page is open
    property int revision: 0      // counts the changes, details() is no property

    // The form stays: what was typed is not lost
    function closePages() { deleting = false; replayOffer = null; correctingId = ""; closeImport(); shownId = ""; comparisonOpen = false; listOpen = false }
    // A running import goes on, its result is there when the page is opened again
    function closeImport() {
        importOpen = false
        if (trainings && !trainings.importer.running && !trainings.importer.copying) trainings.importer.close()
    }
    // The back button of Android, see MobeatzShell.goBack(). The question after a crash needs an answer and stays
    readonly property bool canGoBack: recovery.active || summaryId !== "" || editedId !== "" || correctingId !== "" || importOpen
                                      || shownId !== "" || comparisonOpen || listOpen
    function goBack() {
        if (recovery.active) return
        if (summaryId !== "") leaveSummary()
        else if (deleting) deleting = false
        else if (replayOffer !== null) replayOffer = null
        else if (editedId !== "") editedId = ""
        else if (correctingId !== "") correctingId = ""
        else if (importOpen) closeImport()
        else if (shownId !== "") shownId = ""
        else if (comparisonOpen) { if (!comparisonLoader.item.goBack()) comparisonOpen = false }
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

    function trainingFinished(id) {
        if (asksForEntries) summaryId = id
        else showTest(id)
    }
    // Reads files. The summary has to be there at once, so this comes after it
    function showTest(id) { if (standardTests && standardTests.isTest(id)) shownId = id }
    function leaveSummary() {
        var id = summaryId
        summaryId = ""
        showTest(id) // the result, below the form
        editedIsNew = true
        editedId = id
    }
    onSummaryIdChanged: {
        if (trainings) trainings.summary.show(summaryId)
        if (app && summaryId === "") app.recovery.cancel() // whoever goes on does not stand still
    }
    // The next training runs already, neither the summary nor the form comes over it
    onBegunChanged: if (begun) summaryId = ""
    Connections {
        target: over.trainings
        function onChanged() { over.revision++ }
        // QML hears of a signal before C++ does: MobeatzApp has not noted the Vorgabe and the Trainingsart yet
        function onFinished(id) { Qt.callLater(over.trainingFinished, id) }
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
            onImportRequested: over.importOpen = true
            onComparisonRequested: over.comparisonOpen = true
        }
    }
    Loader {
        id: comparisonLoader
        anchors.fill: parent
        active: over.comparisonOpen
        sourceComponent: ComparisonPage {
            trainings: over.trainings
            insetLeft: over.insetLeft; insetRight: over.insetRight
            insetTop: over.insetTop; insetBottom: over.insetBottom
            onOpened: over.shownId = id
            onCloseRequested: over.comparisonOpen = false
        }
    }
    Loader {
        id: trainingLoader
        anchors.fill: parent
        active: over.shownId !== ""
        sourceComponent: TrainingPage {
            training: over.detailsOf(over.shownId)
            test: over.revision >= 0 && over.standardTests ? over.standardTests.result(over.shownId) : ({})
            onTestRequested: over.shownId = id
            templates: over.app !== null && over.asksForEntries // the history is on
            isTemplate: over.templateId === over.shownId
            onTemplateToggled: isTemplate ? over.app.chooseTemplate("") : over.chooseTemplate(over.shownId)
            replays: {
                over.app && over.app.functions.list // again when it changes
                return templates && over.app.functions.isMenuVisible("targets")
            }
            isReplayed: over.app !== null && over.app.replay.id === over.shownId
            onReplayToggled: isReplayed ? over.app.replay.stop() : over.replayOffer = over.app.replay.offer(over.shownId, over.begun)
            insetLeft: over.insetLeft; insetRight: over.insetRight
            insetTop: over.insetTop; insetBottom: over.insetBottom
            onCloseRequested: over.shownId = ""
            onEditRequested: { over.editedIsNew = false; over.editedId = over.shownId }
            health: over.health
            onSendRequested: over.health.send(over.shownId)
            onDeleteRequested: { over.deleteFailed = false; over.deleting = true }
            onCorrectRequested: over.correctingId = over.shownId
            onExcludeRequested: over.trainings.exclude(over.shownId, excluded)
        }
    }
    Loader {
        anchors.fill: parent
        active: over.importOpen
        sourceComponent: ImportPage {
            trainings: over.trainings
            insetLeft: over.insetLeft; insetRight: over.insetRight
            insetTop: over.insetTop; insetBottom: over.insetBottom
            onCloseRequested: over.closeImport()
        }
    }
    Loader {
        anchors.fill: parent
        active: over.correctingId !== ""
        sourceComponent: CorrectionPage {
            trainings: over.trainings
            insetLeft: over.insetLeft; insetRight: over.insetRight
            insetTop: over.insetTop; insetBottom: over.insetBottom
            Component.onCompleted: training = over.trainings.details(over.correctingId)
            onCloseRequested: over.correctingId = ""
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
        anchors.fill: parent
        active: over.replayOffer !== null && over.shownId !== ""
        sourceComponent: Question {
            readonly property var offer: over.replayOffer || ({})
            readonly property bool refused: (offer.refusal || "") !== ""
            title: refused ? "Nachfahren geht nicht" : "Training nachfahren?"
            text: refused ? offer.refusal : offer.text || ""
            answers: refused ? [] : offer.canAllow ? ["App stellt den Widerstand", "Nur die Stufe anzeigen"] : ["Nachfahren"]
            cancelText: refused ? "Zurück" : "Abbrechen"
            onCanceled: over.replayOffer = null
            onAnswered: {
                if (over.app.replay.start(over.shownId, offer.canAllow && index === 0)) over.closePages()
                else over.replayOffer = { refusal: "Das hat nicht geklappt. Es läuft schon ein Training, oder die Datei ist nicht mehr lesbar." }
            }
        }
    }
    Loader {
        anchors.fill: parent
        active: over.summaryId !== ""
        sourceComponent: SummaryPage {
            app: over.app
            summary: over.trainings.summary.result
            insetLeft: over.insetLeft; insetRight: over.insetRight
            insetTop: over.insetTop; insetBottom: over.insetBottom
            onCloseRequested: over.leaveSummary()
        }
    }
    Loader {
        id: recovery
        anchors.fill: parent
        active: (over.app === null || over.app.resume.ready) && !over.running && over.summaryId === "" && over.editedId === "" && over.trainings !== null && over.trainings.recoverable.title !== undefined
        sourceComponent: Question {
            readonly property var training: over.trainings.recoverable
            title: "Training wiederherstellen?"
            text: "Die App wurde während eines Trainings beendet. Gesichert sind " + Texts.duration(training.seconds || 0)
                  + " von „" + (training.title || "") + "“" + (training.simulated ? " (simuliert)" : "")
                  + ". Bis zu eine Minute am Ende kann fehlen."
            answers: ["Wiederherstellen", "Verwerfen"]
            onAnswered: {
                if (index === 1) over.trainings.discardRecoverable()
                else {
                    var id = over.trainings.recover()
                    if (id !== "") Qt.callLater(over.trainingFinished, id)
                }
            }
        }
    }
}
