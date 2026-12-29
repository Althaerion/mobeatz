# Mobeatz ausprobieren

Drei Teile: zu Hause, am Crosstrainer, auf dem Rad (IC5). Jeder Teil geht für sich, die wichtigsten Punkte stehen oben. Am Simulator ist alles geprüft. **Was hier steht, kann nur das Handy oder ein echtes Gerät zeigen.** Weicht etwas ab: Bildschirmfoto, Punktnummer dazuschreiben, weitermachen.

**[Stufe]** heißt: Der Punkt geht nur, wenn die App die Stufe am Trainer stellen kann. Ob sie das kann, zeigen C2 und C3. Sonst überspringen, C11 und C12 gehen immer.

## Zu Hause

**Vor dem Aktualisieren:** Menü, „Einstellungen“, „Datensicherung“, „Sichern“. Danach die neue App über die alte installieren, die alte nicht löschen.

| Punkt | Das tust du | Das sollte passieren |
|---|---|---|
| **H1. Alles noch da** | Menü, „Trainings“: Anzahl ansehen und ein älteres Training vom Crosstrainer öffnen. Dann „Pulszonen“ und „Ansichten“ ansehen. | Alle Trainings, Zonen, Gewicht und deine Reihenfolge der Ansichten sind da. Der Widerstand steht in Stufen bis 25, nicht mehr in Zehnteln (110). Neu dabei sind Cycling, Comic und Horizont. |
| **H2. Abgelehntes Training** | Ein Training öffnen, das Health Connect abgelehnt hat. „Erneut senden“. Gibt es keins, überspringen. | Dort steht „Übertragen“. In Health Connect gibt es das Training genau einmal, mit Pausen. |
| **H3. Vorbereiten** | „Einstellungen“, „Beta-Funktionen“, „Alle einschalten“, „Fertig“. „Pulszonen“: Alter, Maximalpuls, Gewicht und FTP eintragen. „Vorgaben“, „Neue Vorgabe“: „Test 25“ mit 1:00 auf Stufe 24 und 1:00 auf Stufe 25, „Speichern“. | „Musiktakt“ steht jetzt in den Einstellungen. |
| **H4. nRF Connect** | Die kostenlose App „nRF Connect for Mobile“ von Nordic installieren, für C2. | Sie öffnet sich und findet Geräte in der Nähe. |
| **H5. Takt über das Mikrofon** | Handy offen hinlegen, kein Kopfhörer verbunden. Musik aus einem Lautsprecher, drei Lieder mit bekanntem Takt. „Einstellungen“, „Musiktakt“, „Mikrofon“. Beide Zahlen aufschreiben. Ein Lied auch leise. | Android fragt erst beim Antippen. Nach 5 bis 10 Sekunden steht der Takt da, höchstens 1 Schlag daneben, der Punkt blinkt auf dem Schlag. Ohne Treten zeigt die App die langsame Zählung, oft also die Hälfte. |
| **H6. Takt aus dem Handyton** | Kopfhörer an, Spotify starten, „Ton des Handys“. Auf die Musik achten. Dann Spotify pausieren und weiterspielen. | Der Takt stimmt (ohne Treten langsam gezählt), die Musik setzt nicht aus. In der Pause verschwindet er nach etwa 10 Sekunden, danach kommt er wieder. Kein grüner Mikrofonpunkt. |
| **H7. Fortsetzen** | Menü, „Trainer“, „Simulation“, „Training starten“, 3 Minuten laufen lassen. Pause, „Training beenden“, „Weiter“. Noch einmal „Training starten“, „Fortsetzen“. Eine Minute später wieder beenden. | Die App fragt „Training fortsetzen?“. Zeit und Kurven gehen weiter, wo sie waren. Am Ende steht **ein** Training in der Liste, zu sehen mit dem Filter „Simulierte zeigen“. |
| **H8. Neue Ansichten** | In der Simulation zu „Comic“ und „Horizont“ wischen, je 5 Minuten. Akkustand vorher und nachher notieren. | Die Bewegung ist flüssig, das Handy wird nicht heiß. |

## Am Crosstrainer

Zuerst QZ in den Android-Einstellungen beenden („Beenden erzwingen“), sonst hält es den Trainer fest. Pulsgurt anlegen.

