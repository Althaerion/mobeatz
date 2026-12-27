# Werkstatt – Projektwerte

aktiv: ja
profil: allgemein
projekt: mobeatz
leitstand-name: Mobeatz

Diese Datei wird committet und gilt auf allen Rechnern. Adresse des Leitstands und lokale
Ordner stehen nicht hier, sondern in den persönlichen Einstellungen des Rechners
(`einstellungen.md` im Skill werkstatt).

## Repo und Merge
- Hauptzweig: mobeatz (`master` ist der unveränderte Spiegel von QZ, nie dorthin committen)
- Hosting: GitHub, öffentlicher Fork Althaerion/mobeatz; `upstream` ist das Original von QZ, nie dorthin pushen
- Merge-Weg: ohne Pull Request. `ticket/<NN>` mit `git merge --no-ff` nach `mobeatz-integration`, pushen, nach grüner CI `mobeatz` darauf vorspulen und pushen
- Pipeline/CI: `mobeatz-tests.yml` und `mobeatz-android.yml` bei jedem Push auf `mobeatz` und `mobeatz-integration`; die Workflows von QZ sind im Fork abgeschaltet

## Prüfbefehle
- Tests: `bash tools/mobeatz/test.sh all` (braucht Docker; Teilläufe: `mobeatz [Filter]`, `qml`, `android [Filter]`)
- Typprüfung/Build: Android-Build nur in der CI (`mobeatz-android.yml`, siehe `docs/mobeatz-build.md`)
- Linter: keiner

## Staging
- Adresse: keins
- Health: beide Workflows auf `mobeatz-integration` grün, das signierte APK liegt als Artefakt am Lauf
- Selbst prüfen: ja, in der lokalen Testumgebung mit Simulator und erfundenen Daten (`tools/mobeatz/test.sh shots <Ordner>`); was den echten Trainer braucht, kommt in `docs/mobeatz-testliste.md`

## Produktion
- Adresse: keine getrennte
- Auslösen: Push auf `mobeatz` baut das APK; Installation von Hand auf dem Handy, kein Store
- Takt: nach grüner CI auf `mobeatz-integration`

## Rückmeldetool
- Projekt im Portal: keins

## Versionierung
- Schema: keins von Hand; `versionCode` ist die laufende Nummer von `mobeatz-android.yml`, `versionName` ist `0.1.<Nummer>`
- Prüfung: `.github/scripts/mobeatz_check_apk.py` in der CI

## Abwesenheit
- Wartet zusätzlich: nichts

## Harte Regeln des Projekts
- Das Repo ist öffentlich: keine Schlüssel, privaten Pfade, Geräteadressen, Trainingsdaten oder Logs committen; `.scratch/` bleibt lokal
- Code von QZ so wenig wie möglich ändern, Eigenes in eigene Dateien (`src/mobeatz/`, `tst/Mobeatz/`)
- App in keinen Store bringen
- `mobeatz-android.yml` nicht umbenennen, sonst beginnt die Versionsnummer von vorn
