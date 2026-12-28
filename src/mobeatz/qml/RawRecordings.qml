import QtQuick 2.15
import QtQuick.Controls 2.15
import "."

// The raw recordings of the trainings: space, share, delete. Context property rawRecordings (RawRecordingStore)
MobeatzPage {
    id: page
    objectName: "rawRecordingsPage"
    title: "Rohdaten"

    property var selected: null // the entry of the open dialog
    property string action: ""  // "share" or "delete"
    property bool failed: false

    readonly property var german: Qt.locale("de_DE")
    readonly property int margin: Math.max(0, (list.width - 720) / 2)

    Component.onCompleted: rawRecordings.refresh()

    function sizeText(bytes) {
        return bytes < 1000000 ? Math.ceil(bytes / 1000) + " kB"
                               : Number(bytes / 1000000).toLocaleString(german, "f", 1) + " MB"
    }
    function dateText(start) { return start.toLocaleString(german, "ddd d. MMMM yyyy, HH:mm") + " Uhr" }
    function open(entry, what) { failed = false; selected = entry; action = what }
    function close() { selected = null }
    function goBack() {
        if (selected === null)
            return false
        close()
        return true
    }

    component PageButton: FrameButton {
        fill: "#574560"; ink: Style.text
        opacity: enabled ? 1 : 0.4
    }

    ListView {
        id: list
        anchors.fill: parent
        spacing: 12
        model: rawRecordings.files
        ScrollBar.vertical: ScrollBar {}

        header: Column {
            x: page.margin
            width: list.width - 2 * page.margin
            spacing: 4
            topPadding: 8; bottomPadding: 20
            // Another width breaks the text elsewhere. The list would keep its first card in place and cut the title
            onHeightChanged: Qt.callLater(list.positionViewAtBeginning)
            Text {
                objectName: "space"
                width: parent.width
                wrapMode: Text.WordWrap
                text: rawRecordings.files.length === 0 ? "Noch keine Aufzeichnung"
                      : rawRecordings.files.length + (rawRecordings.files.length === 1 ? " Aufzeichnung" : " Aufzeichnungen")
                        + ", " + page.sizeText(rawRecordings.totalSize) + " belegt"
                color: Style.accent
                font { family: Style.boldFont; bold: true; pixelSize: 18 }
            }
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: "Jedes Training wird so mitgeschrieben, wie der Trainer es sendet. Damit lassen sich falsche Werte später "
                      + "nachstellen. Die Dateien bleiben auf diesem Handy, bis du sie teilst oder löschst."
                color: Style.dimText
                font { family: Style.textFont; pixelSize: 16 }
                lineHeight: 1.15
            }
            Text {
                objectName: "storageFull"
                width: parent.width
                visible: typeof mobeatz !== "undefined" && mobeatz.storageFull === true
                wrapMode: Text.WordWrap
                text: "Der Speicher ist voll. Das laufende Training wird erst wieder mitgeschrieben, wenn Platz frei ist. Bis dahin "
                      + "merkt sich die App die Daten."
                color: Style.accent
                font { family: Style.boldFont; bold: true; pixelSize: 16 }
            }
        }

        footer: Item { width: 1; height: 24 }

        delegate: Rectangle {
            x: page.margin
            width: list.width - 2 * page.margin
            height: content.height + 32
            radius: 20
            color: Style.card
            readonly property bool wide: width > 560

            Item {
                id: content
                x: 20; y: 16
                width: parent.width - 40
                height: parent.wide ? Math.max(entry.height, buttons.height) : entry.height + 12 + buttons.height
                Column {
                    id: entry
                    width: parent.width - (parent.parent.wide ? buttons.width + 16 : 0)
                    anchors.verticalCenter: parent.parent.wide ? parent.verticalCenter : undefined
                    spacing: 2
                    Text {
                        width: parent.width
                        text: page.dateText(modelData.start)
                        wrapMode: Text.WordWrap
                        color: Style.text
                        font { family: Style.boldFont; bold: true; pixelSize: 18 }
                    }
                    Text {
                        width: parent.width
                        text: (modelData.trainer || "Unbekannter Trainer") + ", " + page.sizeText(modelData.size)
                              + (modelData.writing ? ", läuft gerade" : "")
                        wrapMode: Text.WordWrap
                        color: modelData.writing ? Style.accent : Style.dimText
                        font { family: Style.textFont; pixelSize: 16 }
                    }
                }
                Row {
                    id: buttons
                    anchors.right: parent.parent.wide ? parent.right : undefined
                    anchors.bottom: parent.parent.wide ? undefined : parent.bottom
                    anchors.verticalCenter: parent.parent.wide ? parent.verticalCenter : undefined
                    spacing: 8
                    // the file is not complete before the training ends
                    PageButton { text: "Teilen"; enabled: !modelData.writing; onClicked: page.open(modelData, "share") }
                    PageButton { text: "Löschen"; enabled: !modelData.writing; onClicked: page.open(modelData, "delete") }
                }
            }
        }
    }

    // Nothing is shared or deleted without this second step
    Rectangle {
        parent: page
        anchors.fill: parent
        visible: page.selected !== null
        color: "#c0100a12"
        MouseArea { anchors.fill: parent; onClicked: page.close(); onWheel: wheel.accepted = true }

        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width - 32, 440)
            height: dialog.height + 48
            radius: 24
            color: Style.card
            MouseArea { anchors.fill: parent }

            Column {
                id: dialog
                x: 24; y: 24
                width: parent.width - 48
                spacing: 12
                Text {
                    width: parent.width
                    text: page.action === "delete" ? "Aufzeichnung löschen?" : "Aufzeichnung teilen"
                    wrapMode: Text.WordWrap
                    color: Style.text
                    font { family: Style.numberFont; pixelSize: 24 }
                }
                Text {
                    width: parent.width
                    text: !page.selected ? ""
                          : page.failed ? "Das hat nicht geklappt. Die Datei ist nicht lesbar oder gehört nicht mehr der App."
                          : page.action === "delete"
                            ? page.dateText(page.selected.start) + "\nDas Training selbst bleibt erhalten. Die Rohdaten lassen sich nicht wiederherstellen."
                            : "Testdaten enthalten kein Datum, keine Geräteadresse und kein Gewicht. Trainername, Puls und Trainingswerte bleiben "
                              + "drin.\nVollständig heißt: auch mit Datum, Gewicht und Gerätebericht. Darin kann die Seriennummer des Trainers stehen."
                    wrapMode: Text.WordWrap
                    color: Style.dimText
                    font { family: Style.textFont; pixelSize: 16 }
                    lineHeight: 1.15
                }
                PageButton {
                    width: parent.width
                    visible: page.action === "share"
                    text: "Als Testdaten teilen"
                    fill: Style.accent; ink: Style.ink
                    onClicked: if (rawRecordings.shareTestData(page.selected.file)) page.close(); else page.failed = true
                }
                PageButton {
                    width: parent.width
                    visible: page.action === "share"
                    text: "Vollständig teilen"
                    onClicked: { rawRecordings.share(page.selected.file); page.close() }
                }
                PageButton {
                    objectName: "confirmDelete"
                    width: parent.width
                    visible: page.action === "delete"
                    text: "Löschen"
                    fill: Style.accent; ink: Style.ink
                    onClicked: if (rawRecordings.remove(page.selected.file)) page.close(); else page.failed = true
                }
                PageButton { width: parent.width; text: "Abbrechen"; fill: "transparent"; onClicked: page.close() }
            }
        }
    }
}
