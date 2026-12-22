# Durchspielen: der Autopilot

Stand 2026-12-22. `startopia.exe -autopilot` spielt vom ersten Menü bis zum Siegbild der Mission 1 (Handbuch für
Nachbauten, Abschnitt 30). Weiter spielt er nicht. **Hilfen: keine.**

| Aufruf | Wirkung |
| --- | --- |
| `-autopilot` | sichtbar, im Tempo des Spiels, mit Ton; Esc beendet. Eingaben des Spielers zählen währenddessen nicht |
| `-autopilot -background` | verdeckt und stumm, so schnell es geht (rund 30 s), Ende mit Code 0 bei Sieg, sonst 1 |
| `-shot <datei.bmp>` dazu | schreibt das letzte Bild |

Der Testfall `autopilot_wins_mission_1` startet die Exe mit `-background`.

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
3017, gut acht Spielminuten. Kommt er zehn Spielminuten lang nicht weiter, endet der Lauf und nennt Runde, Stand des
Skripts und was in der Hand ist.

## Grenzen

- Er kennt nur, was Mission 1 braucht: die Räume, Kisten und Bewohner dieser Mission.
- Räume legt er an die erste Stelle, an die sie passen, von der nahen Wand her.
