import QtQuick 2.15
import "."

// The Datensicherung: everything into one file, and what is missing here back from it. Android asks where the file is
MobeatzPage {
    id: page
    objectName: "backupPage"
    title: "Datensicherung"
    property QtObject backup: app ? app.backup : null // Backup
    readonly property string phase: backup ? backup.state : ""
    readonly property var found: backup ? backup.content : ({})
    readonly property bool busy: backup !== null && backup.busy
    // What failed is shown where it was started
    readonly property bool saving: backup !== null && backup.saving
    onPhaseChanged: {
        if (phase === "ready") {
            settingsRow.checked = false
            deletedRow.checked = false
        }
    }
    Component.onDestruction: if (backup && !backup.busy) backup.close()

    function count(number, one, many) { return number + " " + (number === 1 ? one : many) }
    function trainings(number) { return count(number, "Training", "Trainings") }
    function plans(number) { return count(number, "Vorgabe", "Vorgaben") }
    function recordings(number) { return count(number, "Rohdaten-Aufzeichnung", "Rohdaten-Aufzeichnungen") }
    function savedText() {
        var lines = ["Gesichert: " + trainings(found.trainings) + "."], unread = []
        if (found.missing > 0) lines.push("Bei " + trainings(found.missing) + " fehlt die Datei mit den Messwerten schon hier.")
        if (found.missingPlans > 0) unread.push(plans(found.missingPlans))
        if (found.missingRecordings > 0) unread.push(recordings(found.missingRecordings))
        if (unread.length > 0) lines.push("Nicht lesbar und deshalb nicht in der Datei: " + unread.join(" und ") + ".")
        return lines.join("\n")
    }
    function restoredText() {
        var lines = [found.added > 0 ? trainings(found.added) + " ergänzt." : "Kein Training hat gefehlt."]
        if (found.plans > 0) lines.push(plans(found.plans) + " ergänzt.")
        if (found.recordings > 0) lines.push(recordings(found.recordings) + " ergänzt.")
        if (found.settings) lines.push("Schließe die App und öffne sie neu, damit die Einstellungen gelten.")
        return lines.join("\n")
    }

    component Heading: Text {
        color: Style.text
        width: parent.width
        wrapMode: Text.WordWrap
        font { family: Style.boldFont; bold: true; pixelSize: 20 }
        Accessible.role: Accessible.Heading
        Accessible.name: text
    }
    component Note: Text {
        color: Style.dimText
        width: parent.width
        wrapMode: Text.WordWrap
        font { family: Style.textFont; pixelSize: 16 }
    }
    component Result: Note {
        property bool wrong: false
        color: wrong ? Style.accent : Style.text
        font { family: Style.boldFont; bold: true }
    }

    Flickable {
        anchors { fill: parent; topMargin: 4 }
        contentHeight: content.height + 16
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        Grid {
            id: content
            width: parent.width
            columns: page.landscape ? 2 : 1
            columnSpacing: 32
            rowSpacing: 32
            readonly property real columnWidth: page.landscape ? (width - columnSpacing) / 2 : width

            Column {
                width: content.columnWidth
                spacing: 10
                Heading { text: "Sichern" }
                Result {
                    objectName: "saveResult"
                    visible: text !== ""
                    wrong: page.phase === "failed"
                    text: page.phase === "saving" ? "Wird gesichert …"
                          : page.phase === "failed" && page.saving ? page.backup.error
                          : page.phase === "saved" ? page.savedText()
                          : ""
                }
                Note {
                    objectName: "backupUnsaved"
                    visible: !page.busy && page.backup !== null && page.backup.unsaved > 0
                    text: page.backup ? page.trainings(page.backup.unsaved) + " noch nicht gesichert." : ""
                }
                FrameButton {
                    objectName: "saveButton"
                    width: parent.width
                    enabled: !page.busy
                    opacity: enabled ? 1 : 0.5
                    text: "Sichern"
                    fill: Style.accent; ink: Style.ink
                    onClicked: page.backup.pickTarget()
                }
                Note {
                    objectName: "backupContent"
                    text: "Alles kommt in eine Datei: Trainings mit Angaben und Korrekturen, Vorgaben, Einstellungen und Rohdaten. Du wählst, wo sie liegt, zum Beispiel in Google Drive. Von selbst verschickt Mobeatz nichts."
                }
                Note {
                    objectName: "backupWithout"
                    text: "Passwörter und andere Zugangsdaten sind nie enthalten, etwa für Strava oder Peloton. Die Datei ist nicht verschlüsselt."
                }
            }

            Column {
                width: content.columnWidth
                spacing: 10
                Heading { text: "Wiederherstellen" }
                Result {
                    objectName: "restoreResult"
                    visible: text !== ""
                    wrong: page.phase === "failed"
                    text: page.phase === "checking" ? "Die Datei wird geprüft …"
                          : page.phase === "restoring" ? "Wird wiederhergestellt …"
                          : page.phase === "failed" && !page.saving ? page.backup.error
                          : page.phase === "restored" ? page.restoredText()
                          : ""
                }
                Note {
                    visible: page.phase !== "ready"
                    text: "Ergänzt nur, was hier fehlt. Was schon da ist, bleibt, wie es ist."
                }
                Column {
                    width: parent.width
                    spacing: 10
                    visible: page.phase === "ready"
                    Note {
                        objectName: "backupFound"
                        color: Style.text
                        text: page.phase !== "ready" ? "" : "Gesichert" + (isNaN(page.found.created) ? "" : " am " + Qt.formatDateTime(page.found.created, "d.M.yyyy, hh:mm") + " Uhr")
                              + ": " + page.trainings(page.found.trainings) + ", "
                              + (page.found.added > 0 ? "davon " + page.found.added + " neu." : "kein neues.")
                    }
                    FunctionRow {
                        id: deletedRow
                        objectName: "withDeleted"
                        width: parent.width
                        visible: page.phase === "ready" && page.found.deleted > 0
                        text: "Gelöschte zurückholen"
                        note: page.phase !== "ready" ? "" : page.found.deleted === 1 ? "1 Training aus der Datei hast du hier gelöscht. Soll es wiederkommen?"
                              : page.found.deleted + " Trainings aus der Datei hast du hier gelöscht. Sollen sie wiederkommen?"
                    }
                    FunctionRow {
                        id: settingsRow
                        objectName: "withSettings"
                        width: parent.width
                        visible: page.phase === "ready" && page.found.hasSettings === true
                        text: "Einstellungen übernehmen"
                        note: "Ersetzt deine jetzigen Einstellungen durch die aus der Datei. Anmelden musst du dich danach selbst."
                    }
                    FrameButton {
                        objectName: "restoreButton"
                        width: parent.width
                        text: "Wiederherstellen"
                        fill: Style.accent; ink: Style.ink
                        onClicked: page.backup.restore(settingsRow.checked, deletedRow.visible && deletedRow.checked)
                    }
                }
                FrameButton {
                    objectName: "chooseBackupButton"
                    width: parent.width
                    enabled: !page.busy
                    opacity: enabled ? 1 : 0.5
                    text: page.phase === "ready" ? "Andere Datei wählen" : "Datei wählen"
                    fill: Style.card; ink: Style.text
                    onClicked: page.backup.pickSource()
                }
            }
        }
    }
}
