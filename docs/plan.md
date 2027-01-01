# Plan

## Weg

Eigene Engine, die die Daten einer eigenen Installation liest. Kein Code aus der Exe, keine Hooks in der Engine. Die Exe wird nur gelesen: je Verhalten die Stelle suchen, verstehen, neu schreiben. Messwerte dazu in `docs/exploration.md`.

## Entscheidungen

| Thema | Entscheidung | Warum |
| --- | --- | --- |
| Sprache, Ziel | C++17, CMake, Win32, `v141_xp` | Playbook Abschnitt 1: alle unsere Engines laufen ab XP |
| Gemeinsamer Code | anvil, fester Tag | Abschnitt 27 |
| Renderer | Direct3D 9 mit Software-Rückfall | Abschnitt 3, das Spiel ist echtes 3D |
| Daten | Originaldateien direkt lesen, keine Umwandlung | 586 MB, offene Formate oder Klartext |
| Orakel | Original nativ auf verstecktem Desktop, Bilder aus dem Prozess | Abschnitt 24 |
| Filme | eigener Bink-Decoder nach Formatbeschreibung (wiki.multimedia.cx) und dem gelesenen FFmpeg-Quelltext, ohne Fremdcode; ffmpeg ist der Prüfmaßstab | Abschnitt 25 |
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

Angelegt sind das Epic für M1 (STP-5305) mit den Schritten 1 bis 3 und STP-5342 bis STP-5345 (Schritte 4 bis 7) sowie das Epic für M2 (STP-5309) mit STP-5346 (Spielstände und Mission 2). Alle sind nacheinander gesperrt. Stand 2026-12-22: Mission 2 ist spielbar, die Tests `mission_2_is_won` und `autopilot_wins_mission_2` gewinnen sie.

Schritt 4 ist für eine Sitzung zu groß und in STP-5305 zerlegt, wieder nacheinander gesperrt:

| Karte | Inhalt |
| --- | --- |
| STP-5360 | Stationsgeometrie der Mission 1, kopflos gezeichnet |
| STP-5361 | Kamera und 3D-Szene, das Menü führt in die Station |
| STP-5362 | animierte Modelle |
| STP-5363 | Menühimmel und Station in 3D |
| STP-5342 | Abschluss: Bildvergleich gegen das Orakel an festen Kamerapunkten |

Schritt 5 (STP-5343) ist ebenso zerlegt, nacheinander gesperrt. Danach prüft STP-5343 seine Abnahmekriterien selbst, erst dann ist Schritt 6 frei. Geprüft am 2026-12-20: der Test `station_mission_1_crates_become_rooms` baut die Grundräume per Klick aus den Spieldaten, stellt ein Schwein ein und sieht es Lavatron, Dine-O-Mat und Koje benutzen, die Scuzzer laden am Recharger.

| Karte | Inhalt |
| --- | --- |
| STP-5412 | Spielrunden, Weltzustand, Energie (kopflos) |
| STP-5413 | Kisten, Puffer, feste Räume mit Blaupause |
| STP-5414 | skalierbare Räume und Möbel (Koje mit fünf Betten) |
| STP-5415 | Scuzzer: bauen, tragen, reparieren, putzen |
| STP-5416 | Besucher und Bewohner mit Bedürfnissen, einstellen und entlassen |

Schritt 6 (STP-5344) ist ebenso zerlegt, nacheinander gesperrt. Jede Karte verlängert denselben kopflosen Autopiloten, der nur mit den Mitteln eines Spielers spielt.

| Karte | Inhalt |
| --- | --- |
| STP-5486 | Skript-Interpreter, Ziele und Meldungen von VAL, Eröffnung bis zehn Salt Hogs |
| STP-5487 | zweites Segment, Müll, Recycler, einstellen |
| STP-5488 | Händlerschiff, Technologiekisten, zweite Einrichtungen |
| STP-5489 | Greys, Targs, Comsensoren, Notruf mit Annehmen oder Ablehnen |
| STP-5344 | zum Schluss: Krankenstation, Sieg und Niederlage, Speichern und Laden, Abnahme |

Angelegt sind drei weitere Kinder in STP-5309 (STP-5349: Missionen 3 bis 5, STP-5350: Missionen 6 und 7, STP-5351: Missionen 8 bis 10), nacheinander gesperrt hinter STP-5346, sowie die Epics für M3 (STP-5352) und M4 (STP-5353). Epics lassen sich nicht sperren, die Reihenfolge ergibt sich aus ihren Kindkarten.

STP-5351 (Missionen 8 bis 10) ist in STP-5309 zerlegt, nacheinander gesperrt:

| Karte | Inhalt |
| --- | --- |
| STP-6288 | Sterntempel, Zedem-Mönche, Büßer und Aufstiegsritual |
| STP-6289 | Mission 8 gewinnbar, Gegner mit eigenem Tempel, Autopilot |
| STP-6290 | Mission 9: Skript lädt, Pacht, drei Gegner, Autopilot |
| STP-6291 | Mission 10 und die Kampagne von 1 bis 10 mit einem Profil |

Die Modi von M3 sind bereits in STP-5352 in Karten zerlegt.

## Offen

- Bodenverzierungen des Originals liegen in jedem Lauf anders, Quelle des Zufalls offen (`docs/oracle.md`). Stört Bildvergleiche ab Schritt 4.
- `.ttx`, `.fff`, `.ish`, `.tfb`: klären, wenn ein Schritt sie braucht.
- Spielstände und Netzprotokoll des Originals: nicht angesehen.
