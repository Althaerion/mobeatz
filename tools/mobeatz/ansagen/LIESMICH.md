# Aufnahmen für die Ansagen

`saetze.csv` (Datei; Satz; Betonung) ist die maßgebliche Liste. Die App liest sie als Ressource: Steht ein Name dort, gibt es
die Aufnahme `src/android/assets/mobeatz/ansagen/<Datei>.mp3`, für alles andere spricht die Stimme von Android.
`MobeatzAnnouncementsTest` prüft Liste, Dateien und die Namen im Code gegeneinander.

Die Aufnahmen sind mit ElevenLabs erzeugt (Stimme Laura, `eleven_v4`). Sie dürfen nicht zum Trainieren von KI-Modellen
verwendet werden.

## Neue Sätze

In einer Kopie dieses Ordners außerhalb des Repos, `roh/` gehört nicht hinein:

1. `python saetze.py` schreibt die Liste neu.
2. `python erzeugen.py` holt fehlende Aufnahmen nach `roh/` (vorher anlegen). Den Schlüssel nimmt es nur aus der
   Umgebungsvariablen `ELEVENLABS_API_KEY`. Er steht nie in einer Datei des Repos.
3. `bash fertigen.sh` schneidet und pegelt nach `fertig/` (braucht ffmpeg).
4. `python hoeren.py <Ordner für das Sprachmodell>` prüft den Wortlaut mit lokaler Spracherkennung (faster-whisper).
   Spricht die Stimme ein Wort falsch, hilft in der Kopie eine andere Schreibweise: „Vier Stufen“ klang immer wie „Wir
   Stufen“, `hoeher-4` und `tiefer-4` sind deshalb aus „Fier Stufen“ entstanden. In `saetze.csv` bleibt der richtige Satz.
5. `fertig/*.mp3` und `saetze.csv` ins Repo kopieren.
