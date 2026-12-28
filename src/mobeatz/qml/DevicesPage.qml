import QtQuick 2.15
import "."

// Choice of the trainer and of the belt. A tap on a row connects it
Rectangle {
    id: page
    property QtObject devices // DeviceSelection
    property bool connected: false
    property bool simulated: false
    property bool beltsOffered: true // the function is on, else QZ is kept from using one
    onBeltsOfferedChanged: if (!beltsOffered) belts = false
    property string notice // below the title
    property bool canClose: false // there is a training to go back to
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0
    signal closeRequested()
    signal simulationRequested()
    signal bikeSimulationRequested()
    signal classicRequested()
    signal menuRequested()

    property string forgetAddress: "" // the row that asks whether to forget its trainer
    onBeltsChanged: forgetAddress = ""
    property bool belts: false // the belts are shown, else the trainers
    readonly property bool landscape: width > height
    readonly property QtObject list: !devices ? null : belts ? devices.belts : devices.trainers
    readonly property string chosenAddress: !devices ? "" : belts ? devices.beltAddress : devices.trainerAddress
    readonly property string chosenName: !devices ? "" : belts ? devices.beltName : devices.trainerName
    readonly property var known: devices ? devices.knownTrainers : ({})

    // Nothing to choose from: why, and what to do
    readonly property string problem: devices ? devices.problem : ""
    readonly property bool nothingFound: devices !== null && devices.searchedLong && list.count === 0
    readonly property string hint: problem === "permission" ? "Mobeatz darf nicht nach Geräten in der Nähe suchen."
        : problem === "bluetooth" ? "Bluetooth ist ausgeschaltet."
        : problem === "location" ? "Der Standort ist ausgeschaltet. Bis Android 11 lassen sich Geräte nur mit eingeschaltetem Standort finden."
        : !nothingFound ? (list && list.count === 0 && !(chosenName !== "" && (connected || !belts)) ? "Suche läuft …" : "")
        : belts ? "Kein Pulsgurt gefunden. Lege ihn an und feuchte die Kontakte an. Ist er mit einer anderen App verbunden, trenne ihn dort."
        : chosenName !== "" ? "" : "Kein Trainer gefunden. Schalte ihn ein und tritt kurz an. Ist er noch mit QZ oder einem anderen Handy verbunden, trenne ihn dort."
    readonly property string solution: problem === "permission" ? "Berechtigung erteilen"
        : problem === "bluetooth" ? "Bluetooth einschalten"
        : problem === "location" ? "Standort einschalten" : ""

    color: Style.ground
    MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: wheel.accepted = true } // nothing reaches the page below

    readonly property real edgeLeft: Math.max(20, insetLeft + 12)
    readonly property real edgeRight: Math.max(20, insetRight + 12)
    readonly property real edgeTop: Math.max(16, insetTop + 8)
    readonly property real edgeBottom: Math.max(16, insetBottom + 8)
    readonly property real sideWidth: landscape ? Math.min(330, width * 0.38) : width - edgeLeft - edgeRight

    Column {
        id: head
        x: page.edgeLeft; y: page.edgeTop
        width: page.sideWidth
        spacing: 12
        Text {
            objectName: "pageTitle"
            width: parent.width
            text: page.belts ? "Pulsgurt wählen" : "Trainer wählen"
            color: Style.text
            font { family: Style.numberFont; pixelSize: 26 }
        }
        Text {
            objectName: "devicesNotice"
            width: parent.width
            visible: page.notice !== ""
            text: page.notice
            color: Style.accent
            wrapMode: Text.WordWrap
            font { family: Style.textFont; pixelSize: 16 }
        }
        Row {
            visible: page.beltsOffered
            spacing: 8
            FrameButton {
                objectName: "trainersTab"
                width: (page.sideWidth - 8) / 2
                text: "Trainer"
                fill: page.belts ? Style.card : Style.accent; ink: page.belts ? Style.text : Style.ink
                onClicked: page.belts = false
            }
            FrameButton {
                objectName: "beltsTab"
                width: (page.sideWidth - 8) / 2
                text: "Pulsgurt"
                fill: page.belts ? Style.accent : Style.card; ink: page.belts ? Style.ink : Style.text
                onClicked: page.belts = true
            }
        }
    }

    Column {
        id: foot
        x: page.edgeLeft
        y: page.height - page.edgeBottom - height
        width: page.sideWidth
        spacing: 8
        FrameButton {
            objectName: "automaticButton"
            width: parent.width
            visible: !page.belts
            text: "Bekannte automatisch verbinden: " + (page.devices && page.devices.automatic ? "an" : "aus")
            fill: Style.card
            onClicked: page.devices.automatic = !page.devices.automatic
        }
        Row {
            visible: !page.canClose
            spacing: 8
            FrameButton {
                objectName: "menuButton"
                width: (page.sideWidth - 8) / 2
                text: "Menü"
                fill: Style.card
                onClicked: page.menuRequested()
            }
            FrameButton {
                objectName: "simulationButton"
                width: (page.sideWidth - 8) / 2
                visible: !page.belts
                text: "Simulation"
                fill: Style.card
                onClicked: page.simulationRequested()
            }
        }
        FrameButton {
            objectName: "bikeSimulationButton"
            width: parent.width
            visible: !page.canClose && !page.belts
            text: "Simulation eines Rads"
            fill: Style.card
            onClicked: page.bikeSimulationRequested()
        }
        FrameButton {
            objectName: "classicButton"
            width: parent.width
            visible: !page.canClose
            text: "QZ-Oberfläche"
            fill: Style.card
            onClicked: page.classicRequested()
        }
        FrameButton {
            objectName: "closeButton"
            width: parent.width
            visible: page.canClose
            text: "Zurück"
            fill: Style.accent; ink: Style.ink
            onClicked: page.closeRequested()
        }
    }

    ListView {
        id: rows
        objectName: "deviceRows"
        x: page.landscape ? head.x + head.width + 24 : page.edgeLeft
        y: page.landscape ? page.edgeTop : head.y + head.height + 16
        width: page.width - x - page.edgeRight
        height: (page.landscape ? page.height - page.edgeBottom : foot.y - 12) - y
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: page.list

        // The finger is on the list: the order stays. After a move a tap may be meant for the row that was there
        property bool touched: false
        Binding { target: page.list; property: "frozen"; value: rows.touched || rows.moving; when: page.list !== null }
        Timer { id: justMoved; interval: 400 }
        readonly property bool settled: !justMoved.running
        Connections {
            target: page.list
            function onMoved() { justMoved.restart() }
        }
        move: Transition { NumberAnimation { property: "y"; duration: 200 } }
        displaced: Transition { NumberAnimation { property: "y"; duration: 200 } }

        header: Column {
            width: rows.width
            Rectangle { // what is chosen. A connected device is not found any more, so it has its own place
                objectName: "chosenCard"
                visible: page.chosenName !== ""
                width: parent.width
                height: visible ? Math.max(texts.height + 24, 72) : 0
                radius: 16
                color: "transparent"
                border { width: 2; color: Style.accent }
                Column {
                    id: texts
                    anchors { left: parent.left; leftMargin: 16; right: dropButton.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
                    spacing: 2
                    Text {
                        objectName: "chosenName"
                        width: parent.width
                        text: page.chosenName
                        elide: Text.ElideRight
                        color: Style.text
                        font { family: Style.boldFont; bold: true; pixelSize: 18 }
                    }
                    Text {
                        objectName: "chosenState"
                        width: parent.width
                        wrapMode: Text.WordWrap
                        text: !page.devices ? ""
                            : (page.belts ? (page.devices.beltConnected ? "Verbunden"
                                            : page.connected && !page.simulated ? "Wird gesucht …" : "Wird mit dem Trainer verbunden")
                            : page.connected ? "Verbunden"
                            : page.devices.trainerSilent ? "Antwortet nicht. Die App versucht es weiter." : "Verbinde …")
                              + (page.chosenAddress !== "" ? " · Adresse …" + page.chosenAddress.slice(-5) : "")
                        color: Style.dimText
                        font { family: Style.textFont; pixelSize: 15 }
                    }
                    Text { // for finding out what the trainer can do
                        objectName: "deviceReport"
                        width: parent.width
                        visible: !page.belts && text !== ""
                        text: page.devices ? page.devices.deviceReport : ""
                        wrapMode: Text.WordWrap
                        color: Style.dimText
                        font { family: Style.textFont; pixelSize: 15 }
                    }
                }
                FrameButton {
                    id: dropButton
                    objectName: "dropButton"
                    anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
                    text: page.belts ? "Ohne Gurt" : page.connected ? "Trennen" : "Abbrechen"
                    fill: Style.card
                    onClicked: page.belts ? page.devices.chooseNoBelt() : page.devices.releaseTrainer()
                }
            }
            Column { // how the chosen trainer is evaluated and controlled
                visible: !page.belts && page.chosenName !== ""
                width: parent.width
                topPadding: 12; bottomPadding: 4
                spacing: 8
                Text {
                    text: "Geräteart"
                    color: Style.text
                    font { family: Style.boldFont; bold: true; pixelSize: 16 }
                }
                Flow {
                    width: parent.width
                    spacing: 8
                    Repeater {
                        model: [{ id: "automatik", name: "Automatik" }, { id: "crosstrainer", name: "Crosstrainer" },
                                { id: "laufband", name: "Laufband" }, { id: "cycling", name: "Cycling" }]
                        Choice {
                            objectName: "driver_" + modelData.id
                            width: page.landscape ? implicitWidth : (parent.width - 8) / 2 // four do not fit side by side
                            text: modelData.name
                            selected: page.devices !== null && page.devices.trainerDriver === modelData.id
                            Accessible.role: Accessible.RadioButton
                            onClicked: page.devices.chooseDriver(modelData.id)
                        }
                    }
                }
                Text {
                    objectName: "driverText"
                    width: parent.width
                    text: !page.devices ? ""
                        : (page.devices.driverPreselected
                           ? "Vorausgewählt wie zuletzt bei einem baugleichen Gerät. Tippe die Geräteart an, um sie für dieses Gerät zu speichern."
                           : page.devices.trainerDriver !== "automatik" ? "Für dieses Gerät gespeichert."
                           : page.devices.crossTrainerSeen
                           ? "Der Trainer sendet Crosstrainer-Daten und läuft deshalb als Crosstrainer."
                           : "Mobeatz entscheidet nach dem Namen des Trainers und wechselt zum Crosstrainer, sobald er dessen Daten sendet.")
                          + (page.devices.training ? " Beim Umstellen verbindet sich der Trainer neu, das Training läuft weiter." : "")
                    wrapMode: Text.WordWrap
                    color: Style.dimText
                    font { family: Style.textFont; pixelSize: 15 }
                }
            }
            Item { width: 1; height: page.chosenName !== "" ? 8 : 0 }
            Text {
                objectName: "hint"
                visible: text !== ""
                width: parent.width
                topPadding: 8; bottomPadding: 12
                text: page.hint
                wrapMode: Text.WordWrap
                color: Style.text
                font { family: Style.textFont; pixelSize: 18 }
            }
            FrameButton {
                objectName: "solveButton"
                visible: page.solution !== ""
                text: page.solution
                fill: Style.accent; ink: Style.ink
                onClicked: page.devices.solveProblem()
            }
            Text {
                visible: page.belts && page.chosenName === "" && page.problem === ""
                width: parent.width
                bottomPadding: 12
                text: "Ohne Gurt kommt der Puls vom Trainer, sofern er ihn misst."
                wrapMode: Text.WordWrap
                color: Style.dimText
                font { family: Style.textFont; pixelSize: 15 }
            }
        }

        delegate: Item {
            readonly property bool chosen: model.address === page.chosenAddress
            objectName: "row " + model.address
            width: rows.width
            height: chosen ? 0 : 72
            visible: !chosen
            DeviceRow {
                width: parent.width; height: 64
                name: model.name
                known: !page.belts && page.known[model.address] !== undefined
                detail: (page.belts ? "Pulsgurt" : known ? "Zuletzt am " + page.known[model.address] : "Noch nie verbunden")
                        + (model.sameName ? " · Adresse …" + model.address.slice(-5) : "")
                bars: model.bars
                property bool meant: false
                onDownChanged: rows.touched = down
                onPressed: meant = !justMoved.running
                onClicked: {
                    if (!meant) return
                    if (page.belts) page.devices.chooseBelt(model.address)
                    else page.devices.chooseTrainer(model.address)
                }
                onPressAndHold: if (known) page.forgetAddress = model.address
            }
            Rectangle {
                visible: page.forgetAddress === model.address
                width: parent.width; height: 64; radius: 16
                color: Style.card
                border { width: 2; color: Style.accent }
                MouseArea { anchors.fill: parent }
                Text {
                    objectName: "forgetQuestion"
                    anchors { left: parent.left; leftMargin: 16; right: answers.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
                    text: model.name + " vergessen?"
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    color: Style.text
                    font { family: Style.boldFont; bold: true; pixelSize: 17 }
                }
                Row {
                    id: answers
                    anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
                    spacing: 8
                    FrameButton {
                        objectName: "forgetYes"
                        text: "Ja"
                        onClicked: { page.forgetAddress = ""; page.devices.forgetTrainer(model.address) }
                    }
                    FrameButton {
                        objectName: "forgetNo"
                        text: "Nein"
                        onClicked: page.forgetAddress = ""
                    }
                }
            }
        }
    }
}
