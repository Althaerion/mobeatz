import QtQuick 2.15
import "."

// Brings old trainings in: the way from QZ, the device, the dialog of Android, progress and what came of it
Rectangle {
    id: page
    objectName: "importPage"
    property QtObject trainings // TrainingStore
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0
    signal closeRequested()

    readonly property QtObject importer: trainings ? trainings.importer : null
    readonly property var result: importer ? importer.result : ({})
    readonly property bool busy: importer !== null && (importer.running || importer.copying)
    readonly property bool finished: !busy && result.added !== undefined
    readonly property bool landscape: width > height
    property string device: "crosstrainer"
    color: Style.ground

    function count(number, one, many) { return number + " " + (number === 1 ? one : many) }
    function summary() {
        var lines = [count(result.added, "Training neu", "Trainings neu")]
        if (result.duplicates > 0)
            lines.push(count(result.duplicates, "Datei zeigt ein schon bekanntes Training", "Dateien zeigen schon bekannte Trainings")
                       + " (Doppelte)")
        if (result.empty > 0) lines.push(count(result.empty, "Datei ohne Bewegung übersprungen", "Dateien ohne Bewegung übersprungen"))
        if (result.failed > 0) lines.push(count(result.failed, "Training", "Trainings") + " ließ sich nicht speichern")
        if (result.damaged.length > 0)
            lines.push("Beschädigt oder nicht lesbar, deshalb übersprungen:\n" + result.damaged.join("\n"))
        return lines.join("\n")
    }

    MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: wheel.accepted = true } // nothing reaches the page below

    component Heading: Text {
        color: Style.text
        width: parent.width
        wrapMode: Text.WordWrap
        font { family: Style.boldFont; bold: true; pixelSize: 17 }
    }
    component Note: Text {
        color: Style.dimText
        width: parent.width
        wrapMode: Text.WordWrap
        textFormat: Text.PlainText
        font { family: Style.textFont; pixelSize: 16 }
    }

    Item {
        anchors {
            fill: parent
            leftMargin: page.insetLeft + 16; rightMargin: page.insetRight + 16
            topMargin: page.insetTop + 8; bottomMargin: page.insetBottom + 8
        }
        Text {
            anchors.verticalCenter: closeButton.verticalCenter
            text: "Trainings importieren"
            color: Style.text
            font { family: Style.numberFont; pixelSize: 24 }
        }
        FrameButton {
            id: closeButton
            objectName: "closeImportButton"
            anchors.right: parent.right
            text: "Fertig"
            fill: Style.accent; ink: Style.ink
            onClicked: page.closeRequested()
        }

        Flickable {
            anchors { fill: parent; topMargin: 60 }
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
                    Heading { text: "So kommen sie aus QZ zu Mobeatz" }
                    Note {
                        objectName: "importHow"
                        text: "QZ speichert deine Trainings auf diesem Telefon unter Dokumente, im Ordner QZ. Mobeatz darf dort nicht von selbst lesen.\n"
                              + "1. Tippe auf „Ordner wählen“.\n"
                              + "2. Öffne „Dokumente“, dann „QZ“, falls der Ordner nicht schon offen ist.\n"
                              + "3. Tippe unten auf „Diesen Ordner verwenden“ und dann auf „Zulassen“.\n"
                              + "Die Dateien werden nur gelesen und kopiert. Bei QZ ändert sich nichts."
                    }
                }

                Column {
                    width: content.columnWidth
                    spacing: 8

                    Column {
                        width: parent.width
                        spacing: 8
                        visible: !page.busy && !page.finished
                        Heading { text: "Trainiert hast du auf" }
                        Flow {
                            width: parent.width
                            spacing: 8
                            Repeater {
                                model: [{ id: "crosstrainer", name: "Crosstrainer" }, { id: "laufband", name: "Laufband" }]
                                Choice {
                                    objectName: "importDevice-" + modelData.id
                                    text: modelData.name
                                    selected: page.device === modelData.id
                                    onClicked: page.device = modelData.id
                                }
                            }
                        }
                        Note { text: "Gilt für alle neuen. Ändern kannst du es bei jedem Training unter „Bearbeiten“."; font.pixelSize: 14 }
                        FrameButton {
                            objectName: "pickFolderButton"
                            width: parent.width
                            text: "Ordner wählen"
                            fill: Style.accent; ink: Style.ink
                            onClicked: page.importer.pick(true, page.device)
                        }
                        FrameButton {
                            objectName: "pickFilesButton"
                            width: parent.width
                            text: "Einzelne Dateien wählen"
                            fill: Style.card
                            onClicked: page.importer.pick(false, page.device)
                        }
                    }

                    Column {
                        width: parent.width
                        spacing: 8
                        visible: page.busy
                        Heading {
                            text: page.importer && page.importer.copying ? "Dateien werden kopiert …"
                                  : page.importer ? "Datei " + Math.min(page.importer.done + 1, page.importer.total) + " von " + page.importer.total + " wird gelesen" : ""
                        }
                        Rectangle {
                            width: parent.width
                            height: 10
                            radius: 5
                            color: Style.card
                            Rectangle {
                                width: page.importer && page.importer.total > 0 ? parent.width * page.importer.done / page.importer.total : 0
                                height: parent.height
                                radius: 5
                                color: Style.accent
                            }
                        }
                    }

                    Column {
                        width: parent.width
                        spacing: 10
                        visible: page.finished
                        Heading { text: page.importer && page.importer.total === 0 ? "Keine FIT-Dateien gefunden" : "Ergebnis" }
                        Note {
                            objectName: "importResult"
                            color: Style.text
                            text: page.finished ? page.summary() : ""
                        }
                        Note {
                            objectName: "importDeleted"
                            visible: page.finished && page.result.deleted > 0
                            text: page.finished && page.result.deleted > 0
                                  ? page.count(page.result.deleted, "Training in der Auswahl hast du früher gelöscht. Soll es wiederkommen?",
                                               "Trainings in der Auswahl hast du früher gelöscht. Sollen sie wiederkommen?") : ""
                        }
                        FrameButton {
                            objectName: "restoreDeletedButton"
                            width: parent.width
                            visible: page.finished && page.result.deleted > 0
                            text: "Gelöschte wieder aufnehmen"
                            fill: Style.accent; ink: Style.ink
                            onClicked: page.importer.restoreDeleted()
                        }
                        FrameButton {
                            objectName: "importMoreButton"
                            width: parent.width
                            text: "Weitere importieren"
                            fill: Style.card
                            onClicked: page.importer.close()
                        }
                    }
                }
            }
        }
    }
}
