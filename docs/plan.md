# Plan

## Weg

Eigene Engine, die die Daten einer eigenen Installation liest. Kein Code aus der Exe, keine Hooks in der Engine. Die Exe wird nur gelesen: je Verhalten die Stelle suchen, verstehen, neu schreiben. Messwerte dazu in `docs/exploration.md`.

## Entscheidungen

| Thema | Entscheidung | Warum |
| --- | --- | --- |
| Sprache, Ziel | C++17, CMake, Win32, `v141_xp` | Playbook Abschnitt 1: alle Nachbauten laufen ab XP |
| Gemeinsamer Code | anvil, fester Tag | Abschnitt 27 |
| Renderer | Direct3D 9 mit Software-Rückfall | Abschnitt 3, das Spiel ist echtes 3D |
| Daten | Originaldateien direkt lesen, keine Umwandlung | 586 MB, offene Formate oder Klartext |
| Orakel | Original nativ auf verstecktem Desktop, Bilder aus dem Prozess | Abschnitt 24 |
| Filme | eigener Bink-Decoder, ffmpeg nur als Prüfmaßstab | Abschnitt 25 |
| Reihenfolge | Slice in Spielreihenfolge | Abschnitt 23 |

## Meilensteine (je ein Epic)

| Meilenstein | Fertig heißt |
| --- | --- |
| M1: Start bis Ende Mission 1 | Start ohne Argumente, Menü, Profil, Mission 1 spielbar bis Sieg oder Niederlage, ein Autopilot spielt sie durch |
| M2: Kampagne | Missionen 2 bis 10 in Menüreihenfolge (`docs/levels.md`), Spielstände, Gegner-KI, Kampf |
| M3: Übrige Modi | Tutorials, Sandbox, Mehrspieler |
| M4: Moderne Version | Launcher, Setup, CI, Release, freie Auflösung, moderne Steuerung |

## Schritte in M1

| Schritt | Inhalt | Prüfkriterium |
| --- | --- | --- |
| 1 Gerüst und Formate | `engine/`, `app/`, `tests/`, anvil, Fenster, Hintergrundmodus, Icon, `progress/features.txt` mit allen Funktionen des Spiels; Leser für DDS, Textdateien, SSM | Test liest jede `.ddt`, `.ssm` und `.txt` der Installation ohne Fehler; `-shot` zeigt eine Textur |
| 2 Orakel | Original unsichtbar und stumm starten, Bilder aus dem Spiel, Szenario als Textdatei | zwei Läufe mit gleichem Szenario liefern gleiche Standbilder |
| 3 Start bis Menü | Logos, Hauptmenü, Profil, Missionswahl, Schriften, Texte, Töne (TFA) | Menübilder gegen das Orakel |
| 4 Station sehen | erstes Segment der Mission 1, Kamera, Modelle mit Animation | Bild gegen Orakel an festen Kamerapunkten |
| 5 Bauen und Bewohner | Kisten auspacken, Räume bauen, Droiden, Bewohner mit Bedürfnissen, Energie | Test baut und betreibt die Grundräume kopflos |
| 6 Mission 1 | Skript-Interpreter, Ziele, Meldungen, Sieg und Niederlage, Speichern | Autopilot gewinnt Mission 1 ohne Eingriffe |
| 7 Vorspann | Logos und Filme (Bink) mit eigenem Decoder, Schalter "Filme überspringen" | Bilder und Ton gegen ffmpeg |

Schritt 7 steht im Spiel vorn, wird aber zuletzt gebaut, weil Filme überspringbar sind.

## Karten

Angelegt sind das Epic für M1 mit den Schritten 1 bis 3 als Kinder (nacheinander gesperrt) und das Epic für M2.

**Noch ohne Karte: Schritte 4 bis 7, die Zerlegung von M2 und die Epics für M3 und M4.** Die Sitzung von Schritt 3 legt sie vor ihrem Abschluss an, jedes Kind durch das vorige gesperrt, mit Warum, Was gebaut wird, Prüfkriterien und Grenzen aus den Tabellen oben und aus `docs/levels.md` und `docs/mechanik.md`. Lässt das Board nicht alle zu, nennt die letzte angelegte Karte den Rest, und deren Sitzung legt ihn an.

## Offen

- Läuft die Eingabeschleife des Originals auf einem versteckten Desktop? Klärt Schritt 2.
- Takt der Spiellogik (fest oder an die Bildrate gekoppelt): Schritt 2 misst.
- `.ttx`, `.fff`, `.ish`, `.tfb`: klären, wenn ein Schritt sie braucht.
- Spielstände und Netzprotokoll des Originals: nicht angesehen.
