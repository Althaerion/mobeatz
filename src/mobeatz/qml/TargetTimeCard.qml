import QtQuick 2.15
import "."

// Choice of the duration of a training without a plan (Zielzeit), over the start page or the view. One tap chooses
Rectangle {
    id: card
    objectName: "targetTimeCard"
    property QtObject target // LiveState.targetTime
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0
    signal closeRequested()

    readonly property bool landscape: width > height
    readonly property bool chosen: target !== null && target.minutes > 0
    readonly property int least: target ? Math.floor(target.elapsed / 60) + 1 : 1

    function choose(minutes) {
        if (target.choose(minutes))
            closeRequested()
    }
    function accept() {
        Qt.inputMethod.commit() // what is still being typed
        choose(Number(other.text))
        errorText.visible = true // still here: it was refused
    }
    Component.onDestruction: Qt.inputMethod.hide()

    color: "#99100a12"
    MouseArea { anchors.fill: parent; hoverEnabled: true; onClicked: card.closeRequested(); onWheel: wheel.accepted = true } // nothing reaches the page below

    Item {
        anchors {
            fill: parent
            leftMargin: card.insetLeft + 16; rightMargin: card.insetRight + 16
            topMargin: card.insetTop + 8; bottomMargin: card.insetBottom + 8
        }
        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width, card.landscape ? 620 : 460)
            height: Math.min(column.height + 40, parent.height)
            radius: 24
            color: Style.ground
            MouseArea { anchors.fill: parent }
            Flickable {
                anchors { fill: parent; topMargin: 20; bottomMargin: 20 }
                contentHeight: column.height
                boundsBehavior: Flickable.StopAtBounds
                clip: true
                Column {
                    id: column
                    x: 24
                    width: parent.width - 48
                    spacing: 10
                    Text {
                        width: parent.width
                        text: "Zielzeit"
                        color: Style.text
                        font { family: Style.numberFont; pixelSize: 24 }
                    }
                    Text {
                        width: parent.width
                        text: "Pausen zählen nicht mit, danach läuft das Training weiter."
                              + (card.target && card.target.elapsed > 0 ? "" : " Im Training tippst du dafür auf die Zeit.")
                        color: Style.dimText
                        wrapMode: Text.WordWrap
                        font { family: Style.textFont; pixelSize: 16 }
                    }
                    FrameButton {
                        objectName: "targetTimeLast"
                        width: parent.width
                        visible: card.target !== null && card.target.suggestion >= card.least && card.target.suggestion !== card.target.minutes
                        text: card.target ? card.target.suggestion + " min wie zuletzt" : ""
                        fill: Style.accent; ink: Style.ink
                        onClicked: card.choose(card.target.suggestion)
                    }
                    Grid {
                        id: choices
                        width: parent.width
                        columns: card.landscape ? 6 : 3
                        spacing: 8
                        Repeater {
                            model: [15, 20, 30, 45, 60, 90]
                            Choice {
                                objectName: "targetTime" + modelData
                                width: (choices.width - (choices.columns - 1) * choices.spacing) / choices.columns
                                text: modelData + " min"
                                enabled: modelData >= card.least
                                opacity: enabled ? 1 : 0.45
                                selected: card.target !== null && card.target.minutes === modelData
                                onClicked: card.choose(modelData)
                            }
                        }
                    }
                    Item {
                        width: parent.width
                        height: other.height
                        NumberField {
                            id: other
                            objectName: "targetTimeOther"
                            width: parent.width - acceptButton.width - 8
                            label: "Andere Dauer"
                            hint: "in Minuten"
                            onAccepted: card.accept()
                            onTextChanged: errorText.visible = false
                        }
                        FrameButton {
                            id: acceptButton
                            objectName: "targetTimeAccept"
                            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                            width: 64
                            text: "OK"
                            Accessible.name: "Andere Dauer übernehmen"
                            fill: Style.card
                            onClicked: card.accept()
                        }
                    }
                    Text {
                        id: errorText
                        objectName: "targetTimeError"
                        width: parent.width
                        visible: false
                        text: "Bitte gib " + card.least + " bis 600 Minuten ein."
                        color: "#ff9a8a"
                        wrapMode: Text.WordWrap
                        font { family: Style.boldFont; bold: true; pixelSize: 15 }
                        Accessible.role: Accessible.AlertMessage
                        Accessible.name: text
                    }
                    Row {
                        width: parent.width
                        spacing: 8
                        FrameButton {
                            objectName: "targetTimeRemove"
                            width: (parent.width - 8) / 2
                            visible: card.chosen
                            text: "Entfernen"
                            Accessible.name: "Zielzeit entfernen"
                            fill: Style.card
                            onClicked: { card.target.remove(); card.closeRequested() }
                        }
                        FrameButton {
                            objectName: "targetTimeClose"
                            width: card.chosen ? (parent.width - 8) / 2 : parent.width
                            text: "Schließen"
                            fill: "transparent"
                            onClicked: card.closeRequested()
                        }
                    }
                }
            }
        }
    }
}
