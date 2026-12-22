import QtQuick 2.15
import QtQuick.Shapes 1.15
import Qt.labs.settings 1.0
import "."

// Shows one of the views and lets the finger wipe to the next. The buttons above them are the same everywhere
Item {
    id: frame
    property QtObject live
    property QtObject evaluation: null // EvaluationState, without it there is no button for it
    property bool reducedMotion: false
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0
    property bool storageFull: false // the training cannot be recorded completely
    property bool templates: false // earlier trainings can be chosen to run along
    signal pauseClicked()
    signal templateClicked()
    signal devicesClicked()
    signal timeClicked() // a field with the time of the training

    // The back button of Android closes a page over the view, see MobeatzShell.goBack()
    readonly property bool canGoBack: evaluationPage.active
    function goBack() { evaluationPage.active = false }

    property var views: ViewOrder.shown // in the order of wiping
    readonly property string currentView: pages.currentIndex >= 0 ? views[pages.currentIndex].id : ""
    readonly property color topColor: pages.currentItem && pages.currentItem.view ? pages.currentItem.view.topColor : Style.ground
    readonly property alias timeWindow: stored.time_window // seconds, 0 for the whole training

    readonly property bool landscape: width > height
    readonly property real controlsWidth: controls.width + Math.max(16, insetRight + 4)
    readonly property real upperControlsWidth: buttons.width + Math.max(16, insetRight + 4) // of the first row alone
    readonly property real controlsHeight: controls.y + controls.height

    Settings {
        id: stored
        category: "mobeatz"
        property string last_view: "landscape"
        property int time_window: 300
    }

    // Configuration of the display fields
    readonly property alias fieldEditor: fieldEditor
    Rectangle { anchors.fill: parent; color: Style.ground } // around the view while it is smaller

    ListView {
        id: pages
        objectName: "pages"
        anchors.fill: parent
        transform: [
            Scale { xScale: fieldEditor.viewScale; yScale: xScale },
            Translate { x: fieldEditor.viewX; y: fieldEditor.viewY }
        ]
        orientation: ListView.Horizontal
        snapMode: ListView.SnapOneItem
        highlightRangeMode: ListView.StrictlyEnforceRange
        highlightMoveDuration: frame.reducedMotion ? 0 : 250
        boundsBehavior: Flickable.StopAtBounds
        interactive: count > 1 && !fieldEditor.active && !finger.fromEdge
        model: frame.views.length
        property bool ready: false
        onCurrentIndexChanged: if (ready) stored.last_view = frame.views[currentIndex].id
        Component.onCompleted: {
            for (var i = 0; i < frame.views.length; i++) {
                if (frame.views[i].id === stored.last_view) {
                    currentIndex = i
                    positionViewAtIndex(i, ListView.Beginning)
                }
            }
            ready = true
        }
        delegate: Item {
            id: page
            width: pages.width; height: pages.height
            clip: true
            // Only the visible view exists, while wiping its neighbors too
            readonly property bool wanted: ListView.isCurrentItem || (pages.moving && Math.abs(index - pages.currentIndex) < 2)
            onWantedChanged: load()
            Component.onCompleted: load()
            function load() {
                if (wanted) loader.setSource(frame.views[index].source, { frame: frame, viewId: frame.views[index].id })
                else loader.source = ""
            }
            readonly property alias view: loader.item
            Loader { id: loader; anchors.fill: parent }
        }
    }

    // Along the left and right edge the back gesture of Android begins (30 dp wide). A finger from there wipes nothing
    Item { // above the views, otherwise they take the finger before the handler sees it
        anchors.fill: parent
        PointHandler {
            id: finger
            readonly property bool fromEdge: active && (point.pressPosition.x < 32 || point.pressPosition.x > frame.width - 32)
        }
    }

    Item {
        id: controls
        objectName: "controls"
        visible: !fieldEditor.active
        anchors { right: parent.right; rightMargin: Math.max(16, frame.insetRight + 4) }
        y: Math.max(8, frame.insetTop)
        // Of the buttons that are not always there, each with a gap
        readonly property real more: (evaluationButton.visible ? evaluationButton.width + 8 : 0) + (skipButton.visible ? skipButton.width + 8 : 0)
                                     + (templateButton.visible ? templateButton.width + 8 : 0)
        width: frame.landscape ? Math.max(buttons.width, more - 8) : buttons.width + more
        height: badgeEnd + (devicesButton.visible ? devicesButton.height + 8 : 0)
        readonly property real badgeEnd: badge.visible ? badge.y + badge.height : below - 8
        // Landscape: the button is under the others, beside them it would come too close to the middle of the view
        readonly property real below: buttons.height + 8 + (frame.landscape && more > 0 ? skipButton.height + 8 : 0)

        Row {
            id: buttons
            anchors.right: parent.right
            spacing: 8
            FrameButton {
                objectName: "timeWindowButton"
                readonly property var choices: [60, 300, 900, 0]
                width: 84
                visible: frame.views[pages.currentIndex] !== undefined && frame.views[pages.currentIndex].timeAxis !== false
                text: frame.timeWindow > 0 ? frame.timeWindow / 60 + " min" : "Alles"
                Accessible.name: "Zeitachse: " + text
                onClicked: stored.time_window = choices[(choices.indexOf(frame.timeWindow) + 1) % choices.length]
            }
            FrameButton {
                objectName: "pauseButton"
                Accessible.name: "Pause"
                onClicked: frame.pauseClicked()
                Rectangle { x: 2; width: 5; height: 18; radius: 1 }
                Rectangle { x: 11; width: 5; height: 18; radius: 1 }
            }
        }
        // Trainer and source of the pulse, always visible. The badge says it for the simulator
        FrameButton {
            id: devicesButton
            objectName: "devicesButton"
            visible: frame.live !== null && !frame.live.simulated && (frame.live.connected || frame.live.trainerName !== "")
            anchors.right: parent.right
            y: controls.badgeEnd + 8
            width: 140; height: 48
            readonly property string trainer: frame.live && frame.live.trainerName !== "" ? frame.live.trainerName : "Trainer"
            readonly property string pulse: frame.live && frame.live.pulseSource !== "" ? "Puls: " + frame.live.pulseSource : "Kein Puls"
            Accessible.name: "Geräte: " + trainer + ", " + pulse
            onClicked: frame.devicesClicked()
            Column {
                anchors.centerIn: parent
                Repeater {
                    model: [devicesButton.trainer, devicesButton.pulse]
                    Text {
                        objectName: index === 0 ? "trainerName" : "pulseSource"
                        width: devicesButton.width - 24
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        text: modelData
                        color: devicesButton.ink
                        font { family: Style.boldFont; bold: true; pixelSize: 14 }
                    }
                }
            }
        }
        FrameButton { // compare the values with the trainer: not equal
            id: evaluationButton
            objectName: "evaluationButton"
            readonly property bool warning: frame.evaluation !== null && frame.evaluation.gains.length > 0
            visible: frame.evaluation !== null
            x: frame.landscape ? controls.width - width : 0
            y: frame.landscape ? buttons.height + 8 : 0
            Accessible.name: "Werte prüfen" + (warning ? ", alte QZ-Faktoren aktiv" : "")
            fill: warning ? Style.accent : "#73000000"
            ink: warning ? Style.ink : "#ffffff"
            onClicked: evaluationPage.active = true
            Rectangle { y: 4; width: 18; height: 3; radius: 1; color: evaluationButton.ink }
            Rectangle { y: 11; width: 18; height: 3; radius: 1; color: evaluationButton.ink }
            Rectangle { x: 7.5; y: -1; width: 3; height: 20; radius: 1; rotation: 30; color: evaluationButton.ink }
        }
        FrameButton { // the next section of the plan
            id: skipButton
            objectName: "skipButton"
            visible: frame.live !== null && frame.live.plan.started
            x: frame.landscape ? controls.width - width - (evaluationButton.visible ? evaluationButton.width + 8 : 0)
                               : evaluationButton.visible ? evaluationButton.width + 8 : 0
            y: frame.landscape ? buttons.height + 8 : 0
            Accessible.name: "Abschnitt überspringen"
            onClicked: frame.live.plan.skip()
            Shape {
                width: 18; height: 18
                ShapePath {
                    fillColor: skipButton.ink
                    strokeWidth: -1
                    PathSvg { path: "M0 0 L12 9 L0 18 Z M14 0 H18 V18 H14 Z" }
                }
            }
        }
        FrameButton { // another training runs along
            id: templateButton
            objectName: "templateButton"
            readonly property bool chosen: frame.live !== null && frame.live.templateTraining.active
            readonly property real others: (evaluationButton.visible ? evaluationButton.width + 8 : 0) + (skipButton.visible ? skipButton.width + 8 : 0)
            visible: frame.templates
            x: frame.landscape ? controls.width - width - others : others
            y: frame.landscape ? buttons.height + 8 : 0
            Accessible.name: chosen ? "Vorlage ändern: " + frame.live.templateTraining.title : "Vorlage wählen"
            fill: chosen ? "#fffbe9" : "#73000000"
            ink: chosen ? Style.ink : "#ffffff"
            onClicked: frame.templateClicked()
            Shape { // a line and a dashed one beside it
                width: 18; height: 18
                ShapePath {
                    strokeColor: templateButton.ink; strokeWidth: 2.5
                    fillColor: "transparent"
                    PathSvg { path: "M0 16 L6 8 L11 11 L18 3" }
                }
                ShapePath {
                    strokeColor: templateButton.ink; strokeWidth: 2
                    fillColor: "transparent"
                    strokeStyle: ShapePath.DashLine; dashPattern: [1.5, 1.2]
                    PathSvg { path: "M0 9 L6 1 L11 4 L16 -2" }
                }
            }
        }
        // No real training, no values from it, or changed ones
        Rectangle {
            id: badge
            objectName: "badge"
            readonly property string text: !frame.live ? "" : !frame.live.connected ? "Keine Verbindung"
                                                      : frame.storageFull ? "Speicher voll"
                                                      : frame.live.simulated ? "Simuliert"
                                                      : evaluationButton.warning ? "QZ-Faktoren aktiv" : ""
            visible: text !== ""
            anchors.right: parent.right
            y: controls.below
            width: Math.min(badgeText.implicitWidth + 20, 170); height: 30; radius: 15
            color: "#fff6ea"
            Text {
                id: badgeText
                anchors.centerIn: parent
                width: parent.width - 14
                horizontalAlignment: Text.AlignHCenter
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: 9
                text: badge.text
                color: Style.ink
                font { family: Style.boldFont; bold: true; pixelSize: 15 }
            }
        }
    }

    FieldEditor {
        id: fieldEditor
        anchors.fill: parent
        frame: frame
    }

    Loader {
        id: evaluationPage
        anchors.fill: parent
        active: false
        sourceComponent: EvaluationPage {
            live: frame.live
            evaluation: frame.evaluation
            insetLeft: frame.insetLeft; insetRight: frame.insetRight
            insetTop: frame.insetTop; insetBottom: frame.insetBottom
            onClosed: evaluationPage.active = false
        }
    }
}
