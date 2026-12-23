# re-startopia

Eigene Engine für StarTopia (Mucky Foot, 2001) in C++. Sie liest die Original-Spieldaten und baut das Spiel nach: kein Code aus der Original-Exe, keine Original-DLLs. Stand: Mission 1 bis 5 sind vom Menü bis zum Siegbild spielbar, alles danach fehlt (`progress/features.txt`). Setup und Releases auf GitHub. README-Bilder: `pwsh -File tools/shots.ps1`.

## Regeln

- Basisbranch `master`, nur eigene Dateien per Pfad committen (`git add <pfade>`). Keine Merge-Commits, kein Force-Push.
- `origin` pusht auf den eigenen Server und auf das öffentliche GitHub-Repo: jeder Push ist eine Veröffentlichung.
- Alles Eingecheckte ist öffentlich, auch diese Datei: keine Zugangsdaten, Rechnernamen, internen Adressen oder Benutzerpfade. Was nicht raus soll, liegt unter `.local/` oder in `CLAUDE.local.md`.
- Wie sich das Original verhält, nie raten: zuerst im Ghidra-Projekt `../re-startopia-ghidra` nachsehen (`uv run tools/ghidra.py find <Adresse|Name>`, dort README lesen). Was dabei herauskommt, sofort dorthin zurückschreiben (`name`, `comment`, Structs in `types/`), mit `assumption:`, wenn es nicht belegt ist. Aus dem Repo nichts hierher kopieren.
- Keine fremden Projekte oder Personen nennen und keinen Fremdcode übernehmen. Fremde Quellen nur lesen, Wissen in eigenen Worten.
- Nie einchecken: Spieldateien, entpackte Archive, Exes, DLLs, Speicherabbilder, Ghidra-Projekte, abgeschriebene Spieltexte.
- `docs/` auf Deutsch mit echten Umlauten, ohne Em-Dashes. README, LICENSE und NOTICE englisch. Belegt und vermutet trennen.
- Python nur über `uv run --no-project python -I`.
- Lange Such-, Analyse-, Build- und Parallelläufe nur in einem Windows-Job mit harter Grenze: `uv run tools/limited.py <Prozess-GB> <Gesamt-GB> <Sekunden> <Befehl>`, in Python `from guard import limit`.
- Prozesse nur über die eigene PID beenden, nie nach Namensmuster.
- Spieldaten liegen unter `.local/game/` im Hauptarbeitsbaum.
- Neuer Schalter (`app/options.cpp`) oder ini-Schlüssel: im selben Commit ein Regler in `launcher/startopia.cpp`. Fenster, Aussehen und Widgets des Launchers liegen in anvil und werden dort geändert.

## Wo was liegt

| | |
|---|---|
| Exe, Daten, Weg | `docs/exploration.md` |
| Funktionen, Globals, Structs des Originals | `../re-startopia-ghidra` (eigenes privates Repo), `docs/exploration.md` |
| Missionen: was wo passiert | `docs/levels.md` |
| Lösungsweg je Mission, Fallen, Fehler des Originals; Quellen aus dem Netz | `docs/loesungsweg.md`, `docs/quellen.md` |
| Spielmechanik: Decks, Rassen, Gebäude, Handel, Kampf | `docs/mechanik.md` |
| Plan, Epic und Karten | `docs/plan.md` |
| Original als Orakel, Takt der Spiellogik | `docs/oracle.md`, `tools/oracle/`, `tools/oracle_compare.py` |
| Vermessen | `tools/exe_survey.py`, `tools/data_survey.py`, `tools/function_stats.py` |
| Aufbau, Formate, Invarianten | `docs/architecture.md` |
| Bauen und Testen | `pwsh -File tools/build.ps1` (Spieldaten kommen im Worktree aus dem Hauptarbeitsbaum) |
| Bauen und Testen auf dem Mac | `sh tools/build-mac.sh -t [Filter]`, `docs/macos.md`; Spieldaten in `~/Games/startopia/app` |
| Setup, Portable-Zip, Release | `docs/installer.md`, `tools/release.ps1`, Text in `tools/release-notes.md` |
| Format, Lint, ASan, Leckprüfung | `pwsh -File tools/check.ps1 [-Full] [-All] [-Fix]`, läuft auch im Pre-Push-Hook |
| XP-Importe prüfen | `uv run --no-project python -I tools/xp_check.py .local/bin/startopia.exe` (ebenso `re-startopia-launcher.exe`) |
| Fortschritt | `progress/features.txt` pflegen, `tools/progress.py --record` nach vollem Testlauf |
| Icon neu zeichnen | `pwsh -File tools/make-icon.ps1` |

Gemeinsames Handbuch im Nachbarordner `../re-playbook` (`HANDBUCH.md`, `templates/`).
