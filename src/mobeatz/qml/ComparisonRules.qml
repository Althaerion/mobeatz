import QtQuick 2.15
import "."

// How trainings are compared, in simple words. The numbers are those of progress.cpp and trainingfigures.cpp
Flickable {
    contentHeight: column.height
    boundsBehavior: Flickable.StopAtBounds
    clip: true
    Column {
        id: column
        width: Math.min(parent.width, 640)
        spacing: 6
        Repeater {
            model: [
                { title: "Welche Trainings sind vergleichbar?",
                  text: "Beide brauchen dieselbe Trainingsart und dasselbe Gerät. Das kürzere dauert mindestens drei Viertel "
                        + "so lange wie das längere. Dazu folgen beide derselben Vorgabe, oder ihre mittlere Pulszone liegt "
                        + "höchstens eine halbe Zone auseinander. Die mittlere Pulszone ist der Schnitt über die ganze Zeit mit "
                        + "Puls: halb Zone 2 und halb Zone 3 ergibt 2,5. "
                        + "Eine Gruppe enthält alle Trainings, die mit ihrem neuesten vergleichbar sind. "
                        + "Ein Standardtest ist nur mit Standardtests vergleichbar, bei denen Stufe, Trainer, Auswertung und "
                        + "Korrektur gleich waren." },
                { title: "Welche zählen nicht?",
                  text: "Simulierte und solche, die du vom Vergleich ausgeschlossen hast, zählen nirgends. Trainings ohne "
                        + "Trainingsart zählen nur bei der Zeit je Pulszone, den besten Minuten und dem längsten Training. "
                        + "Korrigierte Trainings zählen mit den korrigierten Werten." },
                { title: "Effizienz",
                  text: "Mittlere Leistung geteilt durch mittleren Puls. Steigt sie, leistest du bei gleichem Puls mehr." },
                { title: "Leistung bei gleichem Puls",
                  text: "Wie viel Watt trittst du, wenn dein Herz mit einem bestimmten Tempo schlägt? Die App nimmt den Puls, "
                        + "den du in den verglichenen Trainings im Schnitt hast, gerundet auf 5. Es zählen alle Sekunden, die höchstens "
                        + "3 Schläge davon entfernt sind. Weil das Herz erst etwa eine halbe Minute später auf Leistung "
                        + "reagiert, gehört zu jeder Sekunde der Schnitt der letzten Minute. Die ersten 5 Minuten "
                        + "zählen nicht, da steigt der Puls erst an. Unter 2 Minuten in diesem Bereich gibt es keinen Wert." },
                { title: "Puls-Leistungs-Kurve",
                  text: "Sie zeigt, welcher Puls zu welcher Leistung gehört. Das Herz reagiert verspätet, deshalb verschiebt "
                        + "die App den Puls um die Pulsverzögerung. Diese liest sie aus den Lastwechseln des Trainings ab: Sie probiert "
                        + "0 bis 120 Sekunden durch und nimmt den Abstand, bei dem Puls und Leistung am besten zusammenpassen. Unter 20 Minuten, "
                        + "ohne Lastwechsel oder ohne klares Ergebnis gibt es keine Zahl, das Band rechnet dann mit 40 Sekunden. "
                        + "Zeiten ohne Puls, ohne Treten und die ersten 5 Minuten zählen nicht." },
                { title: "Puls bei 150 Watt",
                  text: "Der mittlere Puls in allen Sekunden zwischen 140 und 160 W. Es braucht mindestens 2 Minuten und auf jeder Seite "
                        + "von 150 W mindestens 30 Sekunden. Sonst gibt es keine Zahl, die App rechnet nichts hoch." },
                { title: "Effizienzabfall",
                  text: "Um wie viel die Effizienz in der zweiten Hälfte niedriger ist als in der ersten, ohne Aufwärmen und erst ab "
                        + "20 Minuten. Er hängt auch vom Verlauf der Belastung ab: Trittst du am Ende anders als am Anfang, ändert er sich, "
                        + "ohne dass du müder bist. Als Trend zählt der Unterschied in Prozentpunkten." },
                { title: "Wann sagt die App, dass sich etwas verändert hat?",
                  text: "Erst ab vier vergleichbaren Trainings, die mindestens eine Woche umspannen. Die App legt eine gerade "
                        + "Linie durch die Werte. Sie nennt eine Veränderung nur, wenn sie mindestens 2 % (beim Effizienzabfall 2 Prozentpunkte) beträgt und deutlich "
                        + "größer ist als das übliche Auf und Ab deiner Trainings. Sonst steht dort „etwa gleich“. "
                        + "Ganz ausschließen lässt sich Zufall nie." },
                { title: "Zeit je Pulszone",
                  text: "Alle Trainings jeder Woche zusammen, auch wenn sie nicht miteinander vergleichbar sind. Die erste und "
                        + "die laufende Woche können unvollständig sein." },
                { title: "Bestwerte",
                  text: "Aus allen gespeicherten Trainings auf demselben Gerät. Effizienz und Leistung bei gleichem Puls nur aus Trainings, "
                        + "die mit den gerade gezeigten vergleichbar sind." }
            ]
            Column {
                width: column.width
                spacing: 2
                bottomPadding: 8
                Text {
                    width: parent.width
                    text: modelData.title
                    color: Style.text
                    wrapMode: Text.WordWrap
                    font { family: Style.boldFont; bold: true; pixelSize: 17 }
                }
                Text {
                    width: parent.width
                    text: modelData.text
                    color: Style.dimText
                    wrapMode: Text.WordWrap
                    font { family: Style.textFont; pixelSize: 16 }
                }
            }
        }
    }
}
