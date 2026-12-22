import QtQuick 2.15
import "."

// Asks for the weight when it is missing or was not checked for a long time, over the start page
Rectangle {
    id: reminder
    objectName: "weightReminder"
    property QtObject app // MobeatzApp
    property QtObject body: app ? app.body : null // BodyData
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0
    signal closeRequested()

    readonly property bool missing: body !== null && body.weight === ""
    function answer() {
        Qt.inputMethod.commit() // what is still being typed
        errorText.text = body.answerReminder(field.text)
        if (errorText.text === "") {
            Qt.inputMethod.hide()
            closeRequested()
        }
    }

    color: "#c0100a12"
    MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: wheel.accepted = true } // nothing reaches the page below

    Item {
        anchors {
            fill: parent
            leftMargin: reminder.insetLeft + 16; rightMargin: reminder.insetRight + 16
            topMargin: reminder.insetTop + 8; bottomMargin: reminder.insetBottom + 8
        }
        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width, 460)
            height: Math.min(column.height + 40, parent.height)
            radius: 24
            color: Style.card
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
                        objectName: "reminderTitle"
                        width: parent.width
                        text: reminder.missing ? "Dein Gewicht fehlt" : "Stimmt dein Gewicht noch?"
                        color: Style.text
                        wrapMode: Text.WordWrap
                        font { family: Style.numberFont; pixelSize: 24 }
                    }
                    Text {
                        width: parent.width
                        text: (reminder.missing ? "Bis du es einträgst, rechnet Mobeatz deine Kalorien mit 75 kg." : "Mobeatz rechnet damit deine Kalorien.")
                              + " Wie oft die App fragt, stellst du unter „Pulszonen“ ein."
                        color: Style.dimText
                        wrapMode: Text.WordWrap
                        font { family: Style.textFont; pixelSize: 16 }
                    }
                    Rectangle {
                        width: parent.width
                        height: field.height + 16
                        radius: 16
                        color: Style.ground
                        NumberField {
                            id: field
                            objectName: "reminderField"
                            x: 16; y: 8
                            width: parent.width - 24
                            label: "Gewicht"
                            hint: "in kg"
                            decimal: true
                            text: reminder.body ? reminder.body.weight : ""
                            onAccepted: reminder.answer()
                        }
                    }
                    Text {
                        id: errorText
                        objectName: "reminderError"
                        width: parent.width
                        visible: text !== ""
                        color: "#ff9a8a"
                        wrapMode: Text.WordWrap
                        font { family: Style.boldFont; bold: true; pixelSize: 15 }
                        Accessible.role: Accessible.AlertMessage
                        Accessible.name: text
                    }
                    FrameButton {
                        objectName: "reminderAnswer"
                        width: parent.width
                        text: !reminder.missing && field.text === reminder.body.weight ? "Stimmt noch" : "Übernehmen"
                        fill: Style.accent; ink: Style.ink
                        onClicked: reminder.answer()
                    }
                    FrameButton {
                        objectName: "reminderLater"
                        width: parent.width
                        text: "Später"
                        fill: "transparent"
                        onClicked: { reminder.body.postponeReminder(); reminder.closeRequested() }
                    }
                }
            }
        }
    }
}
