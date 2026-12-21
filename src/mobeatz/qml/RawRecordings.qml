import QtQuick 2.15
import QtQuick.Controls 2.15

// The raw recordings of the trainings: space, share, delete. Context property rawRecordings (RawRecordingStore)
Rectangle {
    id: page
    color: "#1d1420"

    property var selected: null // the entry of the open dialog
    property string action: ""  // "share" or "delete"
    property bool failed: false

    readonly property color card: "#33263a"
    readonly property color text: "#fff6ea"
    readonly property color dimText: "#cdbfce"
    readonly property color accent: "#f3b25e"
    readonly property var german: Qt.locale("de_DE")
    readonly property int margin: Math.max(16, (width - 720) / 2)

    Component.onCompleted: rawRecordings.refresh()

    function sizeText(bytes) {
        return bytes < 1000000 ? Math.ceil(bytes / 1000) + " kB"
                               : Number(bytes / 1000000).toLocaleString(german, "f", 1) + " MB"
    }
    function dateText(start) { return start.toLocaleString(german, "ddd d. MMMM yyyy, HH:mm") + " Uhr" }
    function open(entry, what) { failed = false; selected = entry; action = what }
    function close() { selected = null }

    component PageButton: AbstractButton {
        id: button
        property color fill: "#574560"
        property color ink: page.text
        implicitWidth: label.implicitWidth + 36
        implicitHeight: 48
        opacity: enabled ? 1 : 0.4
        Accessible.name: text
        background: Rectangle {
            radius: 24
            color: button.down ? Qt.darker(button.fill, 1.3) : button.fill
            border { width: button.visualFocus ? 3 : 0; color: button.ink }
        }
        contentItem: Text {
            id: label
            text: button.text
            color: button.ink
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            font { pixelSize: 16; weight: Font.Medium }
        }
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
            topPadding: 24; bottomPadding: 20
            // Another width breaks the text elsewhere. The list would keep its first card in place and cut the title
            onHeightChanged: Qt.callLater(list.positionViewAtBeginning)
            Text { text: "Rohdaten"; color: page.text; font { pixelSize: 28; bold: true } }
            Text {
                objectName: "space"
                width: parent.width
                wrapMode: Text.WordWrap
                text: rawRecordings.files.length === 0 ? "Noch keine Aufzeichnung"
                      : rawRecordings.files.length + (rawRecordings.files.length === 1 ? " Aufzeichnung" : " Aufzeichnungen")
                        + ", " + page.sizeText(rawRecordings.totalSize) + " belegt"
                color: page.accent
                font { pixelSize: 18; weight: Font.Medium }
            }
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: "Jedes Training wird so mitgeschrieben, wie der Trainer es sendet. Damit lassen sich falsche Werte später "
                      + "nachstellen. Die Dateien bleiben auf diesem Handy, bis du sie teilst oder löschst."
                color: page.dimText
                font.pixelSize: 16
                lineHeight: 1.15
            }
        }

        footer: Item { width: 1; height: 24 }

        delegate: Rectangle {
            x: page.margin
            width: list.width - 2 * page.margin
            height: content.height + 32
            radius: 20
            color: page.card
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
                        color: page.text
                        font { pixelSize: 18; weight: Font.Medium }
                    }
                    Text {
                        width: parent.width
                        text: (modelData.trainer || "Unbekannter Trainer") + ", " + page.sizeText(modelData.size)
                              + (modelData.writing ? ", läuft gerade" : "")
                        wrapMode: Text.WordWrap
                        color: modelData.writing ? page.accent : page.dimText
                        font.pixelSize: 16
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
        anchors.fill: parent
        visible: page.selected !== null
        color: "#c0100a12"
        MouseArea { anchors.fill: parent; onClicked: page.close(); onWheel: wheel.accepted = true }

        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width - 32, 440)
            height: dialog.height + 48
            radius: 24
            color: page.card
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
                    color: page.text
                    font { pixelSize: 24; bold: true }
                }
                Text {
                    width: parent.width
                    text: !page.selected ? ""
                          : page.failed ? "Das hat nicht geklappt. Die Datei ist nicht lesbar oder gehört nicht mehr der App."
                          : page.action === "delete"
                            ? page.dateText(page.selected.start) + "\nDas Training selbst bleibt erhalten. Die Rohdaten lassen sich nicht wiederherstellen."
                            : "Testdaten enthalten kein Datum, keine Geräteadresse und kein Gewicht. Trainername, Puls und Trainingswerte bleiben "
                              + "drin.\nVollständig heißt: auch mit Datum und Gewicht."
                    wrapMode: Text.WordWrap
                    color: page.dimText
                    font.pixelSize: 16
                    lineHeight: 1.15
                }
                PageButton {
                    width: parent.width
                    visible: page.action === "share"
                    text: "Als Testdaten teilen"
                    fill: page.accent; ink: page.color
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
                    fill: page.accent; ink: page.color
                    onClicked: if (rawRecordings.remove(page.selected.file)) page.close(); else page.failed = true
                }
                PageButton { width: parent.width; text: "Abbrechen"; fill: "transparent"; onClicked: page.close() }
            }
        }
    }
}
