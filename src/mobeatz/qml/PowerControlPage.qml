import QtQuick 2.15
import "."

// Target and limit of the control by the power (LiveState.powerControl)
RegulationPage {
    id: page
    title: "Watt halten"
    name: "power"
    targetLabel: "Zielwatt"; targetUnit: "W"; windowUnit: "%"

    RegulationPage.Note {
        text: page.guides ? "Die App lernt beim Training, welche Stufe an diesem Trainer wie viel Watt gibt. Die Stufe für dein Ziel zeigt sie groß in der Leiste und sagt sie an, du stellst sie am Trainer. Eine höhere sagt sie erst, wenn sie ein paar Sekunden gilt, eine niedrigere sofort. Stellst du nichts, wiederholt sie sie nach 20 Sekunden einmal. Stellst du eine andere Stufe, rechnet sie mit der weiter. Das Fenster ist nie kleiner als ± 8 W. In einer Pause und ohne Watt vom Trainer hält sie an, bis du sie wieder einschaltest. Hör bei Schwindel, Schmerzen oder Atemnot sofort auf."
                          : "Die App lernt beim Training, welche Stufe an diesem Trainer wie viel Watt gibt. Bis dahin ändert sie immer nur eine Stufe, danach bis zu drei, und wartet dann mindestens 10 Sekunden. Trittst du plötzlich schneller, senkt sie sofort, um höchstens sechs Stufen auf einmal. Sie ändert nichts, solange die Watt im Fenster liegen. Das Fenster ist nie kleiner als ± 8 W. Stellst du die Stufe selbst, pausiert sie. Das tut sie auch ohne Watt vom Trainer und in einer Pause. Weiter geht es nur, wenn du sie wieder einschaltest. Die Stufe bleibt dabei stehen. Hör bei Schwindel, Schmerzen oder Atemnot sofort auf."
    }
}
