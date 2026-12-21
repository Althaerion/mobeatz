# Mobeatz bauen und QZ-Neuerungen übernehmen

## Android-Build

`.github/workflows/mobeatz-android.yml` baut bei jedem Push auf `mobeatz` und `mobeatz-integration` ein signiertes APK (nur 64-Bit-ARM). Es liegt danach als Artefakt `mobeatz-android-<Nummer>` am Lauf und lässt sich über die vorige Version installieren.

- **Von Hand starten:** `gh workflow run mobeatz-android.yml -R Althaerion/mobeatz --ref mobeatz`. Den Knopf „Run workflow“ zeigt GitHub nur für Workflows auf dem Standard-Branch. Weil `master` unverändert bleibt, fehlt er dort. Wer ihn haben will, stellt in den Einstellungen des Forks `mobeatz` als Standard-Branch ein; `master` ändert sich dadurch nicht.
- **Architektur:** `ANDROID_ABIS` in `defaults.pri` und `abiFilters` in `src/android/build.gradle`.
- **Versionsnummer:** `versionCode` ist die laufende Nummer des Workflows, `versionName` ist `0.1.<Nummer>`. Die Datei des Workflows nicht umbenennen, sonst beginnt die Zählung von vorn.
- **Prüfung:** `.github/scripts/mobeatz_check_apk.py` prüft jedes APK auf App-ID, Name, Architektur, Signatur, Lizenz-Kennzeichen und alles, was mit einem installierten QZ kollidieren würde. Lokal: `python .github/scripts/mobeatz_check_apk.py mobeatz.apk --build-tools <Android-SDK>/build-tools/36.0.0`
- **Lizenz:** `src/secret.h` wird bewusst nicht erzeugt. Darin stünden nur `LICENSE` und die Schlüssel der QZ-Webdienste (Strava, Peloton und andere), die Mobeatz nicht hat.

## Signatur

Alle Builds verwenden denselben Schlüssel. Er kommt aus den Repository-Secrets `MOBEATZ_SIGNING_KEYSTORE` (PKCS12, Base64) und `MOBEATZ_SIGNING_PASSWORD`; der Alias ist `mobeatz`. Fehlt eines der beiden, bricht der Build im ersten Schritt ab. Der Fingerabdruck des Zertifikats steht im Prüfskript, ein APK mit anderer Signatur fällt dort durch.

Der Workflow läuft nicht bei Pull-Requests, fremde Forks erreichen die Secrets deshalb nicht. GitHub gibt Secrets nicht wieder heraus: Der Schlüssel muss zusätzlich außerhalb des Repos gesichert sein. Ohne ihn lässt sich eine installierte App nicht mehr aktualisieren.

## Abläufe von QZ

Die Workflow-Dateien von QZ bleiben unverändert. Alle, die von selbst auslösen würden (Push, Pull-Request, Kommentar, Zeitplan), sind in den Einstellungen des Forks abgeschaltet:

    gh workflow list --all -R Althaerion/mobeatz
    gh workflow disable <datei>.yml -R Althaerion/mobeatz

Bringt eine Neuerung von QZ einen weiteren Workflow mit, muss er ebenso abgeschaltet werden.

## Neuerungen von QZ übernehmen

`master` bleibt ein unveränderter Spiegel von `upstream/master`. Eigene Commits kommen nie dorthin.

    git fetch upstream
    git push origin upstream/master:master
    git switch mobeatz
    git merge upstream/master

Danach prüfen:

- Konflikte entstehen am ehesten in `src/android/AndroidManifest.xml`, `src/android/build.gradle` und `defaults.pri`. App-ID, Name, Symbol und Versionsnummer und Architektur von Mobeatz behalten.
- Neue feste Kennungen von QZ (Provider, Broadcasts) meldet das Prüfskript im nächsten Build.
- Ändert QZ Versionen von Qt, NDK, SDK oder Gradle im Job `android-build` von `main.yml`, dieselbe Änderung in `mobeatz-android.yml` nachziehen.
