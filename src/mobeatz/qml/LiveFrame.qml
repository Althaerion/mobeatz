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

    property var views: ViewOrder.shown // in the order of wiping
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
        width: frame.landscape ? buttons.width : buttons.width + (badge.visible ? badge.width + 8 : 0)
        height: frame.landscape && badge.visible ? badge.y + badge.height : buttons.height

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
