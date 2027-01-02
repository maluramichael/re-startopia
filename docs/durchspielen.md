# Durchspielen: der Autopilot

Stand 2026-12-22. `startopia.exe -autopilot` spielt vom ersten Menü bis zum Siegbild der Mission 1 (Handbuch für
Fan-Engines, Abschnitt 30), mit `-station <Ordner>` die Mission 2 bis 7 von ihrem Start an (Ordner `2`, `3`, `11`, `12`, `5`, `6`). Weiter spielt er nicht. **Hilfen: keine.**

| Aufruf | Wirkung |
| --- | --- |
| `-autopilot` | sichtbar, im Tempo des Spiels, mit Ton; Esc beendet. Eingaben des Spielers zählen währenddessen nicht |
| `-autopilot -background` | verdeckt und stumm, so schnell es geht (rund 30 s), Ende mit Code 0 bei Sieg, sonst 1 |
| `-shot <datei.bmp>` dazu | schreibt das letzte Bild |
| `-station <Ordner>` dazu | spielt die Mission dieses Ordners statt der Mission 1, ohne Menüs |
| `-showcase` | derselbe Lauf zum Zusehen: Fenster ohne Fokus, stumm, oben rechts der Schritt, die Zahl der Hilfen und das Tempo |
| `-showcase-window x,y,b,h` | Außenmaß des Fensters in echten Pixeln |
| `-showcase-speed 1..128` oder `max` | Zeitraffer; im Fenster verdoppeln und halbieren `+` und `-` |
| `-showcase-sound` | mit Ton, dann fest 1x; Meldungen bleiben stehen, bis die Sprache zu Ende ist |
| `-showcase-hold` | Fenster am Ende offen lassen, sonst endet das Programm zehn Sekunden nach dem Sieg |
| `-showcase-nomusic` | ohne Musik (Menüs, Missionen, Abspann, keine Filme), Effekte und Sprache bleiben; für Videos |
| `-showcase-record <datei.mp4>` | Video des Laufs: unsichtbar, 1920x1080, 24 Bilder je Sekunde, mit Ton, braucht `ffmpeg` im PATH und eine Grafikkarte |

`-showcase` und `-showcase-record` lesen und schreiben keine `startopia.ini`. Im Video bleiben Meldungen bei 1x ebenso
stehen, bis die Sprache zu Ende ist; der Lauf zur Mission 1 wird dadurch länger (rund 15 statt 11 Spielminuten) und
gewinnt trotzdem. `-showcase-speed` über 1 lässt im Video Bilder aus, die Sprache wird dann abgeschnitten. Der Mischer
läuft dabei ohne Tongerät und mit halber Lautstärke. Videos für YouTube werden mit `-showcase-nomusic` aufgenommen, sie
haben nur Sprache und Effekte.

Die Testfälle `autopilot_wins_mission_1` bis `autopilot_wins_mission_7` starten die Exe mit `-background`. Scheitert
ein Lauf, zeigt der Test den Startwert des Bodens und die letzten 20 Zeilen des Spiels. Den Startwert nennt der
Autopilot zu Beginn (`autopilot: level seed N`); mit der Umgebungsvariable `STARTOPIA_SEED=N` läuft derselbe Lauf noch
einmal. Ohne die Variable kommt der Startwert aus der Uhr, jeder Lauf ist also ein anderer: eine Änderung am
Autopiloten oder an der Simulation gehört über viele Startwerte geprüft, nicht über einen Lauf.

## Was er darf

Er bekommt Menü und Station nur lesend (`const`) und antwortet mit Zeiger, linker und rechter Taste, getippten Zeichen
und gehaltenen Kameratasten. Die Eingaben laufen durch dieselben Funktionen wie die des Fensters. Einen Ort auf dem
Boden findet er über dieselbe Rechnung, mit der das Spiel einen Klick deutet (`pick`), und schiebt die Kamera mit den
Pfeiltasten, bis der Ort im Bild ist.

Seine Uhr sind die Bilder (24 je Sekunde), nicht die Uhr des Rechners: derselbe Lauf gibt dieselben Klicks in
derselben Runde. Ohne `-res` ist das Fenster 1280x720 groß.

## Weg

Der Weg folgt dem Missionsskript, Schritt für Schritt in [mission1.md](mission1.md). Er reagiert auf das, was da ist
(Meldung, Kiste, Plan, Angebot des Händlers, Besucher), statt eine feste Folge abzuspielen. Bei Sieg ist er bei Runde
2882, acht Spielminuten. Kommt er zehn Spielminuten lang nicht weiter, endet der Lauf und nennt Runde, Stand des
Skripts und was in der Hand ist.

In Mission 2 baut er fünf Krankenstationen mit je einem Diagnosegerät und drei Warteplätzen, dazu fünf Lavotrons, drei
Automaten und drei Kojen, stellt acht Greys ein, nimmt jeden Notruf an, legt Medizinkisten auf die Krankenstationen
und kauft beim Händler nichts. Liegt der Plan des Medikamentenspenders vor, stellt er in jede neue Station einen. Bei
Sieg ist er bei Runde 10608, gut 29 Spielminuten.

In Mission 3 baut er nur, was aus Kisten kommt, dazu die Fabrik, deren Plan er beim Händler kauft. Er stellt einen
Targ für den Comsensor und vier Salthogs für die Fabrik ein, bestellt dort Luxusgüter, kauft Waren unter vier Fünfteln
ihres Preises, verkauft zum vollen Preis oder darüber und, sobald der Bestand für das Ziel reicht, zu jedem Preis. Den
Kredit nimmt er an, wenn er angeboten wird. Bei Sieg ist er bei Runde 10045, knapp 28 Spielminuten.

## Grenzen

- Er kennt nur, was die Missionen 1 bis 3 brauchen: deren Räume, Kisten und Bewohner.
- Räume legt er an die erste Stelle, an die sie passen, von der nahen Wand her.