| Punkt | Das tust du | Das sollte passieren |
|---|---|---|
| **C1. Verbinden** | Kurz treten, Mobeatz öffnen, Trainer und Pulsgurt wählen, „Training starten“. | „Bereit“, darunter Trainer und Gurt. Werte kommen, die Stufe stimmt mit der am Trainer überein. |
| **C1a. Gerätebericht** | Auf der Karte „Bereit“ „Trainer und Pulsgurt“ antippen (im Training „Mehr“, „Geräte“). In der Karte des Trainers die Zeile unter „Verbunden“ lesen. Dann „Zurück“. | „Gerätebericht gespeichert: … Dienste“. Bitte die Zahl aufschreiben. Einschalten musst du dafür nichts. „Wird erstellt“ dauert höchstens etwa 15 Sekunden. |
| **C2. Gibt es einen Steuerkanal?** | Nur wenn in C1a nicht „gespeichert“ stand, sonst enthält der Bericht diese Liste schon. Mobeatz schließen (aus der Liste der letzten Apps wischen). In nRF Connect „Scan“, beim Namen des Trainers „Connect“, den Dienst „Fitness Machine“ antippen. Bildschirmfoto, bis zum Ende rollen, noch eins. Nichts senden. „Disconnect“. | Entscheidend: Steht dort „Fitness Machine Control Point“ (0x2AD9)? Wenn ja, müsste die App den Trainer stellen können. Wenn nein, kann es keine App über diesen Weg. |
| **C3. Leiste** | Wieder mit Mobeatz verbinden, Training starten, 10 Sekunden treten. Einmal „+“ tippen und zählen, bis der Trainer sich ändert. Dann „−“. | Entweder: Die Stufe folgt, bitte Sekunden aufschreiben. Oder: „Dieser Trainer nimmt über Bluetooth keine Stufen an. Stell sie am Gerät.“ und „+“ und „−“ sind blass, dann stellst du nach Ansage (C11, C12). Sagt sie „nimmt Stufe … nicht an“, bitte Bildschirmfoto. |
| **C4. Werte** | 2 Minuten gleichmäßig treten, „Mehr“, „Werte prüfen“, Bildschirmfoto. Sofort Watt, UPM und Stufe am Trainer ablesen. | Alles etwa gleich. Unten steht bei „Treiber“ das Wort „Crosstrainer“. |
| **C5. Puls ohne Gurt** | „Mehr“, „Geräte“, „Pulsgurt“, „Ohne Gurt“. Die Handsensoren 20 Sekunden festhalten. Danach den Gurt wieder wählen. | Derselbe Puls wie am Trainer. Früher zeigte die App hier 0 bis 7. |
| **C6. Lücke** | Training läuft, Handy 10 Meter wegtragen, bis „Keine Verbindung“ kommt. Zurückgehen und weitertreten. | Die Zeit läuft weiter, der Trainer verbindet sich von selbst, es bleibt ein Training. |
| **C7. Beenden und Fortsetzen** | Pause, „Training beenden“, „Weiter“. Dann „Training starten“, „Fortsetzen“, lostreten. | Es steht auf Pause und läuft beim Treten weiter. Am Ende ein Eintrag in der Liste und einer in Health Connect. |
| **C8. Schließen und Abbruch** | Mit verbundenem Trainer, ohne laufendes Training: die App aus der Liste der letzten Apps wischen. Neu öffnen, 3 Minuten trainieren, dann in den Android-Einstellungen bei Mobeatz „Beenden erzwingen“. Neu öffnen, „Fortsetzen“, weitertreten. | Beim Schließen kein Hinweis von Android auf einen Absturz. Danach fragt die App „Training fortsetzen?“. Der Trainer verbindet sich von selbst, sonst wähle ihn neu. Es fehlt höchstens etwa eine Minute, und es bleibt ein Training. |
| **C9. Stufe am Gerät [Stufe]** | In der App dreimal schnell „+“, dann am Trainer selbst eine Stufe zurück. | Die App landet auf der gewünschten Stufe und übernimmt danach die vom Trainer. |
| **C10. Hohe Stufen [Stufe]** | „Vorgaben“, „Test 25“, „Wählen“, oben „Widerstand von der App stellen lassen“, Training starten. Zu schwer: am Trainer herunterschalten. | 24, nach einer Minute 25. Dein Eingriff am Trainer gilt bis zum nächsten Abschnitt. |
| **C11. Watt halten nach Ansage** | In der Leiste „Watt“, „Start“. „Ansagen statt stellen“ ist an. Zielwatt und Höchststufe wie sonst, „Einschalten“. Musik an, 10 Minuten, dabei den Tritt mit dem Lied wechseln. Dazwischen zweimal etwa drei schnelle Tritte machen und zurück zum Takt. Stell die Stufe, wenn du sie hörst, einmal absichtlich eine andere, einmal gar keine. Zähl grob mit, wie oft sie spricht. | Kein „nimmt keine Stufen an“ beim Start. In der Leiste steht groß die Zielstufe mit „noch +3“ oder „passt“, die Stimme sagt „Drei Stufen höher! Jetzt Stufe neun!“. Nach einem neuen Takt kommt eine Ansage, sobald du etwa 6 Sekunden gleichmäßig trittst, höher wie tiefer. Die paar schnellen Tritte lösen keine aus, und die Zielstufe bleibt dabei stehen. Ohne deine Reaktion kommt genau eine Wiederholung. Sie pausiert nie, wenn du stellst oder nicht stellst. In der Simulation sprach sie etwa 8- bis 21-mal in 30 Minuten: Ist dir das zu viel oder zu wenig? Kommt sie nach dem Taktwechsel zu spät? |
| **C12. Puls halten nach Ansage** | Fünf Minuten locker einfahren. „Puls“, „Start“, auf der Seite „Lernt noch …“ oder „Kennt deinen Puls …“ notieren (Werte und Fehler). Höchststufe, die du sicher schaffst, Zielpuls etwa 15 über dem jetzigen, „Einschalten“. 15 Minuten mit Musik, den Tritt mit dem Lied wechseln. Bei Unwohlsein sofort „Stopp“. | Nach etwa 30 Sekunden sagt sie gleich mehrere Stufen höher an, nicht eine nach der anderen. Der Puls ist nach etwa 1 bis 4 Minuten nah am Ziel. Beim schnellen Tritt sagt sie nach etwa 6 bis 8 Sekunden eine tiefere an, beim langsamen ebenso schnell eine höhere, solange der Puls nicht über dem Ziel liegt. Ist der Puls schon deutlich zu hoch, kommt die tiefere sofort. Sie pausiert nicht. Bitte aufschreiben: Wie lange bis zum Ziel, wie weit ging der Puls höchstens darüber? Mehr als 10 Schläge darüber für länger als eine Minute sollte nicht vorkommen, wenn du die Stufen stellst. |
| **C13. Regeln durch die App [Stufe]** | Etwa Stufe 5 treten. „Watt“, „Start“, „Ansagen statt stellen“ aus, Höchststufe 8, „Einschalten“. 5 Minuten, dabei einmal schneller treten. | Die Watt bleiben nach ein paar Minuten nah am Ziel, die App stellt selbst. Beim schnellen Tritt senkt sie sofort. Stellst du am Trainer eine andere Stufe, pausiert sie. Steht der Trainer über der Höchststufe, startet sie nicht und sagt es. |
| **C14. Vorhersage beim Puls halten** | Während C12 auf das kleine Diagramm in der Leiste schauen. Dreimal, wenn du die Stufe gestellt hast und gleichmäßig weitertrittst: die Zahl rechts und die Uhrzeit des Trainings merken, nach 3 Minuten mit dem Puls vergleichen. Dann „Mehr“, „Pulsvorhersage“, „Streifen“, hochkant und quer ansehen. | Links der Verlauf, der graue Streifen ist dein Ziel, rechts öffnet sich der Bereich, in dem der Puls wahrscheinlich landet. Grün mit Haken: im Ziel. Orange mit Pfeil: darüber oder darunter. Solange du die angesagte Stufe noch nicht gestellt hast, zeigt eine gestrichelte Linie den Weg ohne Änderung. Ohne Liedwechsel liegt der Puls nach 3 Minuten in etwa 4 von 5 Fällen im Bereich. Am Anfang steht dort „lernt noch“ oder „Vorhersage folgt“. Bitte notieren, welche Form du beim Treten besser liest. |

