import QtQuick 2.15
import "."

// A question over the page. The last button is always the way out without a change, if there is one
Rectangle {
    id: question
    objectName: "question"
    property string title
    property string text
    property var answers: []  // texts of the buttons
    property string cancelText // empty: without this button
    signal answered(int index)
    signal canceled()

    color: "#c0100a12"
    MouseArea { anchors.fill: parent; hoverEnabled: true; onClicked: if (question.cancelText !== "") question.canceled(); onWheel: wheel.accepted = true }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width - 32, 460)
        height: Math.min(column.height + 40, parent.height - 16)
        radius: 24
        color: Style.card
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
                    text: question.title
                    color: Style.text
                    wrapMode: Text.WordWrap
                    font { family: Style.numberFont; pixelSize: 24 }
                }
                Text {
                    objectName: "questionText"
                    width: parent.width
                    text: question.text
                    color: Style.dimText
                    wrapMode: Text.WordWrap
                    font { family: Style.textFont; pixelSize: 16 }
                }
                Repeater {
                    model: question.answers
                    FrameButton {
                        objectName: "answer" + (index + 1)
                        width: column.width
                        text: modelData
                        fill: index === 0 ? Style.accent : "#574560"
                        ink: index === 0 ? Style.ink : Style.text
                        onClicked: question.answered(index)
                    }
                }
                FrameButton {
                    objectName: "answerCancel"
                    width: parent.width
                    visible: question.cancelText !== ""
                    text: question.cancelText
                    fill: "transparent"
                    onClicked: question.canceled()
                }
            }
        }
    }
}
