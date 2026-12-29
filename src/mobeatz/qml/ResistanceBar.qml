import QtQuick 2.15
import "."

// The Widerstandsleiste beside every view: who sets the resistance, the level with minus and plus, the target of a
// regulation, what happens in one sentence, and one button. The shell gives the views less room for it, so it covers
// nothing. A regulation that only says the level shows the wanted one instead of minus and plus. In a long Verbindungslücke it is there for every trainer, then with the sentence and the button alone
Rectangle {
    id: bar
    objectName: "resistanceBar"
    property QtObject control: null // ResistanceBar of the app
    property bool wide: true // left of the view, else below it
    property real insetLeft: 0
    property real insetTop: 0
    property real insetRight: 0
    property real insetBottom: 0
    property QtObject forecast: null // PulseForecast, takes the place of the sentence while it is there
    property string gap // what happens in a long Verbindungslücke, then the button leads to the devices
    signal settingsRequested()
    signal devicesRequested()

    readonly property bool offered: control !== null && control.offered // there is a level to set
    readonly property bool regulation: control !== null && control.unit !== ""
    // Below the view on a narrow phone: the level goes below the modes, beside the target, and the sentence below both
    readonly property bool forecasting: offered && forecast !== null && forecast.active && gap === ""
    readonly property bool charted: forecasting && forecast.place === "bar"
    readonly property bool strip: forecasting && forecast.place === "strip" // beside the view, see MobeatzShell
    readonly property bool narrow: !wide && offered && button.x - modes.x - modes.width < level.width + 6

    width: wide ? 164 + insetLeft : parent.width
    // On a small phone the views need all the room: the chart gets less, and the sentence has one line beside the strip
    readonly property bool small: !wide && parent.height < 700
    height: wide ? parent.height : (narrow ? 164 : 112) + (charted && !small ? 20 : strip && small && narrow ? -24 : 0) + insetBottom
    color: Style.ground

    component Stepper: Item {
        id: stepper
        property string value
        property string unit
        property string label // for the screen reader
        property bool canLess: true
        property bool canMore: true
        property bool repeats: false // while it is held
        signal stepped(int direction)
        width: 140
        height: 48
        FrameButton {
            objectName: stepper.objectName + "Less"
            text: "−"
            Accessible.name: stepper.label + " verringern, jetzt " + stepper.value
            enabled: stepper.canLess
            opacity: enabled ? 1 : 0.4
            fill: Style.card; ink: Style.text
            autoRepeat: stepper.repeats
            onClicked: stepper.stepped(-1)
        }
        Column {
            anchors { left: parent.left; right: parent.right; margins: 48; verticalCenter: parent.verticalCenter }
            Text {
                objectName: stepper.objectName + "Value"
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: stepper.value
                color: Style.text
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: 14
                height: 26
                verticalAlignment: Text.AlignVCenter
                font { family: Style.numberFont; pixelSize: 20 }
            }
            Text { // the round buttons leave more room here
                anchors.horizontalCenter: parent.horizontalCenter
                text: stepper.unit
                color: Style.dimText
                font { family: Style.textFont; pixelSize: 12 }
            }
        }
        FrameButton {
            objectName: stepper.objectName + "More"
            anchors.right: parent.right
            text: "+"
            Accessible.name: stepper.label + " erhöhen, jetzt " + stepper.value
            enabled: stepper.canMore
            opacity: enabled ? 1 : 0.4
            fill: Style.card; ink: Style.text
            autoRepeat: stepper.repeats
            onClicked: stepper.stepped(1)
        }
    }

    MouseArea { // also while a regulation is active
        anchors.fill: parent
        onClicked: bar.settingsRequested()
    }

    Row {
        id: modes
        visible: bar.offered
        x: bar.insetLeft + 12
        y: bar.wide ? Math.max(12, bar.insetTop) : 6
        width: bar.wide ? 140 : Math.min(168, 56 * repeater.count)
        height: 48
        Repeater {
            id: repeater
            model: bar.control ? bar.control.modes : []
            Choice {
                objectName: "resistanceMode_" + modelData.id
                width: modes.width / repeater.count
                text: bar.wide && repeater.count === 1 && bar.control.mode === "plan" ? "Vorgabe" : modelData.name
                Accessible.name: "Widerstand: " + modelData.name
                selected: bar.control.mode === modelData.id || (bar.control.mode === "plan" && repeater.count === 1)
                onClicked: bar.control.choose(modelData.id)
            }
        }
    }
    Stepper {
        id: level
        objectName: "resistanceLevel"
        visible: bar.offered && !guide.visible
        x: bar.wide || bar.narrow ? modes.x : (modes.x + modes.width + button.x - width) / 2
        y: bar.wide ? modes.y + modes.height + 10 : bar.narrow ? 58 : 6
        value: bar.control && bar.control.level > 0 ? bar.control.level : "–"
        unit: "Stufe"
        label: "Stufe"
        canLess: bar.control !== null && bar.control.canLower
        canMore: bar.control !== null && bar.control.canRaise
        onStepped: bar.control.step(direction)
    }
    Item {
        id: guide
        objectName: "resistanceGuide"
        visible: bar.offered && bar.control.guiding && bar.gap === ""
        x: level.x; y: level.y
        width: level.width; height: level.height
        Accessible.role: Accessible.StaticText
        Accessible.name: bar.control ? "Zielstufe " + bar.control.wanted + ", " + bar.control.missing : ""
        Text {
            id: wantedLevel
            objectName: "resistanceWanted"
            anchors { left: parent.left; right: wantedTexts.left; rightMargin: 8 }
            height: parent.height
            horizontalAlignment: Text.AlignRight
            verticalAlignment: Text.AlignVCenter
            text: bar.control ? bar.control.wanted : ""
            color: bar.control && bar.control.lowering ? Style.accent : Style.text
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: 24
            font { family: Style.numberFont; pixelSize: 46 }
        }
        Column {
            id: wantedTexts
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            width: 76
            Text {
                text: "Zielstufe"
                color: Style.dimText
                font { family: Style.textFont; pixelSize: 12 }
            }
            Text {
                objectName: "resistanceMissing"
                width: parent.width
                text: bar.control ? bar.control.missing : ""
                color: wantedLevel.color
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: 14
                font { family: Style.boldFont; bold: true; pixelSize: 19 }
            }
        }
    }
    Stepper {
        id: target
        objectName: "resistanceTarget"
        visible: bar.offered && bar.regulation && bar.gap === ""
        x: bar.wide ? modes.x : bar.width - bar.insetRight - 12 - width
        y: bar.wide ? level.y + level.height + 10 : bar.charted && !bar.narrow ? 70 : 58
        value: bar.control ? bar.control.target : ""
        unit: bar.control ? "Ziel " + bar.control.unit : ""
        label: "Ziel"
        repeats: true
        onStepped: bar.control.changeTarget(direction)
    }
    Text {
        id: status
        objectName: "resistanceStatus"
        x: modes.x
        y: !bar.offered ? modes.y : bar.narrow ? 110 : !bar.wide ? 58
                        : (target.visible ? target.y + target.height : level.y + level.height) + 10
        width: bar.wide ? 140 : (!bar.offered ? button.x - 12 : target.visible && !bar.narrow ? target.x - 12
                                                              : bar.width - bar.insetRight - 12) - x
        // With the chart only what that does not show, above it
        visible: !bar.charted || bar.forecast.notable || bar.control.warning
        height: bar.charted ? (bar.wide ? 32 : 18) : bar.strip && bar.small && bar.narrow ? 24 : bar.wide ? button.y - 8 - y : bar.offered ? 48 : 100
        verticalAlignment: bar.wide || !bar.offered ? Text.AlignTop : Text.AlignVCenter
        text: bar.gap !== "" ? "Keine Verbindung. " + bar.gap : bar.control ? bar.control.status : ""
        color: bar.control && bar.control.warning ? Style.accent : Style.text
        wrapMode: Text.WordWrap
        elide: Text.ElideRight
        fontSizeMode: Text.Fit
        minimumPixelSize: 12
        font { family: Style.textFont; pixelSize: 16 }
    }
    Loader {
        id: chart
        objectName: "resistanceForecast"
        active: bar.charted
        visible: active
        x: status.x
        y: status.y + (status.visible ? status.height + 2 : 0)
        width: status.width
        height: (bar.wide ? Math.min(button.y - 8, status.y + 130) : status.y + (bar.small ? 50 : 70)) - y
        sourceComponent: ForecastChart {
            forecast: bar.forecast
            split: bar.wide ? 0.45 : 0.5
            hinting: !(bar.small && status.visible)
        }
    }
    FrameButton {
        id: button
        objectName: "resistanceButton"
        x: bar.wide ? modes.x : bar.width - bar.insetRight - width - 12
        y: bar.wide ? bar.height - Math.max(12, bar.insetBottom) - height : 6
        width: bar.wide ? 140 : 88
        height: 48
        text: bar.gap !== "" ? "Geräte" : bar.control ? bar.control.action : ""
        Accessible.name: bar.gap !== "" ? "Gerät wählen" : bar.regulation || text === "Weiter" ? text : "Höchststufe einstellen, jetzt " + text
        enabled: bar.gap !== "" || (bar.control !== null && bar.control.canAct)
        opacity: enabled ? 1 : 0.4
        readonly property bool strong: text === "Weiter" || text === "Stopp" || bar.gap !== ""
        fill: strong ? Style.accent : Style.card
        ink: strong ? Style.ink : Style.text
        onClicked: bar.gap !== "" ? bar.devicesRequested() : !bar.control.act() ? bar.settingsRequested() : undefined
    }
}