## Auf dem Rad (IC5)

Vorher „FTP“ unter „Pulszonen“ eintragen (H3). Für B4 brauchst du ein paar Minuten vor dem Kurs. Die Stufe stellst du am Rad selbst, die App kann das nicht.

| Punkt | Das tust du | Das sollte passieren |
|---|---|---|
| **B1. Name** | Rad einschalten und treten. In „Trainer wählen“ Bildschirmfoto der Liste, dann das Rad wählen. Fehlt es, in nRF Connect nach seinem Namen suchen. | Das Rad ist in der Liste, der Name steht auf dem Foto. |
| **B2. Treiber** | „Training starten“, 1 Minute treten, „Mehr“, „Werte prüfen“, Bildschirmfoto. Fehlt Tritt oder Stufe: „Mehr“, „Geräte“, Geräteart „Cycling“, noch ein Foto. | Watt, UPM und Stufe wie am Rad. Unten steht der „Treiber“. |
| **B3. Farben** | Zur Ansicht „Cycling“ wischen und in den Farben treten. | Die Farbe der App passt zu der am Rad. Wenn nicht, rechnet das Rad mit einem anderen FTP (B4). |
| **B4. FTP ans Rad** | Vorher in der App: „FTP ans Rad senden“ ist an (H3), FTP, Gewicht und Alter sind eingetragen. Rad antreten und auf seinem **Startbildschirm** lassen, den FTP dort ansehen. Dann in Mobeatz verbinden. Fragt das Rad „App verbinden?“, dort „Ja“ wählen. Am Rad „Power Training“ öffnen und den FTP wieder ansehen, Foto. „Training starten“, 2 Minuten kräftig treten (mindestens 60 % deines FTP), „Mehr“, „FTP“, Foto. | Am Rad steht dein FTP, ohne dass du ihn eintippst. Die App sagt erst „Dein FTP ist unterwegs zum Rad“, dann „Übernommen“, „Nicht übernommen“ oder „Nicht prüfbar“. Prüf am Rad auch Alter, Gewicht und Maximalpuls. Stimmt etwas nicht, stell es am Rad zurück. |
| **B4a. Wenn er nicht ankam** | Rad zurück auf den Startbildschirm, „Mehr“, „FTP“, „Ans Rad senden“ (bei laufendem Training „Trotzdem neu verbinden“). Wieder „Ja“, falls das Rad fragt. Foto vom Ergebnis. | Das Rad verbindet sich in einigen Sekunden neu, das Training bleibt eins. Sagt die App „nicht nach deinem FTP gefragt“, bitte aufschreiben, was am Rad gerade zu sehen war. |
| **B5. Stufenvorschlag** | In „Cycling“ eine Farbe antippen. Vier Stufen je 20 Sekunden mit gleichem Tritt fahren, etwa 20, 28, 36, 44. Dann die Zielstufe einstellen. | Erst „lernt noch“, danach „Zielstufe …“. Auf dieser Stufe passen die Watt etwa zur Farbe. Bitte beides aufschreiben. |
| **B6. Takt im Kursraum** | Kopfhörer aus. „Mehr“, „Musiktakt“, „Mikrofon“. Bei drei Liedern den Takt der App und den Titel aufschreiben, zur Probe „Mittippen“. | Der Takt steht nach 5 bis 10 Sekunden da und weicht höchstens 1 Schlag ab, auch wenn gesprochen wird. Er bleibt ein Lied lang ruhig. |
| **B7. Takt und Stufe** | Die Farbe gewählt lassen, das nächste Lied abwarten. | Die passende Trittfrequenz und die Zielstufe ändern sich mit dem Takt. |
| **B8. Anderes Rad** | Beim nächsten Besuch ein anderes IC5 nehmen. | Die Zielstufe steht sofort da und passt nach etwa 20 Sekunden. |

