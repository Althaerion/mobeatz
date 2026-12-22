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

    property bool classic: false // the home page of QZ is shown
    readonly property QtObject live: app ? app.live : null
    readonly property bool connected: live !== null && live.connected
    readonly property bool running: live !== null && live.running
    // Trained or about to: the view is shown, also when the connection breaks in between
    readonly property bool training: connected || (live !== null && live.seconds > 0 && !ended)
    property bool ended: false
    property bool menuOpen: false // asked for while the connection is broken
    property bool zonesOpen: false // the page of the heart rate zones
    property bool healthOpen: false // the page of Health Connect
    property bool viewsOpen: false // the page for order and visibility of the views
    onRunningChanged: if (running) { ended = false; menuOpen = false; zonesOpen = false; healthOpen = false; viewsOpen = false; trainingsLayer.closePages() }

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
            anchors.fill: parent
            active: shell.training && !shell.classic && !shell.viewsOpen // comes back with the new order
            sourceComponent: LiveFrame {
                live: shell.live
                evaluation: shell.app.evaluation
                reducedMotion: shell.app.reducedMotion
                insetLeft: shell.insetLeft; insetRight: shell.insetRight
                insetTop: shell.insetTop; insetBottom: shell.insetBottom
                onPauseClicked: shell.running ? shell.startPauseRequested() : shell.menuOpen = true
            }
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
                        width: parent.width
                        text: !shell.connected ? "Die Suche läuft. Schalte den Trainer ein und tritt kurz an."
                              : shell.live.simulated ? "Simulierter Trainer" : "Trainer verbunden"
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

            Row {
                anchors { left: parent.left; bottom: parent.bottom; leftMargin: shell.insetLeft + 12; bottomMargin: shell.insetBottom + 12 }
                spacing: 8
                FrameButton {
                    objectName: "zonesButton"
                    text: "Pulszonen"
                    onClicked: shell.zonesOpen = true
                }
                FrameButton {
                    objectName: "trainingsButton"
                    visible: trainingsLayer.trainings !== null
                    text: "Trainings"
                    onClicked: trainingsLayer.listOpen = true
                }
                FrameButton {
                    objectName: "healthButton"
                    visible: shell.app !== null && shell.app.health !== null
                    text: "Health Connect"
                    onClicked: shell.healthOpen = true
                }
            }
            FrameButton {
                objectName: "viewsButton"
                anchors { left: parent.left; bottom: parent.bottom; leftMargin: shell.insetLeft + 12; bottomMargin: shell.insetBottom + 68 }
                text: "Ansichten"
                onClicked: shell.viewsOpen = true
            }
        }

        Loader {
            anchors.fill: parent
            active: shell.zonesOpen
            sourceComponent: HeartZonesPage {
                zones: shell.app.zones
                insetLeft: shell.insetLeft; insetRight: shell.insetRight
                insetTop: shell.insetTop; insetBottom: shell.insetBottom
                onCloseRequested: shell.zonesOpen = false
            }
        }
        Loader {
            anchors.fill: parent
            active: shell.viewsOpen
            sourceComponent: ViewsPage {
                insetLeft: shell.insetLeft; insetRight: shell.insetRight
                insetTop: shell.insetTop; insetBottom: shell.insetBottom
                onCloseRequested: shell.viewsOpen = false
            }
        }

        Loader {
            anchors.fill: parent
            active: shell.healthOpen
            sourceComponent: HealthConnectPage {
                app: shell.app
                insetLeft: shell.insetLeft; insetRight: shell.insetRight
                insetTop: shell.insetTop; insetBottom: shell.insetBottom
                onCloseRequested: shell.healthOpen = false
            }
        }

        TrainingsLayer {
            id: trainingsLayer
            anchors.fill: parent
            trainings: shell.app ? shell.app.trainings : null
            health: shell.app ? shell.app.health : null
            running: shell.running
            insetLeft: shell.insetLeft; insetRight: shell.insetRight
            insetTop: shell.insetTop; insetBottom: shell.insetBottom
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
