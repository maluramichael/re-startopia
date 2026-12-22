# Durchspielen: der Autopilot

Stand 2026-12-22. `startopia.exe -autopilot` spielt vom ersten Menü bis zum Siegbild der Mission 1 (Handbuch für
Nachbauten, Abschnitt 30), mit `-station 2` die Mission 2 von ihrem Start an. Weiter spielt er nicht. **Hilfen: keine.**

| Aufruf | Wirkung |
| --- | --- |
| `-autopilot` | sichtbar, im Tempo des Spiels, mit Ton; Esc beendet. Eingaben des Spielers zählen währenddessen nicht |
| `-autopilot -background` | verdeckt und stumm, so schnell es geht (rund 30 s), Ende mit Code 0 bei Sieg, sonst 1 |
| `-shot <datei.bmp>` dazu | schreibt das letzte Bild |
| `-station 2` dazu | spielt Mission 2 statt der Mission 1, ohne Menüs |

Die Testfälle `autopilot_wins_mission_1` und `autopilot_wins_mission_2` starten die Exe mit `-background`.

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

In Mission 2 baut er fünf Krankenstationen mit je einem Medidroiden und drei Warteplätzen, dazu fünf Lavotrons, drei
Automaten und drei Kojen, stellt acht Greys ein, nimmt jeden Notruf an, legt Medizinkisten auf die Krankenstationen
und kauft beim Händler nichts. Bei Sieg ist er bei Runde 10347, knapp 29 Spielminuten.

## Grenzen

- Er kennt nur, was die Missionen 1 und 2 brauchen: deren Räume, Kisten und Bewohner.
- Räume legt er an die erste Stelle, an die sie passen, von der nahen Wand her.
