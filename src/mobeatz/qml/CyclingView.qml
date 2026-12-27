import QtQuick 2.15
import "."

// Cycling: five colors for the power in percent of the FTP, a tap on one aims at it. The big field has the color of now.
// The colors are those of the power (Farbzone), only the disc with the pulse and its glow follow the zone of the pulse
LiveView {
    id: view
    objectName: "cyclingView"
    gliding: false
    topColor: "#14161b"
    readonly property color raised: "#262a33"
    // Of the pulse, bright enough for texts on the disc
    readonly property var pulseColors: ["#9fd0cf", "#7cc3a8", "#f3b25e", "#ff8a5c", "#ff7d9c"]
    readonly property var colors: ["#f4f3ee", "#2867dc", "#2bab60", "#f9cb3e", "#d62d2f"] // white to red

    readonly property QtObject cycling: live ? live.cycling : null
    readonly property bool colored: cycling !== null && cycling.ftp > 0
    readonly property int zone: colored ? cycling.zone : 0
    readonly property int targetZone: colored ? cycling.targetZone : 0
    readonly property QtObject suggestion: live ? live.levelSuggestion : null // Stufenvorschlag
    readonly property string suggestionText: suggestion ? suggestion.text : ""
    readonly property QtObject heart: live ? live.metric("heart") : null
    readonly property bool beating: heart !== null && heart.available
    readonly property bool configuring: frame !== null && frame.fieldEditor.active

    // ---- Room: the colors beside the buttons (landscape) or below them, everything else further down
    readonly property real stripX: marginLeft
    readonly property real stripY: landscape ? marginTop : controlsRoom + 10
    readonly property real stripWidth: width - marginLeft - (landscape ? controlsWidth + 12 : marginRight)
    readonly property real stripHeight: landscape ? controlsRoom - marginTop - 4 : 88
    readonly property real bodyTop: stripY + stripHeight + 22
    readonly property real bodyBottom: height - marginBottom
    readonly property real bodyHeight: bodyBottom - bodyTop
    readonly property real gap: 24
    readonly property real innerWidth: width - marginLeft - marginRight
    readonly property real reach: 20 // of the flames around the pulse
    readonly property real pulseColumn: 156 // landscape, at the right
    readonly property real blockWidth: landscape ? (innerWidth - pulseColumn - 2 * gap - reach) * 0.62 : innerWidth
    readonly property real blockHeight: landscape ? bodyHeight : bodyHeight - fieldSize - 20 - discSize - gap - reach - 14
    readonly property real discSize: landscape ? Math.min(pulseColumn, bodyHeight - 72 - 1.5 * reach) : Math.min(200, bodyHeight * 0.28)
    readonly property real fieldSize: landscape ? Math.min(80, bodyHeight / 2 - 32) : bodyHeight > 600 ? 72 : 56
    readonly property real sideX: marginLeft + blockWidth + gap // landscape: the fields beside the block

    Rectangle { anchors.fill: parent; color: view.topColor }

    // ---- The colors
    Row {
        id: strip
        x: view.stripX; y: view.stripY
        width: view.stripWidth; height: view.stripHeight
        visible: view.colored
        spacing: 4
        Repeater {
            model: 5
            Rectangle {
                id: panel
                objectName: "color" + zone
                readonly property int zone: index + 1
                readonly property bool isNow: zone === view.zone
                readonly property bool isTarget: zone === view.targetZone
                readonly property color ink: Style.inkOn(color)
                readonly property int from: view.cycling && view.cycling.ftp > 0 ? view.cycling.from(zone) : 0
                readonly property int to: view.cycling && view.cycling.ftp > 0 && zone < 5 ? view.cycling.from(zone + 1) - 1 : 0
                readonly property string name: view.cycling ? view.cycling.name(zone) : ""
                width: (strip.width - 4 * strip.spacing) / 5
                property real shorter: isNow ? 0 : 12
                Behavior on shorter { enabled: view.animated; NumberAnimation { duration: 200 } }
                height: strip.height - shorter
                radius: 14
                color: view.colors[index]

                Accessible.role: Accessible.Button
                Accessible.name: name + (zone === 1 ? ", bis " + to : zone === 5 ? ", ab " + from : ", " + from + " bis " + to) + " Watt"
                                 + (isNow ? ", hier bist du" : "") + (isTarget ? ", dein Ziel" : "")
                Accessible.onPressAction: view.cycling.choose(zone)

                Rectangle { // the ring of the target
                    anchors { fill: parent; margins: 4 }
                    visible: panel.isTarget
                    radius: 10
                    color: "transparent"
                    border { width: 3; color: panel.ink }
                }
                Column {
                    anchors { left: parent.left; right: parent.right; margins: 8 }
                    y: 8
                    Text {
                        width: parent.width
                        horizontalAlignment: Text.AlignHCenter
                        text: panel.name
                        color: panel.ink
                        fontSizeMode: Text.HorizontalFit
                        minimumPixelSize: 13
                        font { family: Style.numberFont; pixelSize: view.landscape ? 20 : 18 }
                    }
                    Text {
                        objectName: "watts" + panel.zone
                        width: parent.width
                        horizontalAlignment: Text.AlignHCenter
                        text: panel.zone === 1 ? "bis " + panel.to : panel.zone === 5 ? "ab " + panel.from : panel.from + "–" + panel.to
                        color: panel.ink
                        fontSizeMode: Text.HorizontalFit
                        minimumPixelSize: 11
                        font { family: Style.boldFont; bold: true; pixelSize: 14 }
                    }
                }
                Rectangle { // where in the color the target is, on the ring
                    objectName: "targetMark" + panel.zone
                    visible: panel.isTarget
                    width: 12; height: 12; radius: 6
                    x: 10 + (parent.width - 20 - width) * (view.cycling ? view.cycling.targetPlace : 0)
                    y: parent.height - 5.5 - height / 2
                    color: panel.ink
                }
                MouseArea {
                    anchors.fill: parent
                    enabled: !view.configuring
                    onClicked: view.cycling.choose(panel.zone)
                }
            }
        }
    }
    Text { // points at the power of now
        objectName: "pointer"
        visible: view.zone > 0
        text: "▲"
        color: "#ffffff"
        font.pixelSize: 16
        property real spot: view.zone > 0 ? view.zone - 1 + view.cycling.place : 0 // 0 to 5 over all colors
        Behavior on spot { enabled: view.animated; NumberAnimation { duration: 300 } }
        readonly property int passed: Math.min(4, Math.floor(spot)) // colors left of it
        readonly property real panelWidth: (strip.width - 4 * strip.spacing) / 5
        x: strip.x + passed * (panelWidth + strip.spacing) + 8 + (panelWidth - 16) * (spot - passed) - width / 2
        y: strip.y + strip.height
        height: 18
        Accessible.ignored: true
    }

    // ---- Without an FTP there are no colors
    Rectangle {
        objectName: "ftpMissing"
        x: view.stripX; y: view.stripY
        width: view.stripWidth; height: view.stripHeight
        visible: !view.colored
        radius: 14
        color: view.raised
        Text {
            anchors { left: parent.left; right: ftpButton.left; verticalCenter: parent.verticalCenter; leftMargin: 16; rightMargin: 12 }
            text: "Für die Farbzonen fehlt dein FTP."
            color: "#ffffff"
            wrapMode: Text.WordWrap
            font { family: Style.boldFont; bold: true; pixelSize: 17 }
        }
        FrameButton {
            id: ftpButton
            objectName: "ftpButton"
            anchors { right: parent.right; verticalCenter: parent.verticalCenter; rightMargin: 14 }
            text: "FTP eingeben"
            fill: Style.accent; ink: Style.ink
            enabled: !view.configuring
            onClicked: view.frame.ftpClicked()
        }
    }

    // ---- The color of now
    Rectangle {
        id: block
        objectName: "block"
        x: view.marginLeft; y: view.bodyTop
        width: view.blockWidth; height: view.blockHeight
        radius: 24
        color: view.zone > 0 ? view.colors[view.zone - 1] : view.raised
        Behavior on color { enabled: view.animated; ColorAnimation { duration: 400 } }
    }
    readonly property color blockInk: zone > 0 ? Style.inkOn(colors[zone - 1]) : "#ffffff"
    Text {
        id: zoneName
        objectName: "zoneName"
        visible: view.colored
        x: block.x + 20; y: block.y + 12
        width: block.width - 40; height: 40
        verticalAlignment: Text.AlignVCenter
        text: view.zone > 0 ? view.cycling.name(view.zone) : "Keine Watt"
        color: view.blockInk
        font { family: Style.numberFont; pixelSize: 34 }
        Accessible.name: "Farbzone: " + text
    }
    MetricField {
        objectName: "field0"
        host: view; name: "main"; standard: "power"; standardText: view.powerText
        readonly property real room: block.height - 12 - 40 - targetText.height - 12 - labelSize - 14 // name of the color, target, its own name
        x: block.x + 20; y: zoneName.y + zoneName.height + 4 + (room - size) / 2
        width: block.width - 40
        size: Math.min(room, 170)
        labelSize: 18
        ink: view.blockInk
    }
    Text {
        id: targetText
        objectName: "targetText"
        visible: view.colored
        x: block.x + 20; y: block.y + block.height - height - 12
        width: block.width - 40
        height: width < 100 ? 90 : width < 240 ? 44 : 24 // on small phones in several lines
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.WordWrap
        elide: Text.ElideRight
        text: view.targetZone === 0 ? "Tippe eine Farbe an, sie wird dein Ziel."
              : "Ziel " + view.cycling.targetPower + " W, " + view.cycling.name(view.targetZone)
                + (view.targetZone === 1 || view.targetZone === 5 ? "" : [" Mitte", " oben", " unten"][view.cycling.targetPart])
                + (view.suggestionText !== "" && levelField.metricId !== "resistance" ? ", " + view.suggestionText : "")
        color: view.blockInk
        fontSizeMode: Text.Fit
        minimumPixelSize: 12
        font { family: Style.boldFont; bold: true; pixelSize: 18 }
    }

    // ---- Display fields
    MetricField { // time left of the section, without a plan the time of the training
        objectName: "fieldTime"
        host: view; name: "time"; standard: view.timeMetric; standardText: view.timeText
        x: view.landscape ? view.width - view.marginRight - width : view.marginLeft
        y: view.landscape ? view.bodyTop : view.marginTop
        width: view.landscape ? view.pulseColumn : view.width - view.marginLeft - view.controlsWidth - 12
        size: view.landscape ? 36 : 44
        standardLabel: false
        alignment: view.landscape ? Text.AlignHCenter : Text.AlignLeft
    }
    MetricField {
        objectName: "field1"
        host: view; name: "cadence"; standard: "cadence"
        x: view.landscape ? view.sideX : view.marginLeft
        y: view.landscape ? view.bodyTop : block.y + block.height + 14
        width: view.landscape ? view.width - view.marginRight - view.pulseColumn - view.reach - view.gap - x : (view.innerWidth - view.gap) / 2
        size: view.fieldSize
        labelSize: 17
        // The level of the suggestion is for this cadence
        standardText: view.suggestion && view.suggestion.fromMusic ? "UPM, Takt " + Math.round(view.suggestion.cadence) : ""
    }
    MetricField {
        id: levelField
        objectName: "field2"
        host: view; name: "resistance"; standard: "resistance"; standardText: view.suggestionText
        x: view.landscape ? view.sideX : view.width - view.marginRight - width
        y: view.landscape ? view.bodyTop + view.bodyHeight / 2 + 4 : block.y + block.height + 14
        width: view.landscape ? view.width - view.marginRight - view.pulseColumn - view.reach - view.gap - x : (view.innerWidth - view.gap) / 2
        size: view.fieldSize
        labelSize: view.suggestionText !== "" && metricId === "resistance" ? 22 : 17 // to be read while riding
    }

    // ---- The pulse
    HeartBeat {
        id: heartBeat
        objectName: "heartBeat"
        heart: view.beating ? view.heart.value : 0
        active: !view.reducedMotion
    }
    PulseGlow {
        anchors.fill: disc
        reach: view.reach
        live: view.live; beat: heartBeat.beat; still: view.reducedMotion
    }
    Rectangle {
        id: disc
        objectName: "pulse"
        width: view.discSize; height: width; radius: width / 2
        x: view.landscape ? view.width - view.marginRight - (view.pulseColumn + width) / 2 : (view.width - width) / 2
        y: view.bodyBottom - height - view.reach / 2
        color: view.raised
        readonly property color ink: view.beating ? view.pulseColors[Math.max(0, view.live.zone - 1)] : "#c9ccd4"
        HeartShape {
            visible: view.beating
            width: disc.width * 0.16
            anchors.horizontalCenter: parent.horizontalCenter
            y: disc.height * 0.13
            scale: 1 + 0.25 * heartBeat.beat
            color: disc.ink
        }
        Text {
            anchors.centerIn: parent
            width: parent.width * 0.8
            horizontalAlignment: Text.AlignHCenter
            text: view.heart ? view.heart.text : "–"
            color: "#ffffff"
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: 20
            font { family: Style.numberFont; pixelSize: disc.width * 0.34 }
            Accessible.name: "Puls: " + text
        }
        Text {
            objectName: "heartZone"
            anchors.horizontalCenter: parent.horizontalCenter
            y: disc.height * 0.7
            text: view.beating ? "Pulszone " + view.live.zone : "kein Puls"
            color: disc.ink
            font { family: Style.boldFont; bold: true; pixelSize: Math.max(12, disc.width * 0.1) }
        }
    }
}
