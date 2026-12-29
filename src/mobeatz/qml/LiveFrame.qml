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
    property QtObject forecast: null // PulseForecast, when the pulse can be held here
    property bool storageFull: false // the training cannot be recorded completely
    property bool templates: false // earlier trainings can be chosen to run along
    property int simulatedLevel: -1 // at the knob of the simulated bike, -1 without one
    signal simulatedLevelTurned(int change)
    property string firstView // id of the view to begin with instead of the last one
    signal pauseClicked()
    signal templateClicked()
    signal comparisonClicked()
    signal devicesClicked()
    signal pageRequested(string source) // a page of the menu, over the training
    signal musicBeatClicked()
    signal timeClicked() // a field with the time of the training
    signal ftpClicked() // it is missing, or chosen in "Mehr"
    signal viewChosen(var view) // of views

    // The back button of Android closes a page over the view, see MobeatzShell.goBack()
    readonly property bool canGoBack: evaluationPage.active || moreOpen
    function goBack() {
        evaluationPage.active = false
        moreOpen = false
    }
    function show(id) {
        var place = views.map(function (view) { return view.id }).indexOf(id)
        if (place >= 0) pages.currentIndex = place
    }
    function showLast() { show(stored.last_view) }
    property bool moreOpen: false // the menu "Mehr"
    readonly property bool gains: evaluation !== null && evaluation.gains.length > 0 // old factors of QZ change the values

    property var views: ViewOrder.shown // in the order of wiping
    readonly property var current: views[pages.currentIndex] || null
    readonly property string currentView: current ? current.id : ""
    readonly property color topColor: pages.currentItem && pages.currentItem.view ? pages.currentItem.view.topColor : Style.ground
    readonly property alias timeWindow: stored.time_window // seconds, 0 for the whole training

    readonly property bool landscape: width > height
    readonly property real controlsWidth: controls.width + Math.max(16, insetRight + 4)
    readonly property real upperControlsWidth: buttons.width + Math.max(16, insetRight + 4) // of the buttons without the badge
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
        // One row for each view. Only the last one comes and goes while the frame is there (cyclingGuest of the shell), the
        // others stay in their place then. With the plain number all would begin again with the first
        model: ListModel { id: rows }
        function fill() {
            while (rows.count < frame.views.length) rows.append({ place: rows.count })
            while (rows.count > frame.views.length) rows.remove(rows.count - 1)
        }
        Connections {
            target: frame
            function onViewsChanged() { if (pages.ready) pages.fill() }
        }
        property bool ready: false
        onCurrentIndexChanged: {
            if (!ready) return
            var view = frame.views[currentIndex]
            if (!view) return
            if (view.design !== "cycling" || !frame.live || !frame.live.cycling.bike) // else the next elliptical would begin with it
                stored.last_view = view.id
            frame.viewChosen(view)
        }
        Component.onCompleted: {
            fill()
            var ids = frame.views.map(function (view) { return view.id })
            var first = ids.indexOf(frame.firstView) >= 0 ? frame.firstView : stored.last_view
            for (var i = 0; i < ids.length; i++) {
                if (ids[i] === first) {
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
                if (wanted && frame.views[index]) loader.setSource(frame.views[index].source, { frame: frame, viewId: frame.views[index].id })
                else loader.source = ""
            }
            readonly property alias view: loader.item
            readonly property bool extended: frame.views[index] !== undefined && fieldEditor.extended(frame.views[index].id, frame.landscape)
            Loader {
                id: loader
                width: parent.width
                height: parent.height - (page.extended ? extraFields.height : 0)
            }
            Loader {
                id: extraFields
                z: -1 // the shade of the poster goes over it
                active: page.extended && page.wanted
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                sourceComponent: ExtraFields {
                    view: loader.item
                    landscape: frame.landscape
                    insetBottom: frame.insetBottom
                }
            }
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

    // Only what a training needs all the time, everything else is under "Mehr"
    Item {
        id: controls
        objectName: "controls"
        visible: !fieldEditor.active
        anchors { right: parent.right; rightMargin: Math.max(16, frame.insetRight + 4) }
        y: Math.max(8, frame.insetTop)
        width: Math.max(buttons.width, badge.widest)
        height: badge.y + badge.height // also without the badge: nothing in a view moves when it appears

        Row {
            id: buttons
            anchors.right: parent.right
            spacing: 8
            FrameButton { // the next section of the plan
                id: skipButton
                objectName: "skipButton"
                visible: frame.live !== null && frame.live.plan.started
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
            FrameButton {
                objectName: "pauseButton"
                Accessible.name: "Pause"
                onClicked: frame.pauseClicked()
                Rectangle { x: 2; width: 5; height: 18; radius: 1 }
                Rectangle { x: 11; width: 5; height: 18; radius: 1 }
            }
            FrameButton {
                objectName: "moreButton"
                text: "Mehr"
                onClicked: frame.moreOpen = true
            }
        }
        // No real training, no values from it, or changed ones
        Rectangle {
            id: badge
            objectName: "badge"
            readonly property real widest: 150
            readonly property QtObject heart: frame.live ? frame.live.metric("heart") : null
            readonly property string text: !frame.live ? "" : !frame.live.connected ? "Keine Verbindung"
                                                      : frame.storageFull ? "Speicher voll"
                                                      : frame.live.simulated ? "Simuliert"
                                                      : frame.gains ? "QZ-Faktoren aktiv" // the views show themselves that the pulse is missing
                                                      : heart.offered && !heart.available ? "Kein Puls" : ""
            visible: text !== ""
            anchors.right: parent.right
            y: buttons.height + 8
            width: Math.min(badgeText.implicitWidth + 20, widest); height: 30; radius: 15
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
        anchors.fill: parent
        active: frame.moreOpen
        sourceComponent: MoreMenu {
            timeAxis: frame.current !== null && frame.current.timeAxis !== false
            timeWindow: frame.timeWindow
            templates: frame.templates
            musicBeat: frame.live !== null && frame.live.musicBeat.offered
            bike: frame.live !== null && frame.live.cycling.bike
            templateChosen: frame.live !== null && frame.live.templateTraining.active
            evaluation: frame.evaluation !== null
            gains: frame.gains
            forecastPlace: frame.forecast ? frame.forecast.place : ""
            onForecastPlaceChosen: { frame.forecast.place = place; frame.moreOpen = false }
            simulatedLevel: frame.simulatedLevel
            onSimulatedLevelTurned: frame.simulatedLevelTurned(change)
            insetLeft: frame.insetLeft; insetRight: frame.insetRight
            insetTop: frame.insetTop; insetBottom: frame.insetBottom
            onCloseRequested: frame.moreOpen = false
            onTimeWindowChosen: { stored.time_window = seconds; frame.moreOpen = false }
            onTemplateRequested: { frame.templateClicked(); frame.moreOpen = false }
            onComparisonRequested: { frame.comparisonClicked(); frame.moreOpen = false }
            onEvaluationRequested: { evaluationPage.active = true; frame.moreOpen = false }
            onDevicesRequested: { frame.devicesClicked(); frame.moreOpen = false }
            onPageRequested: { frame.pageRequested(source); frame.moreOpen = false }
            onFieldsRequested: { frame.moreOpen = false; fieldEditor.show(pages.currentItem.view, null) }
            onFtpRequested: { frame.ftpClicked(); frame.moreOpen = false }
            onMusicBeatRequested: { frame.musicBeatClicked(); frame.moreOpen = false }
        }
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
