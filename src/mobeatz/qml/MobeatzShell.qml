import QtQuick 2.15
import "."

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
    readonly property QtObject pulseControl: live ? live.pulseControl : null
    property bool pulseControlOpen: false // its page
    property bool ended: false
    property bool menuOpen: false // asked for while the connection is broken
    property bool firstStart: false // the wizard was not there yet
    property var openPages: []      // files, the last one is shown
    onFirstStartChanged: if (firstStart) openPage("WizardPage.qml")
    onRunningChanged: if (running) {
        ended = false
        menuOpen = false
        // The choice in the wizard is not lost because somebody pedals
        openPages = openPages.indexOf("WizardPage.qml") >= 0 ? ["WizardPage.qml"] : []
        trainingsLayer.closePages()
    }

    // The menu is not kept below its pages
    function openPage(source) {
        openPages = openPages.filter(function (page) { return page !== "MainMenu.qml" })
        if (source === "TrainingsPage.qml")
            trainingsLayer.listOpen = true // with its own pages over the list
        else
            openPages = openPages.concat(source)
    }
    function closePage() {
        if (openPages[openPages.length - 1] === "WizardPage.qml" && app.functions.firstStart)
            app.functions.skip()
        openPages = openPages.slice(0, -1)
    }
    readonly property bool canGoBack: classic || menuOpen || openPages.length > 0 || pageInFrame || pulseControlPage.active || trainingsLayer.canGoBack
    readonly property bool pageInFrame: frameLoader.item !== null && frameLoader.item.canGoBack
    // The back button of Android: false when there is nothing to close
    function goBack() {
        if (classic)
            classic = false
        else if (pulseControlPage.active)
            pulseControlOpen = false
        else if (trainingsLayer.canGoBack)
            trainingsLayer.goBack()
        else if (openPages.length > 0) {
            if (!pageLoader.item || typeof pageLoader.item.goBack !== "function" || !pageLoader.item.goBack())
                closePage()
        } else if (pageInFrame)
            frameLoader.item.goBack()
        else if (menuOpen)
            menuOpen = false
        else
            return false
        return true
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
            anchors { fill: parent; leftMargin: pulseBar.roomLeft; bottomMargin: pulseBar.roomBottom }
            active: shell.training && !shell.classic && shell.openPages.indexOf("ViewsPage.qml") < 0 // comes back with the new order
            sourceComponent: LiveFrame {
                live: shell.live
                evaluation: shell.app.evaluation
                reducedMotion: shell.app.reducedMotion
                insetLeft: pulseBar.roomLeft > 0 ? 0 : shell.insetLeft; insetRight: shell.insetRight
                insetTop: shell.insetTop; insetBottom: pulseBar.roomBottom > 0 ? 0 : shell.insetBottom
                onPauseClicked: shell.running ? shell.startPauseRequested() : shell.menuOpen = true
            }
        }

        PulseControlBar {
            id: pulseBar
            anchors { left: parent.left; bottom: parent.bottom }
            control: shell.pulseControl
            visible: frameLoader.active && control !== null && control.offered
            wide: parent.width > parent.height
            readonly property real roomLeft: visible && wide ? width : 0
            readonly property real roomBottom: visible && !wide ? height : 0
            insetLeft: shell.insetLeft; insetRight: shell.insetRight
            insetTop: shell.insetTop; insetBottom: shell.insetBottom
            onSettingsRequested: shell.pulseControlOpen = true
        }

        // Before the training, in a pause and without a trainer
        Rectangle {
            anchors.fill: parent
            visible: !shell.running && (shell.connected || !shell.training || shell.menuOpen)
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
                        text: !shell.connected ? (shell.training ? "Verbindung unterbrochen" : "Kein Trainer verbunden") : shell.ended ? "Training beendet"
                              : shell.live.seconds > 0 ? "Pause" : "Bereit"
                        color: Style.text
                        wrapMode: Text.WordWrap
                        font { family: Style.numberFont; pixelSize: 26 }
                    }
                    Text {
                        objectName: "cardText"
                        width: parent.width
                        text: !shell.connected ? "Die Suche läuft. Schalte den Trainer ein und tritt kurz an."
                              : (shell.live.simulated ? "Simulierter Trainer" : "Trainer verbunden")
                                + (shell.live.plan.active ? "\nVorgabe: " + shell.live.plan.name : "")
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
                        onClicked: shell.startPauseRequested()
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
                        visible: !shell.training || (shell.connected && shell.live.simulated && (shell.ended || shell.live.seconds === 0))
                        text: shell.connected ? "Simulation beenden" : "Training simulieren"
                        onClicked: shell.connected ? shell.endSimulation() : shell.app.startSimulation()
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
    }

    FrameButton {
        objectName: "menuButton"
        visible: !shell.classic && !shell.running && (shell.connected || !shell.training || shell.menuOpen)
        anchors { left: parent.left; bottom: parent.bottom; leftMargin: shell.insetLeft + 12; bottomMargin: shell.insetBottom + 12 }
        text: "Menü"
        onClicked: shell.openPage("MainMenu.qml")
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
        trainings: shell.app ? shell.app.trainings : null
        asksForEntries: {
            shell.app && shell.app.functions.list // again when it changes
            return shell.app !== null && shell.app.functions.isMenuVisible("history")
        }
        running: shell.running
        insetLeft: shell.insetLeft; insetRight: shell.insetRight
        insetTop: shell.insetTop; insetBottom: shell.insetBottom
    }

    Loader {
        id: pulseControlPage
        anchors.fill: parent
        active: shell.pulseControlOpen && pulseBar.visible
        onActiveChanged: if (!active) shell.pulseControlOpen = false
        sourceComponent: PulseControlPage {
            control: shell.pulseControl
            insetLeft: shell.insetLeft; insetRight: shell.insetRight
            insetTop: shell.insetTop; insetBottom: shell.insetBottom
            onCloseRequested: shell.pulseControlOpen = false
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
