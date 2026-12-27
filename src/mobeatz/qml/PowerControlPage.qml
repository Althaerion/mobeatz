import QtQuick 2.15
import "."

// Target and limit of the control by the power (LiveState.powerControl)
RegulationPage {
    title: "Watt halten"
    name: "power"
    targetLabel: "Zielwatt"; targetUnit: "W"; windowUnit: "%"

    RegulationPage.Note {
        text: "Die App lernt beim Training, welche Stufe an diesem Trainer wie viel Watt gibt. Bis dahin ändert sie immer nur eine Stufe, danach bis zu drei, und wartet dann mindestens 10 Sekunden. Trittst du plötzlich schneller, senkt sie sofort, um höchstens sechs Stufen auf einmal. Sie ändert nichts, solange die Watt im Fenster liegen. Das Fenster ist nie kleiner als ± 8 W. Stellst du die Stufe selbst, pausiert sie. Das tut sie auch ohne Watt vom Trainer und in einer Pause. Weiter geht es nur, wenn du sie wieder einschaltest. Die Stufe bleibt dabei stehen. Hör bei Schwindel, Schmerzen oder Atemnot sofort auf."
    }
}
