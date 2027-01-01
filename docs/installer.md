# Setup und Release

Stand: 22.12.2026. Vorlage: re-playbook, Handbuch Kapitel 12, und das Setup von re-silver.

## Was das Setup tut

`re-startopia-setup.exe` (Quellen in `setup/`) ist ein Win32-Programm mit einem Dialog, gebaut wie die Engine (v141_xp, statische Runtime, Subsystem 5.01, Manifest `asInvoker`). Es enthält `startopia.exe`, den Launcher, `LICENSE`, `NOTICE` und die Lizenz der Launcher-Schriften (`OFL.txt`) als `RCDATA`, keine Spieldateien.

1. **Spielordner finden:** zuerst die letzte Wahl (`game` in der `startopia.ini` der Installation, dann `GameDir` im eigenen Apps-Eintrag), dann GOG (`HKLM\SOFTWARE\GOG.com\Games\1207659100`, Wert `path`), dann Steam (`HKLM\...\Uninstall\Steam App 243040`, Wert `InstallLocation`, 64-Bit-Sicht), sonst "Browse...". Die beiden Händler-Schlüssel liest `shop_game` in `setup/game_check.cpp`, auch für den Launcher: ist kein Ordner gespeichert und liegt kein Spiel neben ihm, trägt er den Ordner ein.
2. **Daten prüfen** (`game_files` in `setup/game_check.cpp`, auch für den Launcher): sechs Dateien, die die Engine für Menü und Mission 1 liest, müssen da und nicht leer sein. Kein Hash: die Engine liest nur Daten, `startopia.exe` des Originals ist ihr egal.
3. **Installieren** nach `%LOCALAPPDATA%\Programs\re-startopia` (oder in den gewählten Ordner): Programme, Lizenzdateien, Kopie des Setups, `startopia.ini` mit dem Spielordner (andere Zeilen bleiben), Verknüpfung "RE Startopia" auf den Launcher im Startmenü und auf Wunsch auf dem Desktop, Apps-Eintrag unter `HKCU`. Ein Zielordner mit `data` wird abgelehnt, sonst würde die `startopia.exe` des Originals überschrieben.
4. **Deinstallieren** (Knopf oder Apps-Eintrag): Programme, Lizenzdateien, `startopia.log`, Verknüpfungen und Apps-Eintrag weg. `startopia.ini` bleibt, dann bleibt auch der Ordner; Profile und Spielstände unter `%APPDATA%\re-startopia` fasst das Setup nicht an. Die laufende Setup-Kopie löscht ein verstecktes `cmd`, gestartet erst nach der letzten Meldung.

Ohne Fenster: `/S /game <ordner> [/dir <ziel>] [/desktop]` und `/S /uninstall`. Exitcodes 0 ok, 1 Fehler, 3 kein StarTopia im Ordner. Protokoll: `%TEMP%\re-startopia-setup.log`.

Für Tests: `/testroot <ordner>` legt Programm, Startmenü, Desktop und Apps-Eintrag unter den Ordner bzw. `HKCU\Software\re-startopia-test\<Hash des Ordners>` (jeder Checkout hat seinen eigenen, parallele Testläufe stören sich nicht), `/shot <bmp>` zeichnet das Fenster außerhalb aller Bildschirme.

## Portable Zip

`tools/build.py` packt `re-startopia-<version>-portable.zip`: ein Ordner mit Engine, Launcher, `LICENSE.txt`, `NOTICE.txt`, `OFL.txt` und `README.txt` (`setup/portable-readme.txt`), dazu der leere Ordner `user`: liegt er neben dem Programm, landen Profile und Spielstände dort statt in `%APPDATA%\re-startopia`. Keine Registry, kein Startmenü.

## Release

`uv run --no-project python -I tools/release.py x.y.z` setzt auf `origin/master` das Tag und pusht es, sobald der Build auf GitHub grün ist und alle drei Downloads vorliegen. `.github/workflows/build.yml` baut aus diesem Stand und legt das GitHub-Release mit Setup, Zip, Linux-Archiv, `LICENSE` und `NOTICE` an, Text aus `tools/release-notes.md` (vor jedem Release neu schreiben).

## Belegt und nicht belegt

- `tests/setup_test.cpp`: `setup_installs_and_removes` (ohne Spieldaten, auch in der CI) und `setup_installation_reaches_the_first_mission` (mit Spieldaten: installieren, über den installierten Launcher starten, der Autopilot gewinnt Mission 1, deinstallieren).
- Die GOG-Nummer steht in der GOG-API (`api.gog.com/products/1207659100`). Ein Registry-Eintrag von GOG oder Steam für StarTopia wurde nicht gesehen: die Spieldaten hier sind mit innoextract entpackt.
- Ordneraufbau: im Build-Manifest der GOG-Version (`content-system.gog.com`, Build 5091) liegen `data` und `missions` direkt im Installationsordner. Für Steam ist nur belegt, dass `Startopia.exe` direkt im Ordner `Startopia` liegt (App-Info von 243040); dass `data` daneben liegt, ist eine Annahme. Die Suche prüft die Dateien, ein anderer Aufbau führt nur zu "Browse...".
- Nicht geprüft: XP-Lauf (nur `tools/xp_check.py`), Windows mit Steam-Installation, Steam Deck.
