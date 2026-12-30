# Spielmechanik: Sandbox, Tutorial, Mehrspieler

## Sandbox, Tutorial, Mehrspieler

### Sandbox

Die Sandbox ist der Missionsordner 98 (belegt, Exe `0x4BB9A0`). „Sandbox“ im Hauptmenü führt direkt auf die Seite mit den Regeln (belegt, Original im Orakel). Zeilen, Vorgaben und Werte aus der Exe (`0x4BA4F0` bis `0x4BAF91`, belegt):

| Zeile | Auswahl | Vorgabe |
| --- | --- | --- |
| Krieg zwischen Spielern | an, aus | an |
| Zeitlimit (Minuten) | 30 bis 600 in Schritten von 15 | aus, 315 |
| Sieg nach Punkten | 200000 bis 5000000 in Schritten von 100000 | aus, 2600000 |
| Sieg nach Forschung | 1 bis 65 Entdeckungen | aus, 33 |
| Sieg nach Gebiet | 4 bis 48 Segmentdecks | aus, 26 |
| Sieg nach Energie | 200000 bis 1000000 in Schritten von 50000 | aus, 600000 |
| Nötige Siegbedingungen | alle, eine, zwei, drei | alle |
| Energie | 200000, 100000, 50000 (Startenergie und Fassung je Sammler) | 100000 |
| Computerspieler | keiner bis drei | keiner |
| Forschung | langsam, mittel, schnell, sofort (Faktor 0,5, 1, 2; sofort: alles bekannt) | mittel |
| Wirtschaft, Besucher, Bewohner | leicht, mittel, schwer | mittel |
| Sonneneruptionen, Meteore, Sternbeben, Spione | nie, selten, mittel, häufig | mittel |

- Das Skript liest die Regeln als `OPT_...` und bindet damit Dateien ein: `{missions\00\EconomyEasy.txt|OPT_ECONOMY=0}`. Die Schwierigkeit lädt Dateien der Ordner 90 und 91 (Wirtschaft) und 90 bis 93 (Stimmungen von Besuchern und Bewohnern). (belegt, Spieldateien)
- Punkte: Energie + 1000 je Person + 20000 je Entdeckung und je dazugekauftem Segment. (Exe `0x4F4260`; dass nur die dazugekauften zählen, ist vermutet)
- Forschungsgeschwindigkeit: ein Arbeitsschritt im Labor zählt 0,5 (Slow), 1 (Moderate) oder 2 (Fast), abgeschnitten; bei „sofort“ ist alles bekannt und Verbesserungen zählen 1. (belegt, Exe `0x43DB70`)
- Zeitlimit: eine Minute sind 360 Runden, danach Ende mit Punktestand. (belegt, Exe `0x4ADD40`)
- Computerspieler: so viele wie gewählt, höchstens `AI_PLAYERS` (3) der Tuningwerte, mit den Skripten `mish98-2.txt` bis `mish98-4.txt`; Start in den Segmenten `PLAYER_<n>_SEGMENT` (4, 8, 12). `UNLOCK_ALL_SEGS` gibt jedem jedes Segment zum Kauf. (belegt, Exe `0x4BB9A0`, `0x4FAC80`, Spieldateien)
- Krieg aus: niemand kann Krieg erklären (`LEVELOPT_DECLARE_WAR`, Exe `0x4DDC10`). (belegt)
- `place_peep spy ... enemies` setzt in die Station jedes Kriegsgegners des Absenders einen Agenten; `enemy_count` zählt die Kriegsgegner. (belegt, Exe `0x435320`, `0x4F5170`)
- Am Ende des Zeitlimits gewinnt der höchste Punktestand (Exe `0x4F4100`); Gleichstand für den Menschen ist vermutet.

Einstellungen laut Handbuch (einfach): Anzahl KI-Spieler, Eroberung an/aus, Forschungsdauer, Startenergie, Anspruch der Besucher, Anspruch der Bewohner, Häufigkeit von Sonneneruptionen, Meteoren, Sternbeben und Spionen.

- Siegbedingungen einstellbar oder keine. (einfach) Das Handbuch listet für Sandbox keine; vermutlich per Patch ergänzt (nicht geprüft).
- Schwierigkeit Leicht, Mittel, Schwer (einfach):

| Wert | Leicht | Mittel | Schwer |
|---|---|---|---|
| Recyclingwert | = Kosten | 1/4 | 1/10 |
| Fabrik-Energieanteil bzw. Zeitfaktor | 20 % | 25 % | 50 % |
| Basiskosten | 75 % | 75 % | 85 % |
| Anheuern | -40 % | normal | x2 |
| Segment öffnen (E) | 10000 | 10000 | 15000 |
| Scuzzer laden (E) | 100 | 200 | 300 |
| Verbrecher stiehlt (E) | 10 | 100 | 500 |
| Booster je 30 s (E) | 15 | 25 | 50 |
| Portionen je Kiste (Dine-o-Mat) | 40 | 30 | 20 |

### Tutorials

| Nr. | Titel | Inhalt |
|---|---|---|
| 1 | Building and Beaming | Maus, Kamera, Puffer, Meldungen, Kisten auspacken, Räume platzieren |
| 2 | Advanced Building and Aliens | Geräte, skalierbare Räume, Möbel, Raum bearbeiten, Segment öffnen, Alien-Fenster |
| 3 | Cargo and Trading | Frachtraum, Handel mit Schiff, Verderb, Scuzzer als Träger |
| 4 | Biodeck Basics | Höhe, Wasser, Feuchte, Temperatur, Pinselgröße, Sperre |
| 5 | Combat and Conquest | Kämpfer, Sammelpunkte, Zielen, Feind setzen, Schott aufbrechen, Schloss erobern |

Titel (einfach). Inhalte (einfach).

### Mehrspieler

- LAN (TCP/IP oder IPX) und Internet über GameSpy. (doppelt)
- Bis zu 4 Spieler. (einfach) Das Handbuch nennt nur ein einstellbares Maximum für menschliche oder KI-Spieler.
- Spiel anlegen: Name, Maximalzahl, Passwort. Chat. (einfach)
- Einstellungen: KI-Ersatz für fehlende Menschen, Spielersymbol, Siege nach Energie, Segmenten, Forschung oder Punkten, dazu alle Sandbox-Regler. (einfach)
- Punkte: 1 E = 1, Entdeckung = 20000, Segment = 20000, Alien = 1000. (einfach)
- Mehrere Siegbedingungen gelten gemeinsam, alle müssen erfüllt sein. (einfach) Ob ein Patch die Anzahl der nötigen Bedingungen einstellbar macht, ist offen.
- Bündnisse, Angriffe, Spionage, Sabotage. (doppelt)
- Versteigern von Waren aus dem Frachtraum-Menü. (einfach)
