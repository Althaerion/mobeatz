import QtQuick 2.15
import "."

// Target and limits of the control by the pulse (LiveState.pulseControl)
RegulationPage {
    id: page
    title: "Puls halten"
    name: "pulse"
    targetLabel: "Zielpuls"; targetUnit: "bpm"; windowUnit: "bpm"

    RegulationPage.Note {
        objectName: "pulseKnowledge"
        text: page.control.knowledge + "."
        color: Style.text
    }
    RegulationPage.Note {
        text: "Kein medizinisches Hilfsmittel. Hör bei Schwindel, Schmerzen oder Atemnot sofort auf. Bei einer Herzerkrankung oder Medikamenten, die den Puls beeinflussen, frag vorher in deiner Arztpraxis."
    }
    RegulationPage.NumberRow {
        name: "pulseInterval"
        label: "Pause vor dem Erhöhen"
        text: page.control.interval + " s"
        onStepped: page.control.interval += 5 * direction
    }
    RegulationPage.NumberRow {
        name: "pulseDelay"
        label: "Pulsverzögerung"
        text: page.control.delay + " s"
        onStepped: page.control.delay += 2 * direction
    }
    RegulationPage.Note {
        text: "Pulsverzögerung ist die Zeit, um die dein Puls einer Änderung der Leistung nachläuft. Deine steht nach dem Training unter der Puls-Leistungs-Kurve. Ohne eigenen Wert lass 38 Sekunden stehen."
    }
    RegulationPage.Note {
        text: page.guides ? "Die App lernt aus deinen Trainings, welcher Puls zu deinen Watt und deinem Tritt gehört. Daraus rechnet sie die Stufe für dein Ziel, zeigt sie groß in der Leiste und sagt sie an, du stellst sie am Trainer. Ist dein Puls weit vom Ziel, sind es gleich mehrere Stufen. Dann wartet sie, was dein Puls wirklich macht, und bessert nach. Trittst du plötzlich schneller, sagt sie sofort eine niedrigere an. Stellst du nichts, wiederholt sie sie nach 20 Sekunden, bei zu hohem Puls auch später noch. Stellst du eine andere Stufe, rechnet sie mit der weiter. In einer Pause und ohne brauchbaren Puls hält sie an, bis du sie wieder einschaltest."
                          : "Die App lernt aus deinen Trainings, welcher Puls zu deinen Watt und deinem Tritt gehört. Daraus rechnet sie die Stufe für dein Ziel und stellt sie. Ist dein Puls weit vom Ziel, sind es gleich mehrere Stufen. Dann wartet sie, was dein Puls wirklich macht, und bessert nach. Trittst du plötzlich schneller, senkt sie sofort, um höchstens sechs Stufen. Stellst du die Stufe selbst, pausiert sie. Das tut sie auch ohne brauchbaren Puls und in einer Pause. Weiter geht es nur, wenn du sie wieder einschaltest. Die Stufe bleibt dabei stehen."
    }
}