## Danach

Menü, „Einstellungen“, „Rohdaten“, beim Training „Teilen“, „Als Testdaten teilen“. Schick die Datei dir selbst, zusammen mit Fotos und Notizen. Datum, Gewicht und Geräteadresse sind nicht enthalten, Name des Geräts, Puls und Trainingswerte schon. Der Gerätebericht aus C1a fehlt in den Testdaten. Teil dafür die Aufzeichnung vom Crosstrainer noch einmal mit „Vollständig teilen“, nur an dich selbst: Sie enthält auch Datum und Gewicht und vielleicht die Seriennummer des Trainers.

Nach B4 bleibt die vollständige Aufzeichnung besser auf dem Handy: Sie enthält Alter, Gewicht und FTP.

**Diese Fragen klärt der Besuch**

1. Nimmt der Crosstrainer Stufen an (C1a, C2, C3), und nach wie vielen Sekunden? Wenn nicht: Hilft das Stellen nach Ansage, und wie oft spricht die App (C11, C12)?
2. Wie heißt das IC5 über Bluetooth, und welcher Treiber greift (B1, B2)?
3. Übernimmt das IC5 den FTP, wenn es beim Verbinden danach fragt, und nur vom Startbildschirm aus (B4, B4a)?
4. Wie genau ist der Takt im Kursraum (B6)?
