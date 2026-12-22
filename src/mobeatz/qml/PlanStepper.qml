import QtQuick 2.15
import "."

// A value with a button to lower and one to raise it. Holding a button repeats it. The page changes the value
Item {
    id: stepper
    property string text
    property string label // for the screen reader
    signal stepped(int direction)
    implicitWidth: 168
    implicitHeight: 48

    FrameButton {
        objectName: stepper.objectName + "Less"
        text: "−"
        Accessible.name: stepper.label + " verringern, jetzt " + stepper.text
        autoRepeat: true
        onClicked: stepper.stepped(-1)
    }
    Text {
        anchors { fill: parent; leftMargin: 50; rightMargin: 50 }
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        text: stepper.text
        color: Style.text
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: 10
        font { family: Style.numberFont; pixelSize: 18 }
    }
    FrameButton {
        objectName: stepper.objectName + "More"
        anchors.right: parent.right
        text: "+"
        Accessible.name: stepper.label + " erhöhen, jetzt " + stepper.text
        autoRepeat: true
        onClicked: stepper.stepped(1)
    }
}
