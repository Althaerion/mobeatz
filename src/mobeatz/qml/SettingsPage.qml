import QtQuick 2.15
import QtQuick.Templates 2.15 as T
import "."

// The settings: the wizard, and the settings of QZ by section or by search (SettingsDirectory). A tap opens the setting
// on its page in QZ
MobeatzPage {
    id: page
    objectName: "mobeatzSettingsPage"
    title: "Einstellungen"
    property string openSection: ""
    property alias query: searchField.text
    property string notice: ""
    readonly property bool searching: searchField.displayText.trim() !== ""
    signal settingRequested(string key)

    function goBack() {
        if (query === "")
            return false
        searchField.clear()
        return true
    }
    function fill() {
        if (!app)
            return
        var rows = []
        if (searching) {
            rows = app.settings.search(searchField.displayText)
        } else {
            var sections = app.settings.sections()
            for (var i = 0; i < sections.length; i++) {
                rows.push(sections[i])
                if (sections[i].name === openSection)
                    rows = rows.concat(app.settings.settingsIn(openSection))
            }
        }
        var y = list.contentY
        list.model = rows
        list.contentY = Math.max(0, Math.min(y, list.contentHeight - list.height))
    }
    function switchOn(entry) {
        var waiting = app.functions.switchOn(entry.functionId)
        notice = "„" + entry.functionName + "“ ist eingeschaltet."
                 + (waiting.length > 0 ? " Schließe die App und öffne sie neu, damit alles davon wirkt." : "")
    }

    Component.onCompleted: fill()
    onOpenSectionChanged: fill()
    onSearchingChanged: list.contentY = 0
    Connections {
        target: page.app ? page.app.functions : null
        function onChanged() { page.fill() }
    }
    Timer { id: searchDelay; interval: 200; onTriggered: { page.fill(); list.contentY = 0 } }

    Grid {
        id: top
        width: parent.width
        columns: page.landscape ? 2 : 1
        spacing: 8
        readonly property real cellWidth: page.landscape ? (width - spacing) / 2 : width
        Rectangle {
            width: top.cellWidth; height: 48
            radius: 24
            color: Style.card
            border { width: searchField.activeFocus ? 2 : 0; color: Style.accent }
            TextInput {
                id: searchField
                objectName: "searchField"
                anchors { fill: parent; leftMargin: 20; rightMargin: clearButton.visible ? 52 : 20 }
                verticalAlignment: TextInput.AlignVCenter
                clip: true
                selectByMouse: true
                inputMethodHints: Qt.ImhNoPredictiveText
                color: Style.text
                font { family: Style.textFont; pixelSize: 17 }
                Accessible.role: Accessible.EditableText
                Accessible.name: "Einstellung suchen" + (displayText !== "" ? ": " + displayText : "")
                onDisplayTextChanged: { page.notice = ""; searchDelay.restart() }
                onAccepted: Qt.inputMethod.hide()
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: searchField.displayText === ""
                    text: "Einstellung suchen"
                    color: Style.dimText
                    font: searchField.font
                }
            }
            FrameButton {
                id: clearButton
                objectName: "clearButton"
                anchors.right: parent.right
                visible: page.searching
                text: "×"
                fill: "transparent"
                Accessible.name: "Suche leeren"
                onClicked: searchField.clear()
            }
        }
        FrameButton {
            objectName: "functionsButton"
            width: top.cellWidth
            text: "Geräte und Funktionen wählen"
            fill: Style.card; ink: Style.text
            onClicked: page.pageRequested("WizardPage.qml")
        }
        FrameButton {
            objectName: "betaButton"
            width: top.cellWidth
            text: "Beta-Funktionen"
            fill: Style.card; ink: Style.text
            onClicked: page.pageRequested("BetaPage.qml")
        }
        FrameButton {
            objectName: "musicBeatButton"
            width: top.cellWidth
            visible: page.app !== null && page.app.live.musicBeat.offered
            text: "Musiktakt"
            fill: Style.card; ink: Style.text
            onClicked: page.pageRequested("MusicBeatPage.qml")
        }
        FrameButton {
            objectName: "backupButton"
            width: top.cellWidth
            text: "Datensicherung"
            fill: Style.card; ink: Style.text
            onClicked: page.pageRequested("BackupPage.qml")
        }
        FrameButton {
            objectName: "rawRecordingsButton"
            width: top.cellWidth
            text: "Rohdaten"
            fill: Style.card; ink: Style.text
            onClicked: page.pageRequested("RawRecordings.qml")
        }
        FrameButton {
            objectName: "backgroundButton"
            width: top.cellWidth
            text: "Neben anderen Apps"
            fill: Style.card; ink: Style.text
            onClicked: page.pageRequested("BackgroundPage.qml")
        }
        FrameButton {
            objectName: "announcementsButton"
            width: top.cellWidth
            text: "Ansagen"
            fill: Style.card; ink: Style.text
            onClicked: page.pageRequested("AnnouncementsPage.qml")
        }
    }

    Text {
        id: noteText
        objectName: "noteText"
        anchors { top: top.bottom; topMargin: 12 }
        width: parent.width
        text: page.notice !== "" ? page.notice
              : !page.searching ? "Erweitert"
              : list.count === 0 ? "Nichts gefunden. Versuche ein anderes Wort."
              : list.count + " Treffer"
        color: page.notice !== "" ? Style.accent : Style.dimText
        wrapMode: Text.WordWrap
        font { family: Style.boldFont; bold: true; pixelSize: 15 }
    }

    ListView {
        id: list
        anchors { left: parent.left; right: parent.right; top: noteText.bottom; bottom: parent.bottom; topMargin: 8 }
        clip: true
        spacing: 4
        boundsBehavior: Flickable.StopAtBounds
        onMovementStarted: Qt.inputMethod.hide()

        delegate: T.AbstractButton {
            id: row
            readonly property bool isSection: modelData.key === undefined
            readonly property bool isOpen: isSection && modelData.name === page.openSection
            readonly property bool off: !isSection && !modelData.on
            objectName: isSection ? "section_" + modelData.name : "setting_" + modelData.key
            width: list.width
            height: Math.max(isSection ? 56 : 48, texts.height + 20)
            text: isSection ? modelData.title : modelData.name
            Accessible.name: isSection ? text + ", " + modelData.count + " Einstellungen" + (isOpen ? ", geöffnet" : "")
                                       : text + ". " + info.text
            Accessible.onPressAction: clicked()
            onClicked: {
                Qt.inputMethod.hide()
                if (isSection)
                    page.openSection = isOpen ? "" : modelData.name
                else if (!off)
                    page.settingRequested(modelData.key)
            }
            background: Rectangle {
                radius: 14
                color: row.down && !row.off ? Qt.darker(Style.card, 1.2)
                       : row.isSection || page.searching ? Style.card : "transparent"
                border { width: row.visualFocus ? 3 : 0; color: Style.accent }
            }
            contentItem: Item {
                Column {
                    id: texts
                    anchors {
                        left: parent.left; leftMargin: row.isSection || page.searching ? 16 : 32
                        right: row.off ? onButton.left : count.left; rightMargin: 12
                        verticalCenter: parent.verticalCenter
                    }
                    Text {
                        width: parent.width
                        text: row.text
                        color: row.off ? Style.dimText : Style.text
                        wrapMode: Text.WordWrap
                        font { family: row.isSection ? Style.boldFont : Style.textFont; bold: row.isSection; pixelSize: 17 }
                    }
                    Text {
                        id: info
                        width: parent.width
                        visible: text !== ""
                        text: row.isSection || !page.searching ? ""
                              : row.off ? "Gehört zu „" + modelData.functionName + "“, das ist abgeschaltet." : modelData.section
                        color: Style.dimText
                        wrapMode: Text.WordWrap
                        font { family: Style.textFont; pixelSize: 14 }
                    }
                }
                Text {
                    id: count
                    anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
                    visible: !row.off
                    text: !row.isSection ? "›" : row.isOpen ? "–" : modelData.count
                    color: Style.dimText
                    font { family: Style.textFont; pixelSize: 17 }
                }
                FrameButton {
                    id: onButton
                    objectName: row.isSection ? "" : "switchOn_" + modelData.key
                    anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter }
                    visible: row.off
                    text: "Einschalten"
                    fill: Style.accent; ink: Style.ink
                    Accessible.name: row.off ? modelData.functionName + " einschalten" : ""
                    onClicked: page.switchOn(modelData)
                }
            }
        }
    }
}
