# Mission 1: was sie braucht und was die Engine kann

Stand 2026-12-22. Denselben Weg mit den Eingaben eines Spielers geht der Autopilot ([durchspielen.md](durchspielen.md)). Grundlage ist das Skript `missions/01/mish01.txt` mit seinen Includes. Die Schritte nennen nur die
Bedingungen und Kommandos, keine Spieltexte. „Testlauf“ heißt `mission_1_is_won` (`tests/mission_test.cpp`): ein
Spieler, der nur tut, was die Oberfläche anbietet, gewinnt die Mission.

## Schritte

| Schritt | Bedingung im Skript | Braucht | Stand |
| --- | --- | --- | --- |
| 1 | Begrüßung, Kisten: zwei Scuzzer, Plan des Ports | Nachrichten, Kisten, Pufferspeicher | geht |
| 2 | Port steht | Blaupause, Scuzzer bauen | geht |
| 3 | Berth mit mindestens fünf Schlafplätzen | Plan freier Größe, Möbel | geht |
| 4 | Lavotron, Dine-o-Mat, Recharger | Zustrom der Salt Hogs | geht |
| 5 | Mehr als neun Salt Hogs | Ankünfte am Port | geht |
| 6 | Grundbauten stehen | Freigabe des Nachbarsegments, Schott öffnen | geht |
| 7 | Müll im neuen Segment, Recycler | Müll beamen, in den Recycler legen | geht, Ertrag angenommen |
| 8 | Vier Bewohner | Anheuern | geht |
| 9 | Händler | Handelsfenster, Kauf, Kiste landet im Segment | geht |
| 10 | Drei Technologiekisten, dann je zwei Dine-o-Mats, Lavotrons, Berths | Auspacken, Baumenü | geht |
| 11 | Mehr Besucher, Greys kommen | Ankünfte, Targ als fertige Bewohner | geht |
| 12 | Zwei Comsensoren | Plankisten | geht |
| 13 | Funkspruch, kranker Gast | Antwort mit Haken oder Kreuz, Krankheit | geht; dreimal Kreuz verliert (`mission_1_is_lost_by_declining`) |
| 14 | Krankenstation, Plan vom Händler | Raum mit Möbeln | geht |
| 15 | Ein Grey als Arzt, Heilung | Behandlung | geht, Dauer angenommen |
| 16 | Gewonnen | Siegbild, „Next Level“ | geht |

## Oberfläche

| Teil | Original-Grafik | Stand |
| --- | --- | --- |
| Energieanzeige, Deck-Tasten | `32osdnew5` | Anzeige geht, die Tasten tun nichts |
| V-Knopf, Glühbirne, Händlerzeichen | `32messages` | geht |
| Nachrichtenfenster mit Sprache | `32msgdisplay`, `data/Speech` | geht |
| Handelsfenster | `32trade` | Kaufen geht, Verkaufen fehlt |
| Baufenster, Baumenü | `32newmain` | Listen und Accept/Decline, vereinfacht |
| Alien-Fenster | `32panel01`, `32panel02` | Bild, Name, Bedürfnisse, Anheuern; Lebenslauf fehlt |
| Pufferspeicher | `Pattern Buffer Icons` | geht |
| Sieg und Niederlage | `Screens/pda.tga` | geht |

## Notruf

Die Antwort steht in der Variablen, die das Skript nennt: `yes` = 2, `no` = 1, `timed_out` = -1 (belegt: Exe
`0x4F4648` bis `0x4F466C`, dort meldet das Original die Wörter an). Eine Ablehnung schickt den Ruf noch zweimal, die
dritte beendet die Mission mit dem Niederlagenbild, „Quit“ führt in die Missionswahl. Läuft nur der letzte Ruf ab,
statt abgelehnt zu werden, verliert man laut Skript nicht: Es fragt dort allein nach `no`.

## Vereinfacht oder offen

- Möbel ohne Aufgabe in dieser Mission (Uhr, Projektor, Lampe) werden nicht angeboten.
- Nicht gemessen und deshalb angenommen: Energie je verwertetem Müll (500), Dauer einer Behandlung (20 s),
  Sterberate Kranker, Recycler arbeitet ab einem Salt Hog, Preis eines Plans gleich `CostToBuild`.
- Die Skriptkommandos `title`, `disallow`, `place_room` (nach dem Start), `exterior_graphics` und `clear` tun nichts.
- „Next Level“ führt in die Missionswahl.
- Gespeichert wird ein Spielstand je Mission, ohne Plätze und Namen.
