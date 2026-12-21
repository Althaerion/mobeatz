import QtQuick 2.15
import Qt.labs.settings 1.0
import "."

// Shows one of the views and lets the finger wipe to the next. The buttons above them are the same everywhere
Item {
    id: frame
    property QtObject live
    property bool reducedMotion: false
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0
    signal pauseClicked()
    signal devicesClicked()

    // All views in the order of wiping. id: fixed name for stored settings, never change it
    property var views: [
        { id: "landscape", name: "Landschaft", source: "LandscapeView.qml" }
    ]
    readonly property string currentView: pages.currentIndex >= 0 ? views[pages.currentIndex].id : ""
    readonly property alias timeWindow: stored.time_window // seconds, 0 for the whole training

    readonly property bool landscape: width > height
    readonly property real controlsWidth: controls.width + Math.max(16, insetRight + 4)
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
        interactive: count > 1 && !fieldEditor.active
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
            Loader { id: loader; anchors.fill: parent }
        }
    }

    Item {
        id: controls
        objectName: "controls"
        visible: !fieldEditor.active
        anchors { right: parent.right; rightMargin: Math.max(16, frame.insetRight + 4) }
        y: Math.max(8, frame.insetTop)
        width: frame.landscape ? buttons.width : buttons.width + (badge.visible ? badge.width + 8 : 0)
        readonly property real badgeEnd: frame.landscape && badge.visible ? badge.y + badge.height : buttons.height
        height: badgeEnd + (devicesButton.visible ? 8 + devicesButton.height : 0)

        Row {
            id: buttons
            anchors.right: parent.right
            spacing: 8
            FrameButton {
                objectName: "timeWindowButton"
                readonly property var choices: [60, 300, 900, 0]
                width: 84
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
            width: buttons.width; height: 48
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
        // No real training, or no values from it
        Rectangle {
            id: badge
            objectName: "badge"
            readonly property string text: !frame.live ? "" : !frame.live.connected ? "Keine Verbindung"
                                                      : frame.live.simulated ? "Simuliert" : ""
            visible: text !== ""
            anchors.right: frame.landscape ? parent.right : buttons.left
            anchors.rightMargin: frame.landscape ? 0 : 8
            y: frame.landscape ? buttons.height + 8 : (buttons.height - height) / 2
            width: Math.min(badgeText.implicitWidth + 20, frame.landscape ? 170 : 112); height: 30; radius: 15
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
}
