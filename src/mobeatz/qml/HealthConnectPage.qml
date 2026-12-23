import QtQuick 2.15
import "."

// Whether trainings reach Health Connect, what is missing for it, and what to do when they do not show up elsewhere
MobeatzPage {
    id: page
    objectName: "healthConnectPage"
    property QtObject health: app ? app.health : null // HealthConnect
    readonly property string status: health ? health.status : "unavailable"
    readonly property int openCount: health ? health.openCount : 0
    title: "Health Connect"

    component Heading: Text {
        width: parent.width
        color: Style.text
        wrapMode: Text.WordWrap
        font { family: Style.boldFont; bold: true; pixelSize: 19 }
        Accessible.role: Accessible.Heading
        Accessible.name: text
    }
    component Note: Text {
        width: parent.width
        color: Style.dimText
        wrapMode: Text.WordWrap
        font { family: Style.textFont; pixelSize: 16 }
    }

    Flickable {
        anchors.fill: parent
        contentHeight: content.height
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        Grid {
            id: content
            width: parent.width
            columns: page.landscape ? 2 : 1
            columnSpacing: 32
            rowSpacing: 24
            readonly property real columnWidth: page.landscape ? (width - columnSpacing) / 2 : width

            Column {
                width: content.columnWidth
                spacing: 12
                Heading {
                    objectName: "statusTitle"
                    text: ({ ready: "Bereit", missing: "Berechtigungen fehlen", update: "Health Connect fehlt oder ist veraltet",
                             unavailable: "Auf diesem Gerät nicht verfügbar" })[page.status] || "Wird geprüft"
                }
                Note {
                    objectName: "statusText"
                    visible: text !== ""
                    text: page.status === "ready" ? "Jedes beendete Training kommt von selbst in Health Connect."
                        : page.status === "missing" ? "Es fehlt: " + page.health.missing.join(", ") + "."
                              + (page.health.missing.indexOf("Trainings") >= 0 ? " Ohne „Trainings“ kommt nichts an."
                                                                               : " Alles andere wird übertragen.")
                        : page.status === "update" ? "Installiere oder aktualisiere Health Connect im Play Store."
                        : page.status === "unavailable" ? "Deine Trainings bleiben in Mobeatz gespeichert." : ""
                }
                FrameButton {
                    objectName: "grantButton"
                    width: parent.width
                    visible: page.status === "missing"
                    text: "Berechtigungen erteilen"
                    fill: Style.accent; ink: Style.ink
                    onClicked: page.health.requestPermissions()
                }
                Heading {
                    topPadding: 8
                    visible: bodyText.visible
                    text: "Gewicht und Größe"
                }
                Note {
                    id: bodyText
                    objectName: "bodyText"
                    readonly property var lost: page.health ? page.health.bodyMissing : []
                    visible: page.status === "ready" || page.status === "missing"
                    text: "Der neueste Eintrag gilt, egal ob du ihn hier oder in einer anderen App machst."
                          + (lost.length > 0 ? " Dafür fehlt die Erlaubnis: " + lost.join(", ") + ". Deine Trainings werden auch so übertragen." : "")
                          + " Aus anderen Apps sieht Mobeatz nur, was höchstens 30 Tage vor deiner ersten Erlaubnis eingetragen wurde."
                }
                FrameButton {
                    objectName: "grantBodyButton"
                    width: parent.width
                    visible: bodyText.visible && bodyText.lost.length > 0
                    text: "Abgleich erlauben"
                    fill: page.status === "ready" ? Style.accent : Style.card
                    ink: page.status === "ready" ? Style.ink : Style.text
                    onClicked: page.health.requestBodyPermissions()
                }
                FrameButton {
                    objectName: "settingsButton"
                    width: parent.width
                    visible: page.status === "ready" || page.status === "missing" || page.status === "update"
                    text: "Health Connect öffnen"
                    fill: Style.card
                    onClicked: page.health.openSettings()
                }
                Note {
                    visible: page.openCount > 0
                    topPadding: 8
                    text: page.openCount === 1 ? "Ein Training ist noch nicht übertragen."
                                               : page.openCount + " Trainings sind noch nicht übertragen."
                }
                FrameButton {
                    objectName: "sendOpenButton"
                    width: parent.width
                    visible: page.openCount > 0 && page.status !== "unavailable"
                    text: "Jetzt übertragen"
                    fill: Style.card
                    onClicked: page.health.sendOpen()
                }
            }

            Column {
                width: content.columnWidth
                spacing: 12
                Heading { text: "Ein Training fehlt in Google Health?" }
                Note {
                    objectName: "googleHealthHelp"
                    text: "Mobeatz schreibt deine Trainings nur in Health Connect. Google Health holt sie sich dort selbst ab "
                          + "und braucht dafür eigene Leserechte.\n\n"
                          + "Öffne Health Connect, dann die App-Berechtigungen und dort Google Health. Erlaube das Lesen "
                          + "von Trainings, Puls, Leistung, Distanz, Geschwindigkeit und Kalorien (alle und aktive)."
                }
                Note {
                    text: "Steht bei einem Training „Übertragen“, liegt es in Health Connect. Dann fehlt nur noch dieser Schritt."
                }
                Note { text: "Simulierte Trainings werden nie übertragen." }
            }
        }
    }
}
