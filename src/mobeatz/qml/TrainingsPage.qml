import QtQuick 2.15
import "."
import "trainingtext.js" as Texts

// All stored trainings, newest first, and the filters for them
Rectangle {
    id: page
    objectName: "trainingsPage"
    property QtObject trainings // TrainingStore
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0
    property int days: 0 // the period back from today, 0 is without a limit
    property string kind: ""
    property string tag: ""
    property bool simulated: false
    property bool choosing: false // a tap chooses the template instead of opening the training
    property string templateId: "" // the training that runs along
    signal opened(string id)
    signal templateChosen(string id) // empty: none
    signal closeRequested()
    signal importRequested()
    signal comparisonRequested()

    readonly property bool landscape: width > height
    readonly property bool filtered: days > 0 || kind !== "" || tag !== ""
    property bool filtersOpen: false // in portrait, in landscape they are always there
    property var found: []
    property bool onlySimulated: false // nothing to see before the filter shows them
    color: Style.ground

    function search() {
        if (!trainings) return
        var filter = { kind: kind, tag: tag, simulated: simulated }
        if (days > 0) {
            filter.from = new Date()
            filter.from.setDate(filter.from.getDate() - days)
        }
        found = trainings.find(filter).filter(function (training) { return !page.choosing || !training.excluded })
        onlySimulated = found.length === 0 && !filtered && !simulated && trainings.find({ simulated: true }).length > 0
    }
    onDaysChanged: search()
    onKindChanged: search()
    onTagChanged: search()
    onSimulatedChanged: search()
    Component.onCompleted: search()
    Connections {
        target: page.trainings
        function onChanged() {
            if (page.tag !== "" && page.trainings.tags.indexOf(page.tag) < 0) page.tag = "" // its last training is gone
            page.search()
        }
    }

    MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: wheel.accepted = true } // nothing reaches the page below

    component Heading: Text {
        color: Style.dimText
        topPadding: 6
        font { family: Style.boldFont; bold: true; pixelSize: 14 }
    }

    Item {
        anchors {
            fill: parent
            leftMargin: page.insetLeft + 16; rightMargin: page.insetRight + 16
            topMargin: page.insetTop + 8; bottomMargin: page.insetBottom + 8
        }
        Text {
            anchors.verticalCenter: closeButton.verticalCenter
            objectName: "trainingsTitle"
            text: page.choosing ? "Vorlage wählen" : "Trainings"
            color: Style.text
            font { family: Style.numberFont; pixelSize: 24 }
        }
        FrameButton {
            id: importButton
            anchors { right: closeButton.left; rightMargin: 8 }
            objectName: "importButton"
            visible: !page.choosing
            text: "Import"
            Accessible.name: "Trainings importieren"
            onClicked: page.importRequested()
        }
        FrameButton {
            anchors { right: page.choosing ? closeButton.left : importButton.left; rightMargin: 8 }
            objectName: "filterButton"
            visible: !page.landscape
            text: page.filtersOpen ? "Zu" : page.filtered || page.simulated ? "Filter an" : "Filter"
            onClicked: page.filtersOpen = !page.filtersOpen
        }
        FrameButton {
            id: closeButton
            objectName: "closeTrainingsButton"
            anchors.right: parent.right
            text: page.choosing ? "Zurück" : "Fertig"
            fill: Style.accent; ink: Style.ink
            onClicked: page.closeRequested()
        }

        Flickable {
            id: filters
            visible: page.landscape || page.filtersOpen
            y: 56
            width: page.landscape ? 300 : parent.width
            height: page.landscape ? parent.height - y : Math.min(filterColumn.height, parent.height * 0.5)
            contentHeight: filterColumn.height
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            Column {
                id: filterColumn
                width: parent.width
                spacing: 2
                Heading { text: "Zeitraum" }
                Flow {
                    width: parent.width
                    spacing: 6
                    Repeater {
                        model: [{ days: 0, name: "Alle" }, { days: 28, name: "4 Wochen" }, { days: 91, name: "3 Monate" }, { days: 365, name: "1 Jahr" }]
                        Choice {
                            objectName: "period-" + modelData.days
                            text: modelData.name
                            selected: page.days === modelData.days
                            onClicked: page.days = modelData.days
                        }
                    }
                }
                Heading { text: "Trainingsart" }
                Flow {
                    width: parent.width
                    spacing: 6
                    Repeater {
                        model: Texts.kinds
                        Choice {
                            objectName: "filterKind-" + modelData.id
                            text: modelData.name
                            selected: page.kind === modelData.id
                            onClicked: page.kind = selected ? "" : modelData.id
                        }
                    }
                }
                Heading { text: "Schlagwort"; visible: tagChoices.count > 0 }
                Flow {
                    width: parent.width
                    spacing: 6
                    Repeater {
                        id: tagChoices
                        model: page.trainings ? page.trainings.tags : []
                        Choice {
                            objectName: "tag-" + modelData
                            text: modelData
                            selected: page.tag === modelData
                            onClicked: page.tag = selected ? "" : modelData
                        }
                    }
                }
                Heading { text: "Simulator" }
                Choice {
                    objectName: "simulatedFilter"
                    text: "Simulierte zeigen"
                    selected: page.simulated
                    onClicked: page.simulated = !page.simulated
                }
            }
        }

        ListView {
            id: list
            anchors {
                left: page.landscape ? filters.right : parent.left; leftMargin: page.landscape ? 24 : 0
                right: parent.right; top: parent.top; bottom: parent.bottom
                topMargin: page.landscape || !page.filtersOpen ? 56 : 64 + filters.height
            }
            clip: true
            spacing: 8
            boundsBehavior: Flickable.StopAtBounds
            model: page.found
            header: Item {
                width: list.width
                height: comparisonButton.visible ? comparisonButton.height : noTemplate.visible ? noTemplate.height + 8 : 0
                FrameButton {
                    id: noTemplate
                    objectName: "noTemplateButton"
                    visible: page.choosing && page.templateId !== ""
                    width: parent.width
                    text: "Ohne Vorlage trainieren"
                    onClicked: page.templateChosen("")
                }
                FrameButton {
                    id: comparisonButton
                    objectName: "comparisonButton"
                    visible: !page.choosing
                    width: parent.width
                    height: 56
                    bottomInset: 8
                    bottomPadding: 8
                    text: "Vergleich und Trends"
                    fill: Style.card
                    onClicked: page.comparisonRequested()
                }
            }
            delegate: Rectangle {
                id: row
                objectName: "training-" + modelData.id
                readonly property string kindName: Texts.kindName(modelData.kind)
                width: list.width
                height: entry.height + 24
                radius: 16
                color: touch.pressed ? "#574560" : Style.card
                Accessible.role: Accessible.Button
                Accessible.name: modelData.title + ", " + facts.text
                Accessible.onPressAction: open()
                function open() { page.choosing ? page.templateChosen(modelData.id) : page.opened(modelData.id) }
                Column {
                    id: entry
                    y: 12
                    x: 16
                    width: parent.width - 32
                    spacing: 3
                    Text {
                        width: parent.width
                        text: modelData.title
                        elide: Text.ElideRight
                        color: Style.text
                        font { family: Style.boldFont; bold: true; pixelSize: 18 }
                    }
                    Text {
                        width: parent.width
                        visible: text !== ""
                        text: [modelData.id === page.templateId ? "Läuft als Vorlage mit" : "", modelData.simulated ? "Simuliert" : "", modelData.transferState === "failed" ? "Nicht in Health Connect" : "",
                               modelData.excluded ? "Nicht im Vergleich" : "",
                               modelData.corrected ? "Korrigiert" : "", modelData.name !== "" ? Qt.formatDateTime(modelData.start, "dd.MM.yyyy, HH:mm") : "",
                               row.kindName, modelData.tags.join(", ")].filter(function (part) { return part !== "" }).join(" · ")
                        elide: Text.ElideRight
                        color: modelData.simulated || modelData.id === page.templateId ? Style.accent : Style.dimText
                        font { family: Style.textFont; pixelSize: 15 }
                    }
                    Text {
                        id: facts
                        width: parent.width
                        text: Texts.duration(modelData.seconds) + " · " + Texts.number(modelData.averagePower) + " W · "
                              + Texts.number(modelData.averageHeart) + " bpm · " + Texts.number(modelData.efficiency, 2) + " W je bpm"
                        elide: Text.ElideRight
                        color: Style.text
                        font { family: Style.textFont; pixelSize: 15 }
                    }
                }
                MouseArea { id: touch; anchors.fill: parent; onClicked: row.open() }
            }
        }
        Text {
            objectName: "nothingFound"
            anchors { left: list.left; right: list.right; top: list.top; topMargin: 24 + (list.headerItem ? list.headerItem.height : 0) }
            visible: page.found.length === 0
            text: page.filtered ? "Kein Training passt zu diesen Filtern."
                : page.onlySimulated ? "Es gibt nur simulierte Trainings. Sie erscheinen mit dem Filter „Simulierte zeigen“."
                                : "Noch kein Training. Jedes Training erscheint hier, sobald du es beendest."
            color: Style.dimText
            wrapMode: Text.WordWrap
            font { family: Style.textFont; pixelSize: 17 }
        }
    }
}
