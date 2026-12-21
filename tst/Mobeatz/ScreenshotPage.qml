import QtQuick 2.15
import QtQuick.Controls 2.15
import QtGraphicalEffects 1.15

// Page of the screenshot tests: a German text, a value from C++ and an effect that needs a GPU
Rectangle {
    property QtObject live
    color: "#10202c"

    Column {
        anchors.centerIn: parent
        spacing: 12
        Label { text: "Größe, Übung, Äpfel, 25 °C"; font.pixelSize: 28 }
        Label { text: live ? live.objectName : "ohne Zustand"; font.pixelSize: 48; color: "#ffb000" }
        Button { text: "Schließen" }
        Rectangle {
            objectName: "glow"
            width: 80; height: 40; color: "#00c080"
            layer.enabled: true
            layer.effect: Glow { radius: 12; samples: 25; color: "#00ffb0" }
        }
    }
    Rectangle { anchors { right: parent.right; bottom: parent.bottom } width: 10; height: 10; color: "#ff0000" }
}
