# re-startopia

Eigene Engine für StarTopia (Mucky Foot, 2001) in C++. Sie liest die Original-Spieldaten und baut das Spiel nach: kein Code aus der Original-Exe, keine Original-DLLs. Stand: Exploration, noch keine Engine.

## Regeln

- Basisbranch `master`, nur eigene Dateien per Pfad committen (`git add <pfade>`). Keine Merge-Commits, kein Force-Push.
- `origin` pusht auf den eigenen Server und auf das öffentliche GitHub-Repo: jeder Push ist eine Veröffentlichung.
- Alles Eingecheckte ist öffentlich, auch diese Datei: keine Zugangsdaten, Rechnernamen, internen Adressen oder Benutzerpfade. Was nicht raus soll, liegt unter `.local/` oder in `CLAUDE.local.md`.
- Keine fremden Projekte oder Personen nennen und keinen Fremdcode übernehmen. Fremde Quellen nur lesen, Wissen in eigenen Worten.
- Nie einchecken: Spieldateien, entpackte Archive, Exes, DLLs, Speicherabbilder, Ghidra-Projekte, abgeschriebene Spieltexte.
- `docs/` auf Deutsch mit echten Umlauten, ohne Em-Dashes. README, LICENSE und NOTICE englisch. Belegt und vermutet trennen.
- Python nur über `uv run --no-project python -I`.
- Lange Such-, Analyse-, Build- und Parallelläufe nur in einem Windows-Job mit harter Grenze: `uv run tools/limited.py <Prozess-GB> <Gesamt-GB> <Sekunden> <Befehl>`, in Python `from guard import limit`.
- Prozesse nur über die eigene PID beenden, nie nach Namensmuster.
- Spieldaten liegen unter `.local/game/` im Hauptarbeitsbaum.

## Wo was liegt

| | |
|---|---|
| Exe, Daten, Weg | `docs/exploration.md` |
| Missionen: was wo passiert | `docs/levels.md` |
| Spielmechanik: Decks, Rassen, Gebäude, Handel, Kampf | `docs/mechanik.md` |
| Plan, Epic und Karten | `docs/plan.md` |
| Vermessen | `tools/exe_survey.py`, `tools/data_survey.py`, `tools/function_stats.py` |
| Test | `uv run tools/guard.py` |

Gemeinsames Handbuch im Nachbarordner `../re-playbook` (`HANDBUCH.md`, `templates/`).
