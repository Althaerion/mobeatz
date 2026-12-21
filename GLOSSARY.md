# Mobeatz

Eigene Trainings-App auf Basis von QDomyos-Zwift (QZ). Sie zeigt Werte von Fitnessgerät und Pulsgurt live an und macht Trainingserfolge über längere Zeit vergleichbar.

## Language

### Training

**Training**:
Eine aufgezeichnete Einheit vom Start bis zum Beenden, mit Datum, Name, **Trainingsart** und Schlagworten.
_Avoid_: Session, Workout, Einheit

**Trainingsart**:
Die feste Einordnung eines **Trainings** nach seinem Zweck: Grundlage, Intervall, Test oder locker.
_Avoid_: Typ, Kategorie, Label

**Standardtest**:
Ein **Training** unter immer gleichen Bedingungen, das nur dem Vergleich mit früheren Durchgängen dient.
_Avoid_: Fitnesstest, Benchmark

**Vorlage**:
Ein früheres **Training**, das während des aktuellen zum Vergleich mitläuft.
_Avoid_: Ghost, Referenz

**Vorgabe**:
Ein geplanter Ablauf aus Abschnitten mit Dauer und je einem Hauptziel, dem ein **Training** folgt.
_Avoid_: Trainingsprogramm, Plan, Vorlage

**Rohdaten-Aufzeichnung**:
Der unveränderte Mitschnitt dessen, was der **Trainer** sendet, zum späteren Abspielen im Simulator.
_Avoid_: Log, Debugdaten

### Anzeige

**Ansicht**:
Eine vollständige Live-Darstellung des laufenden **Trainings** mit eigenem Aufbau, etwa Landschaft oder Orbit.
_Avoid_: Theme, Skin, Screen

**Anzeigefeld**:
Eine Stelle in einer **Ansicht**, der ein beliebiger Messwert zugewiesen werden kann.
_Avoid_: Kachel, Tile, Widget

### Kennzahlen

**Effizienz**:
Leistung geteilt durch Puls, in Watt pro Herzschlag je Minute. Ein höherer Wert ist besser.
_Avoid_: Puls pro Leistung, Wirkungsgrad

**Pulszone**:
Einer von fünf aneinandergrenzenden Pulsbereichen, die die Belastung einordnen.
_Avoid_: Herzzone, Level

### Geräte

**Trainer**:
Das Fitnessgerät, mit dem trainiert wird, zum Beispiel ein Crosstrainer.
_Avoid_: Maschine, Bike

**FTMS**:
Der Bluetooth-Standard, über den ein **Trainer** Werte sendet und Vorgaben annimmt.
_Avoid_: FHEM

**Pulsregelung**:
Die App verändert den Widerstand des **Trainers**, damit der Puls einen Zielwert hält.
_Avoid_: Herzfrequenzsteuerung, PID

**Funktion**:
Ein im Wizard wählbarer Teil der App, etwa eine Geräteart oder ein Dienst. Abgewählt ist sie unsichtbar und abgeschaltet.
_Avoid_: Modul, Feature
