# Sound

## Ton im Spiel

`platform/audio` hat ein Ausgabegerät und mischt selbst (`platform/mixer.h`), jede Stimme mit eigener Lautstärke. `waveOutSetVolume` taugt dafür nicht: es stellt die Lautstärke des ganzen Programms (am 2026-12-24 mit zwei offenen Geräten geprüft). Was in einer Mission zu hören ist, entscheidet `world/soundscape` ohne Ton und ohne Dateien, `app/station_sound` liest und spielt es.

Belegt aus der Exe (`Sound::UpdateMusic`, `0x4FE820`):
- **Musik je Deck** aus `data/sfx/music/music.txt` (`deck0` Sub, `deck1` Mitte, `deck2` Biodeck): zufällig, nie zweimal dasselbe Stück hintereinander, nicht wiederholt; alle 5 s wird nachgesehen, ob es zu Ende ist. Kein Überblenden, ein Wechsel schneidet hart.
- Jedes Deck merkt sich die Stelle, an der es verlassen wurde, und setzt dort fort, abgerundet auf 10 s (so weit auseinander liegen die Sprungmarken der `.TFB`).
- **Draußen** läuft `outside.TFA` in Schleife: auf dem Biodeck, wenn die Kamera den Kreis um y 4096, Höhe 200 mit Radius 4127,5 verlässt, und in der Außenansicht.
- **Geräusche** (`data/sfx/hi/sfx/ambience`): je Deck Grundbrummen, Gedränge (`BUSTLE`) und Lüftung (`SHIPAMB2LOOP`, `AIRCONAMB1`), dazu alle 5 s ein zufälliger Effekt, immer nur einer. Gedränge ist unten laut (voll bis Kamerahöhe 1020, ab 1825 still), Lüftung und Effekte oben (still bis 675, voll ab 1825).

Gemessen an zwei Aufnahmen des Originals (YouTube `pZkBA4n4D2Y`, `A0jjxHdDDcw`, Kreuzkorrelation mit den Spieldateien): `AmbTech1`, `AmbTech4` und `XxxTech22k` laufen auf dem Sub-Deck, ebenso Grundbrummen und Effekte; die Musik liegt bei 0,2 bis 0,25 der Lautstärke der Bedientöne. Daher `kMusicVolume` 0,25, in Menü und Mission.

Vermutet: Ein- und Ausblenden der Geräusche in 0,4 s (das Original zählt Schleifendurchläufe).

**Biodeck** (`Sound::UpdateBioDeckBustle`, `0x4FF300`): beim Grundbrummen liegen neun Klimaschichten (`COLDDRY` bis `hotwet`, Reihenfolge wie die neun Bodentexturen) und `WATER`, je nach dem Fleck, auf den die Kamera schaut.
- Jede Schicht, von deren Klima der Fleck etwas hat (Punktzahl der Bodentextur über 0), spielt gleich laut.
- Wasser kommt ab Tiefe 50 (`SOUND_WATER_FADEIN_MIN_DEPTH`) und ist bei 400 voll, die Klimaschichten gehen um denselben Anteil zurück. Steht Wasser auf dem Land, zählt der Fleck auf seiner Oberfläche.
- Der Abstand vom Hörer (bis `EARS_IN_FRONT_OF_NOSE` = 3000 vor der Kamera) zum Land macht beide leiser: bis 150 voll, ab 300 auf 0,2, dazwischen steigt der Wert wieder von 0,2 auf 1, so auch im Original. Ab 30000 oder ohne Land im Blick ist nichts davon zu hören.

Abweichungen: Über tiefem Wasser lässt das Original die Klimaschichten so stehen, wie sie waren, hier verstummen sie. Den Abstand nimmt das Original vom Land unter dem Mauszeiger (vermutet aus der Strahlprüfung `0x645B00`), hier von dem in der Bildmitte.
