import QtQuick 2.15
import "."
import "trainingtext.js" as Texts

// Start page of Mobeatz, lies over the home page of QZ (main.qml). That page stays loaded, because homeform is
// connected to its signals: start, pause and stop go there. The user can switch to it and back
Item {
    id: shell
    property QtObject app // MobeatzApp
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0
    signal startPauseRequested()
    signal stopRequested()
    signal settingRequested(string key) // a setting of QZ, on its page

    property bool classic: false // the home page of QZ is shown
    readonly property QtObject live: app ? app.live : null
    readonly property bool connected: live !== null && live.connected
    readonly property bool running: live !== null && live.running
    // Trained or about to: the view is shown, also when the connection breaks in between
    readonly property bool training: connected || (live !== null && live.seconds > 0 && !ended)
    readonly property bool inTraining: running || (live !== null && live.seconds > 0 && !ended) // or in a pause of it
    readonly property QtObject pulseControl: live ? live.pulseControl : null
    property bool pulseControlOpen: false // its page
    readonly property QtObject powerControl: live ? live.powerControl : null
    property bool powerControlOpen: false
    property bool resistanceOpen: false // the page of the bar beside the views
    property bool targetTimeOpen: false // the choice of the Zielzeit
    property bool ftpOpen: false // the question for the FTP

    // The view Cycling comes once by itself when a bike connects, the first one of several. Whoever wipes away from it
    // keeps the other view, also after a lost connection. Hidden it stays away. Removed it comes, too, and stands behind
    // the others as long as this bike is there, but not on the list of the user
    readonly property bool onBike: connected && live.cycling.bike
    property bool cyclingOffered: false
    property bool cyclingGuest: false // the user has removed it
    property string cyclingView // id of the one that is shown, for the next frame
    readonly property var views: cyclingGuest && !ViewOrder.has("cycling") ? ViewOrder.shown.concat(ViewOrder.view("cycling")) : ViewOrder.shown
    function offerCycling() {
        if (!training || (connected && !live.cycling.bike)) {
            cyclingOffered = false
            cyclingView = ""
            if (cyclingGuest && frameLoader.item) frameLoader.item.showLast()
            cyclingGuest = false
        } else if (onBike && !cyclingOffered) {
            cyclingOffered = true
            cyclingGuest = !ViewOrder.has("cycling")
            cyclingView = cyclingGuest ? "cycling" : ViewOrder.firstShown("cycling")
            if (frameLoader.item) frameLoader.item.show(cyclingView)
        }
    }
    onOnBikeChanged: offerCycling()
    onTrainingChanged: offerCycling()

    property bool ended: false
    property int finishedAt: -1 // the second in which the training was stored while the trainer still ran, see below
    property bool menuOpen: false // asked for while the connection is broken
    property bool devicesOpen: false // asked for during a training
    readonly property bool choosing: !classic && (devicesOpen || !training)
    onConnectedChanged: if (connected) devicesOpen = false
    property bool firstStart: false // the wizard was not there yet
    property var openPages: []      // files, the last one is shown
    onFirstStartChanged: if (firstStart) openPage("WizardPage.qml")
    readonly property bool voiceReplaced: app !== null && app.functions.voiceReplaced
    onVoiceReplacedChanged: if (voiceReplaced) openPage("AnnouncementsPage.qml") // tells it
    onRunningChanged: if (running) {
        ended = false
        finishedAt = -1
        menuOpen = false
        devicesOpen = false
        reminderOpen = false
        // The choice in the wizard is not lost because somebody pedals
        openPages = openPages.indexOf("WizardPage.qml") >= 0 ? ["WizardPage.qml"] : []
        trainingsLayer.closePages()
    } else if (finishedAt >= 0) {
        if (live.seconds >= finishedAt && live.seconds <= finishedAt + 5) ended = true
        finishedAt = -1
    }
    // The end without the button here: on the page of QZ, by the trainer or after a program. homeform stores first and
    // pauses then. A training that goes on after it was stored is not over, and neither is the next one
    function trainingStored() {
        if (running) finishedAt = live.seconds
        else ended = true
    }
    Connections {
        target: shell.app ? shell.app.trainings : null
        function onFinished() { shell.trainingStored() }
        function onExtended() { shell.trainingStored() }
    }
    Connections {
        target: shell.live
        function onSecondsChanged() { if (shell.live.seconds === 0) shell.ended = false } // another trainer
    }

    // The question for the weight, only when the app is opened and nothing else is open or running
    property bool reminderOpen: false
    property bool reminderWaits: false // for Health Connect, which may have a new weight
    function appOpened() {
        reminderWaits = true
        app.bodySync.sync()
    }
    function remind() {
        if (visible && !canGoBack && !running && (live === null || live.seconds === 0 || ended) && app.body.reminderDue())
            reminderOpen = true
    }
    Connections {
        target: shell.app
        function onReturned() { shell.appOpened() }
    }
    Connections {
        target: shell.app ? shell.app.bodySync : null
        function onChecked() {
            if (shell.reminderWaits)
                shell.remind()
            shell.reminderWaits = false
        }
        function onAdopted() {
            if (!shell.app.body.reminderDue())
                shell.reminderOpen = false
        }
    }
    // Weight and height stay as they are during a training, and while a page has a copy of them
    Binding {
        target: shell.app ? shell.app.bodySync : null
        property: "held"
        value: !shell.visible || shell.inTraining || shell.openPages.indexOf("HeartZonesPage.qml") >= 0
               || shell.openPages.indexOf("WizardPage.qml") >= 0
    }

    // The menu is not kept below its pages
    function openPage(source) {
        openPages = openPages.filter(function (page) { return page !== "MainMenu.qml" })
        if (source === "TrainingsPage.qml")
            trainingsLayer.listOpen = true // with its own pages over the list
        else if (source === "DevicesPage.qml")
            devicesOpen = training // else it is the start page
        else
            openPages = openPages.concat(source)
    }
    function closePage() {
        if (openPages[openPages.length - 1] === "WizardPage.qml") {
            app.body.postponeReminder() // it was asked for there
            if (app.functions.firstStart)
                app.functions.skip()
        }
        if (openPages[openPages.length - 1] === "AnnouncementsPage.qml" && voiceReplaced)
            app.functions.voiceReplacementSeen()
        openPages = openPages.slice(0, -1)
    }
    readonly property bool canGoBack: classic || resumeQuestion.active || reminderOpen || targetTimeCard.active || ftpCard.active || menuOpen || (devicesOpen && training) || openPages.length > 0 || pageInFrame || pulseControlPage.active || powerControlPage.active || resistancePage.active || trainingsLayer.canGoBack
    // A bright view reaches below the status bar, everything else is dark there
    readonly property bool brightTop: running && !resumeQuestion.active && !devicesOpen && openPages.length === 0 && !pageInFrame && !pulseControlPage.active && !powerControlPage.active && !resistancePage.active && !targetTimeCard.active && !ftpCard.active
                                      && !trainingsLayer.canGoBack && frameLoader.item !== null && Style.luminance(frameLoader.item.topColor) > 0.18
    readonly property bool pageInFrame: frameLoader.item !== null && frameLoader.item.canGoBack
    // The back button of Android: false when there is nothing to close
    function goBack() {
        if (classic)
            classic = false
        else if (resumeQuestion.active)
            resumeAsked = resumeFailed = false // the one that comes by itself needs an answer
        else if (reminderOpen) {
            app.body.postponeReminder()
            reminderOpen = false
        } else if (targetTimeCard.active)
            targetTimeOpen = false
        else if (ftpCard.active)
            ftpOpen = false
        else if (pulseControlPage.active)
            pulseControlOpen = false
        else if (powerControlPage.active)
            powerControlOpen = false
        else if (resistancePage.active)
            resistanceOpen = false
        else if (trainingsLayer.canGoBack)
            trainingsLayer.goBack()
        else if (openPages.length > 0) {
            if (!pageLoader.item || typeof pageLoader.item.goBack !== "function" || !pageLoader.item.goBack())
                closePage()
        } else if (devicesOpen && training)
            devicesOpen = false
        else if (pageInFrame)
            frameLoader.item.goBack()
        else if (menuOpen)
            menuOpen = false
        else
            return false
        return true
    }

    // The plan and the template are the same earlier training
    readonly property bool replaying: app !== null && app.replay.id !== "" && live.plan.active
    // An earlier training can run along as long as there is a history
    readonly property bool templates: {
        app && app.functions.list // again when it changes
        return app !== null && app.trainings !== null && app.functions.isMenuVisible("history")
    }
    Binding {
        target: shell.app ? shell.app.devices : null
        property: "open"
        value: shell.choosing && shell.visible && Qt.application.state === Qt.ApplicationActive
    }

    // Another driver then takes over the training
    Binding {
        target: shell.app ? shell.app.devices : null
        property: "training"
        value: shell.inTraining
    }

    // Fortsetzen: the button for the start asks first when the last training can go on
    readonly property QtObject resume: app ? app.resume : null
    property bool resumeAsked: false
    property bool resumeFailed: false
    function startOrContinue() {
        if (live.seconds > 0 && !ended || resume.offer.id === undefined) startPauseRequested()
        else resumeAsked = true
    }
    function answerResume(goOn) {
        var button = resumeAsked
        if (goOn && !resume.resume()) {
            resumeFailed = true
            return
        }
        resumeAsked = resumeFailed = false
        if (goOn) return
        resume.decline()
        if (button) startPauseRequested()
    }
    Connections {
        target: shell.resume
        function onResumed() {
            shell.ended = false
            shell.menuOpen = false
            shell.devicesOpen = false
        }
    }

    function endSimulation() {
        ended = false
        app.stopSimulation()
    }

    Item {
        anchors.fill: parent
        visible: !shell.classic

        Rectangle { anchors.fill: parent; color: Style.ground }
        MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: wheel.accepted = true } // nothing reaches the page below

        Loader {
            id: frameLoader
            anchors { fill: parent; leftMargin: resistanceBar.roomLeft; bottomMargin: resistanceBar.roomBottom + forecastStrip.room }
            active: shell.training && !shell.classic && shell.openPages.indexOf("ViewsPage.qml") < 0 // comes back with the new order
            sourceComponent: LiveFrame {
                live: shell.live
                evaluation: shell.app.evaluation
                reducedMotion: shell.app.reducedMotion
                storageFull: shell.app.storageFull
                simulatedLevel: shell.app.simulatedLevel
                onSimulatedLevelTurned: shell.app.turnSimulatedLevel(change)
                insetLeft: resistanceBar.roomLeft > 0 ? 0 : shell.insetLeft; insetRight: shell.insetRight
                insetTop: shell.insetTop; insetBottom: resistanceBar.roomBottom + forecastStrip.room > 0 ? 0 : shell.insetBottom
                forecast: resistanceBar.offered && shell.pulseControl.offered ? shell.app.pulseForecast : null
                views: shell.views
                firstView: shell.cyclingView
                onViewChosen: shell.cyclingView = shell.onBike && view.design === "cycling" ? view.id : ""
                onDevicesClicked: shell.devicesOpen = true
                onFtpClicked: shell.ftpOpen = true
                onPageRequested: shell.openPage(source)
                onMusicBeatClicked: shell.openPage("MusicBeatPage.qml")
                onTimeClicked: if (shell.live.targetTime.offered) shell.targetTimeOpen = true
                templates: shell.templates
                onTemplateClicked: trainingsLayer.openTemplates()
                onComparisonClicked: trainingsLayer.comparisonOpen = true
                onPauseClicked: shell.running ? shell.startPauseRequested() : shell.menuOpen = true
            }
        }

        ResistanceBar {
            id: resistanceBar
            anchors { left: parent.left; bottom: parent.bottom }
            control: shell.app ? shell.app.resistanceBar : null
            forecast: shell.app ? shell.app.pulseForecast : null
            visible: frameLoader.active && (offered || gap !== "")
            wide: parent.width > parent.height
            readonly property real roomLeft: visible && wide ? width : 0
            readonly property real roomBottom: visible && !wide ? height : 0
            insetLeft: shell.insetLeft; insetRight: shell.insetRight
            insetTop: shell.insetTop; insetBottom: shell.insetBottom
            // Another trainer after half a minute without one. The search looks once a second only, the view knows
            // earlier that the trainer is back
            gap: !shell.app || !shell.app.devices.lostLong || shell.connected ? ""
                 : shell.live.paused ? "Das Training ist angehalten. Es geht weiter, sobald der Trainer wieder da ist und du trittst."
                                     : "Mobeatz sucht weiter, die Zeit läuft."
            onDevicesRequested: shell.devicesOpen = true
            onSettingsRequested: control.mode === "pulse" ? shell.pulseControlOpen = true
                                 : control.mode === "power" ? shell.powerControlOpen = true : shell.resistanceOpen = true
        }
        Rectangle { // the Pulsvorhersage between the view and the bar, or below the view beside it
            id: forecastStrip
            objectName: "forecastStrip"
            readonly property QtObject forecast: shell.app ? shell.app.pulseForecast : null
            readonly property real room: visible ? height : 0
            visible: resistanceBar.visible && resistanceBar.strip
            anchors { left: parent.left; leftMargin: resistanceBar.roomLeft; right: parent.right; bottom: parent.bottom; bottomMargin: resistanceBar.roomBottom }
            // On a small phone the view needs the room
            height: resistanceBar.wide ? (parent.height < 400 ? 48 : 72) + shell.insetBottom : resistanceBar.small ? 48 : 84
            color: Style.ground
            Loader {
                active: forecastStrip.visible
                anchors { fill: parent; topMargin: 4; leftMargin: 12; rightMargin: 12 + shell.insetRight
                          bottomMargin: 4 + (resistanceBar.wide ? shell.insetBottom : 0) }
                sourceComponent: ForecastChart { forecast: forecastStrip.forecast }
            }
        }

        // Before the training, in a pause and in a break of the connection
        Rectangle {
            anchors.fill: parent
            visible: !shell.running && (shell.connected || (shell.training && shell.menuOpen))
            color: shell.training ? "#99100a12" : "transparent"
            MouseArea { anchors.fill: parent; onClicked: shell.menuOpen = false }

            Rectangle {
                objectName: "card"
                anchors.centerIn: parent
                width: Math.min(parent.width - 32, 400)
                height: column.height + 48
                radius: 24
                color: Style.card
                Column {
                    id: column
                    x: 24; y: 24
                    width: parent.width - 48
                    spacing: 12
                    Text {
                        objectName: "cardTitle"
                        width: parent.width
                        text: !shell.connected ? "Verbindung unterbrochen" : shell.ended ? "Training beendet"
                              : shell.live.seconds > 0 ? "Pause" : "Bereit"
                        color: Style.text
                        wrapMode: Text.WordWrap
                        font { family: Style.numberFont; pixelSize: 26 }
                    }
                    Text {
                        objectName: "cardDevices"
                        width: parent.width
                        text: shell.live === null ? "" : (!shell.connected ? "Mobeatz verbindet sich wieder mit " + (shell.live.trainerName || "dem Trainer") + "."
                              : (shell.live.simulated ? "Simulierter Trainer"
                                 : (shell.live.trainerName || "Trainer") + " · " + (shell.live.pulseSource ? "Puls: " + shell.live.pulseSource : "Kein Puls"))
                                + (shell.live.plan.active ? "\n" + (shell.replaying ? "" : "Vorgabe: ") + shell.live.plan.name : ""))
                              + (shell.live.templateTraining.active && !(shell.replaying && shell.connected) ? "\nVorlage: " + shell.live.templateTraining.title : "")
                              + (shell.live.targetTime.minutes > 0 ? "\nZielzeit: " + shell.live.targetTime.minutes + " min" : "")
                        color: Style.dimText
                        wrapMode: Text.WordWrap
                        font { family: Style.textFont; pixelSize: 17 }
                    }
                    FrameButton {
                        objectName: "startButton"
                        width: parent.width
                        visible: shell.connected
                        text: shell.live && shell.live.seconds > 0 && !shell.ended ? "Weiter" : "Training starten"
                        fill: Style.accent; ink: Style.ink
                        onClicked: shell.startOrContinue()
                    }
                    FrameButton {
                        objectName: "stopButton"
                        width: parent.width
                        visible: shell.live !== null && shell.live.seconds > 0 && !shell.ended
                        text: "Training beenden"
                        onClicked: { shell.ended = true; shell.menuOpen = false; shell.stopRequested() }
                    }
                    FrameButton {
                        objectName: "simulationButton"
                        width: parent.width
                        visible: shell.connected && shell.live.simulated && (shell.ended || shell.live.seconds === 0)
                        text: "Simulation beenden"
                        onClicked: shell.endSimulation()
                    }
                    FrameButton {
                        objectName: "cardDevicesButton"
                        width: parent.width
                        text: "Trainer und Pulsgurt"
                        onClicked: shell.devicesOpen = true
                    }
                    FrameButton {
                        objectName: "classicButton"
                        width: parent.width
                        text: "QZ-Oberfläche öffnen"
                        fill: "transparent"
                        onClicked: shell.classic = true
                    }
                }
            }
        }

        Loader {
            objectName: "devicesLoader"
            anchors.fill: parent
            active: shell.choosing && shell.app !== null
            sourceComponent: DevicesPage {
                objectName: "devicesPage"
                devices: shell.app.devices
                connected: shell.connected
                simulated: shell.connected && shell.live.simulated
                canClose: shell.training
                notice: shell.resume !== null && shell.resume.waiting ? "Dein Training geht weiter, sobald der Trainer verbunden ist." : ""
                beltsOffered: {
                    shell.app.functions.list // again when it changes
                    return shell.app.functions.isMetricVisible("heart")
                }
                insetLeft: shell.insetLeft; insetRight: shell.insetRight
                insetTop: shell.insetTop; insetBottom: shell.insetBottom
                onCloseRequested: shell.devicesOpen = false
                onSimulationRequested: shell.app.startSimulation()
                onBikeSimulationRequested: shell.app.startSimulation(true)
                onClassicRequested: shell.classic = true
                onMenuRequested: shell.openPage("MainMenu.qml")
            }
        }
    }

    FrameButton {
        id: menuButton
        objectName: "menuButton"
        visible: !shell.classic && !shell.choosing && !shell.running && (shell.connected || shell.menuOpen) // the page of the devices has its own
        anchors { left: parent.left; bottom: parent.bottom; leftMargin: (resistanceBar.roomLeft > 0 ? resistanceBar.roomLeft : shell.insetLeft) + 12
                  bottomMargin: (resistanceBar.roomBottom > 0 ? resistanceBar.roomBottom : shell.insetBottom) + 12 }
        text: "Menü"
        onClicked: shell.openPage("MainMenu.qml")
    }
    FrameButton {
        id: chooseTemplateButton
        objectName: "chooseTemplateButton"
        visible: menuButton.visible && shell.templates
        anchors { left: menuButton.right; bottom: menuButton.bottom; leftMargin: 8 }
        text: "Vorlage"
        onClicked: trainingsLayer.openTemplates()
    }
    FrameButton { // landscape: above the others, beside them is the card
        objectName: "targetTimeButton"
        readonly property bool above: shell.width > shell.height
        visible: menuButton.visible && shell.live.targetTime.offered
        x: above ? menuButton.x : chooseTemplateButton.visible ? chooseTemplateButton.x + chooseTemplateButton.width + 8 : menuButton.x + menuButton.width + 8
        y: menuButton.y - (above ? height + 8 : 0)
        text: "Zielzeit"
        onClicked: shell.targetTimeOpen = true
    }

    Loader {
        id: pageLoader
        anchors.fill: parent
        visible: !shell.classic
        readonly property string page: shell.openPages.length > 0 ? shell.openPages[shell.openPages.length - 1] : ""
        onPageChanged: page === "" ? source = "" : setSource(page, { app: shell.app })
        onLoaded: {
            item.insetLeft = Qt.binding(function () { return shell.insetLeft })
            item.insetRight = Qt.binding(function () { return shell.insetRight })
            item.insetTop = Qt.binding(function () { return shell.insetTop })
            item.insetBottom = Qt.binding(function () { return shell.insetBottom })
        }
    }
    Connections {
        target: pageLoader.item
        ignoreUnknownSignals: true
        function onCloseRequested() { shell.closePage() }
        function onPageRequested(source) { shell.openPage(source) }
        function onSettingRequested(key) { shell.settingRequested(key) }
    }

    TrainingsLayer {
        id: trainingsLayer
        anchors.fill: parent
        visible: !shell.classic
        app: shell.app
        trainings: shell.app ? shell.app.trainings : null
        health: {
            shell.app && shell.app.functions.list
            return shell.app !== null && shell.app.functions.isMenuVisible("healthConnect") ? shell.app.health : null
        }
        asksForEntries: {
            shell.app && shell.app.functions.list // again when it changes
            return shell.app !== null && shell.app.functions.isMenuVisible("history")
        }
        running: shell.running
        begun: shell.live !== null && shell.live.seconds > 0 && !shell.ended
        insetLeft: shell.insetLeft; insetRight: shell.insetRight
        insetTop: shell.insetTop; insetBottom: shell.insetBottom
    }

    Loader {
        id: resumeQuestion
        objectName: "resumeQuestion"
        anchors.fill: parent
        active: !shell.classic && shell.resume !== null && shell.resume.offer.id !== undefined && (shell.resume.asking || shell.resumeAsked)
        onActiveChanged: if (!active) shell.resumeAsked = shell.resumeFailed = false
        sourceComponent: Question {
            readonly property var training: shell.resume.offer
            title: shell.resumeFailed ? "Fortsetzen geht nicht" : "Training fortsetzen?"
            text: shell.resumeFailed ? "Die Trainingsdatei lässt sich nicht weiterführen. Das Training bleibt gespeichert, wie es ist."
                  : Texts.offer(training)
                    + "\n\nFortgesetzt bleibt es ein Training, die Zeit dazwischen zählt als Pause. Die App stellt den Widerstand erst wieder, wenn du es einschaltest."
            answers: shell.resumeFailed ? ["Neues Training"] : ["Fortsetzen", "Neues Training"]
            cancelText: shell.resumeAsked ? "Zurück" : ""
            onAnswered: shell.answerResume(!shell.resumeFailed && index === 0)
            onCanceled: shell.resumeAsked = shell.resumeFailed = false
        }
    }

    Loader {
        id: pulseControlPage
        anchors.fill: parent
        readonly property bool possible: resistanceBar.visible && shell.pulseControl.offered
        onPossibleChanged: if (!possible) shell.pulseControlOpen = false
        active: shell.pulseControlOpen && possible
        sourceComponent: PulseControlPage {
            app: shell.app
            control: shell.pulseControl
            resistance: shell.app.resistance
            insetLeft: shell.insetLeft; insetRight: shell.insetRight
            insetTop: shell.insetTop; insetBottom: shell.insetBottom
            onCloseRequested: shell.pulseControlOpen = false
        }
    }

    Loader {
        id: powerControlPage
        anchors.fill: parent
        readonly property bool possible: resistanceBar.visible && shell.powerControl.offered
        onPossibleChanged: if (!possible) shell.powerControlOpen = false
        active: shell.powerControlOpen && possible
        sourceComponent: PowerControlPage {
            app: shell.app
            control: shell.powerControl
            resistance: shell.app.resistance
            insetLeft: shell.insetLeft; insetRight: shell.insetRight
            insetTop: shell.insetTop; insetBottom: shell.insetBottom
            onCloseRequested: shell.powerControlOpen = false
        }
    }

    Loader {
        id: resistancePage
        anchors.fill: parent
        readonly property bool possible: resistanceBar.visible
        onPossibleChanged: if (!possible) shell.resistanceOpen = false
        active: shell.resistanceOpen && possible
        sourceComponent: ResistancePage {
            resistance: shell.app.resistance
            insetLeft: shell.insetLeft; insetRight: shell.insetRight
            insetTop: shell.insetTop; insetBottom: shell.insetBottom
            onCloseRequested: shell.resistanceOpen = false
        }
    }

    Loader {
        id: targetTimeCard
        anchors.fill: parent
        readonly property bool possible: shell.training && !shell.classic && shell.live.targetTime.offered
        onPossibleChanged: if (!possible) shell.targetTimeOpen = false
        active: shell.targetTimeOpen && possible
        sourceComponent: TargetTimeCard {
            target: shell.live.targetTime
            insetLeft: shell.insetLeft; insetRight: shell.insetRight
            insetTop: shell.insetTop; insetBottom: shell.insetBottom
            onCloseRequested: shell.targetTimeOpen = false
        }
    }

    Loader {
        id: ftpCard
        anchors.fill: parent
        readonly property bool possible: shell.training && !shell.classic
        onPossibleChanged: if (!possible) shell.ftpOpen = false
        active: shell.ftpOpen && possible
        sourceComponent: FtpCard {
            body: shell.app.body
            suggestion: shell.app.ftpSuggestion
            transfer: shell.app.ftpTransfer
            insetLeft: shell.insetLeft; insetRight: shell.insetRight
            insetTop: shell.insetTop; insetBottom: shell.insetBottom
            onCloseRequested: shell.ftpOpen = false
        }
    }

    Loader {
        anchors.fill: parent
        active: shell.reminderOpen
        sourceComponent: WeightReminder {
            app: shell.app
            insetLeft: shell.insetLeft; insetRight: shell.insetRight
            insetTop: shell.insetTop; insetBottom: shell.insetBottom
            onCloseRequested: shell.reminderOpen = false
        }
    }

    FrameButton {
        objectName: "backButton"
        visible: shell.classic
        anchors { right: parent.right; bottom: parent.bottom; rightMargin: shell.insetRight + 12; bottomMargin: shell.insetBottom + 12 }
        text: "Mobeatz"
        fill: Style.accent; ink: Style.ink
        onClicked: shell.classic = false
    }
}
