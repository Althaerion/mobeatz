import QtQuick 2.15
import "."

// Target and limits of the control by the pulse (LiveState.pulseControl)
RegulationPage {
    id: page
    title: "Puls halten"
    name: "pulse"
    targetLabel: "Zielpuls"; targetUnit: "bpm"; windowUnit: "bpm"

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
        text: "Die App sucht langsam die Watt, mit denen dein Puls das Ziel hält. Sie erhöht um höchstens eine Stufe auf einmal und wartet, was dein Puls macht. Trittst du plötzlich schneller, senkt sie sofort, um höchstens sechs Stufen. Stellst du die Stufe selbst, pausiert sie. Das tut sie auch ohne brauchbaren Puls und in einer Pause. Weiter geht es nur, wenn du sie wieder einschaltest. Die Stufe bleibt dabei stehen."
    }
}
