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

**Zielzeit**:
Die freiwillig gewählte Dauer eines **Trainings** ohne **Vorgabe**. Das Training läuft danach weiter.
_Avoid_: Trainingsdauer, Timer

**Fortsetzen**:
Ein beendetes oder abgebrochenes **Training** weiterführen. Es bleibt ein **Training**, die Zeit dazwischen zählt als Pause.
_Avoid_: Wiederherstellen

**Verbindungslücke**:
Die Zeit in einem laufenden **Training**, in der der **Trainer** nicht verbunden ist.
_Avoid_: Abbruch, Pause

**Ansage**:
Ein kurzer gesprochener Satz im **Training**, zum Wechsel in einer **Vorgabe**, zum Stand der **Zielzeit**, zur geschafften Zeit oder zur **Zielstufe**.
_Avoid_: Sprachausgabe, TTS

**Rohdaten-Aufzeichnung**:
Der unveränderte Mitschnitt dessen, was der **Trainer** sendet, zum späteren Abspielen im Simulator.
_Avoid_: Log, Debugdaten

**Gerätebericht**:
Die Liste aller Bluetooth-Dienste, die der **Trainer** beim Verbinden zeigt. Teil der **Rohdaten-Aufzeichnung**.

**Zusammenfassung**:
Das Ergebnis eines **Trainings** direkt nach dem Beenden: Zeit je **Pulszone**, neue Bestwerte und der Vergleich mit dem letzten ähnlichen.
_Avoid_: Auswertung, Bericht

**Datensicherung**:
Eine Datei mit allen **Trainings**, Angaben, **Vorgaben**, Einstellungen und **Rohdaten-Aufzeichnungen**, aus der sich Fehlendes wiederherstellen lässt.
_Avoid_: Backup, Export

### Anzeige

**Ansicht**:
Eine vollständige Live-Darstellung des laufenden **Trainings** mit eigenem Aufbau, etwa Landschaft oder Orbit.
_Avoid_: Theme, Skin, Screen

**Design**:
Das Muster, aus dem eine **Ansicht** entsteht. Aus einem Design können mehrere Ansichten mit eigenen **Anzeigefeldern** entstehen („Plakat“, „Plakat 2“).
_Avoid_: Vorlage, Theme

**Anzeigefeld**:
Eine Stelle in einer **Ansicht**, der ein beliebiger Messwert zugewiesen werden kann.
_Avoid_: Kachel, Tile, Widget

### Kennzahlen

**Effizienz**:
Leistung geteilt durch Puls, in Watt pro Herzschlag je Minute. Ein höherer Wert ist besser.
_Avoid_: Puls pro Leistung, Wirkungsgrad

**Effizienzabfall**:
Der Unterschied der **Effizienz** zwischen erster und zweiter Hälfte eines **Trainings**, in Prozent.
_Avoid_: Entkopplung, Drift

**Puls-Leistungs-Kurve**:
Der Puls eines **Trainings** aufgetragen über der Leistung, wie gemessen als Schleifen oder um die **Pulsverzögerung** bereinigt als Band.
_Avoid_: Hysteresekurve, Streudiagramm

**Pulsverzögerung**:
Die Zeit, um die der Puls einer Änderung der Leistung nachläuft.
_Avoid_: Trägheit, Lag

**Pulserholung**:
Um wie viele Schläge der Puls in der ersten Minute nach dem Aufhören im Stehen fällt. Aufhören heißt: Beginn der Pause, in der das Training beendet wird. Ein höherer Wert ist besser.
_Avoid_: Ruhepuls, Erholungspuls

**Pulszone**:
Einer von fünf aneinandergrenzenden Pulsbereichen, die die Belastung einordnen.
_Avoid_: Herzzone, Level

**FTP**:
Die höchste Leistung, die eine Person etwa eine Stunde lang halten kann, in Watt.
_Avoid_: Schwellenleistung, Maximalleistung

**Farbzone**:
Einer von fünf Leistungsbereichen beim Cycling, in Prozent der **FTP** und mit einer Farbe von Weiß bis Rot benannt.
_Avoid_: Pulszone, Wattzone

**Stufenvorschlag**:
Die Stufe, mit der eine Person bei ihrer Trittfrequenz die gewählte **Farbzone** erreicht. Die App zeigt sie nur an.
_Avoid_: Empfehlung, Prädiktion

**Takt**:
Die Schläge je Minute der laufenden Musik, so gezählt, wie die Person dazu tritt: einfach, halb oder doppelt.
_Avoid_: Tempo, Beat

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

**Pulsvorhersage**:
Wo der Puls in den nächsten drei Minuten wahrscheinlich landet, wenn die Person die gestellte oder angesagte Stufe gleichmäßig weitertritt. In vier von fünf Fällen liegt er im gezeigten Bereich.
_Avoid_: Prädiktion, Prognose

**Leistungsregelung**:
Die App verändert den Widerstand des **Trainers**, damit die Leistung in einem Fenster um den Zielwert bleibt.
_Avoid_: ERG-Modus, Watt-Modus

**Halbautomatik**:
**Leistungsregelung** oder **Pulsregelung**, bei der die App die **Zielstufe** ansagt und die Person sie am **Trainer** stellt.
_Avoid_: Assistent, manueller Modus

**Zielstufe**:
Die Stufe, auf die eine Regelung in der **Halbautomatik** die Person bittet.
_Avoid_: Stufenvorschlag, Empfehlung

**Widerstandsleiste**:
Der Streifen neben oder unter jeder **Ansicht**, in dem eine Person die Stufe stellt und die **Betriebsart** wählt.
_Avoid_: Toolbar, Pulsleiste

**Betriebsart**:
Wer den Widerstand stellt: die Hand, die **Leistungsregelung** oder die **Pulsregelung**. Nur eine zur selben Zeit.
_Avoid_: Modus

**Höchststufe**:
Die Stufe, über die die App den **Trainer** nie stellt, egal in welcher **Betriebsart** und auch nicht für eine **Vorgabe**.
_Avoid_: Limit, Maximum

**Funktion**:
Ein im Wizard wählbarer Teil der App, etwa eine Geräteart oder ein Dienst. Abgewählt ist sie unsichtbar und abgeschaltet.
_Avoid_: Modul, Feature

**Beta-Funktion**:
Eine **Funktion**, die noch nicht am echten Gerät erprobt ist und ab Werk abgeschaltet bleibt.
_Avoid_: Experiment, Testmodus
