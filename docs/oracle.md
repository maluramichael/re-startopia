# Orakel

Das Original läuft unsichtbar und stumm, nimmt Eingaben aus einer Textdatei und liefert Bilder aus dem Spiel. Jeder spätere Schritt der Engine wird dagegen verglichen. Stand 18.12.2026, geprüft unter Windows 11 mit der Exe 1.01.

## Einrichten

1. Installation wie gewohnt unter `.local/game/app` (dort wird nie geschrieben).
2. Aus dem offiziellen Release von dgVoodoo 2 die Dateien `MS/x86/DDraw.dll` und `MS/x86/D3DImm.dll` nach `.local/oracle/wrapper/` legen. Geprüft mit Dateiversion 4.7.1.3000. Ohne diesen Ersatz würde DirectDraw den Bildschirm umschalten, der Lauf bricht dann ab.
3. Visual Studio mit C++ für x86: `run.py` baut Runner und Haken selbst.

## Benutzen

```powershell
uv run --no-project python -I tools/oracle/run.py tools/oracle/scenarios/mission1.txt --out .local/oracle/runs/a --seconds 200
uv run --no-project python -I tools/oracle/run.py tools/oracle/scenarios/mission1.txt --out .local/oracle/runs/b --seconds 200
uv run --no-project python -I tools/oracle_compare.py .local/oracle/runs/a .local/oracle/runs/b --masks tools/oracle/masks.txt
```

- Gespielt wird in der Kopie `.local/oracle/game`, die vor jedem Lauf auf den Stand der Installation zurückgesetzt wird. `-Keep` lässt Profile und Spielstände stehen.
- Die Schritte eines Szenarios stehen im Kopf von `tools/oracle/runner.cpp`.
- `oracle_compare.py` meldet je Bild den Anteil abweichender Pixel (ein Kanal um mehr als 24 daneben), über 1 % ist Exitcode 1. Die abweichenden 32-px-Zellen dienen zum Schreiben neuer Masken.
- Es läuft immer nur ein Spiel. Bilder bleiben unter `.local/`, sie gehören nicht ins Repo.

`scenarios/menu.txt` fährt nur die Menüs ab (Profil anlegen, Hauptmenü, Missionswahl) und liefert die Vorlagen für die Prüfpunkte in `tests/front_end_test.cpp`; `scenarios/saves.txt` dasselbe für Save, Load und ihre Nachfragen (rund 7 Minuten, `-Seconds 560`). Eigene Bilder mit denselben Namen schreibt der Testlauf mit `STARTOPIA_SHOTS=<Ordner>`; in `masks.txt` sind Teile des Avatars ausgenommen, an denen Licht und Kanten noch abweichen (der Grund steht dort).

## Speicher lesen

`dump <name>` schreibt die beschreibbaren Abschnitte der Exe. Was auf dem Heap liegt, holt `peek <name> <Adresse>,<Bytes>` (beides hex): der Block, auf den der Zeiger an dieser Adresse zeigt. `scenarios/energy.txt` liest so das Energiekonto des Spielers (Zeiger bei `0x9B4CD4`).

## Station: Kamerapunkte

`scenarios/camera.txt` fotografiert Mission 1 an festen Kamerapunkten (Tasten bis zum Anschlag). Der Testlauf zeichnet dieselben Punkte nach `<Ordner>/camera`:

```powershell
uv run --no-project python -I tools/oracle/run.py tools/oracle/scenarios/camera.txt --out .local/oracle/runs/camera --seconds 200
$env:STARTOPIA_SHOTS = "$PWD\.local\shots"; New-Item -ItemType Directory -Force $env:STARTOPIA_SHOTS; uv run --no-project python -I tools/build.py
uv run --no-project python -I tools/oracle_compare.py .local/shots/camera .local/oracle/runs/camera --masks tools/oracle/masks.txt
```

- Stand 19.12.2026: `start`, `wheel`, `right`, `left`, `highest`, `far`, `near` und `lowest` liegen bei 0,00 bis 0,67 % abweichenden Pixeln. Die Bilder des Laufs ohne Gegenstück (Menüs, `edge`) meldet der Vergleich als `missing`.
- Der Test stellt das ganze Bild zusammen wie das Spiel, mit Oberfläche, Mauszeiger in der Mitte, Beschriftung und Marken. Maskiert ist nur, was in anderer Phase ist: das Banner, die Plasmakugel mit ihren Blitzen und der Ring am Knoten.
- Der Boden wird Pixel für Pixel verglichen: Die Engine legt und dreht die Kacheln wie das Original (`world/floor.cpp`, [engine/station.md](engine/station.md#floor)). `oracle_compare.py` kann ein Rechteck weiterhin als `blocks` über Mittelwerte vergleichen.

`trace <name>` schreibt alle Direct3D-7-Aufrufe eines Bildes als Text (Lichter, Zustände, Matrizen, Ecken mit Farbe und Texturkoordinaten). Jede benutzte Textur liegt einmal als `<Datei>.<Adresse>.raw` daneben (Kopfzeile `Breite Höhe FourCC Bits`, dann die Bytes der Oberfläche), so lässt sich ihr Name über den Vergleich mit den DDS-Dateien bestimmen. Daher stammen die Lichtregeln und die Effekte in [engine/station.md](engine/station.md) und die Startposition in [camera.md](camera.md).

Station von außen: Mission 1 sperrt das Biodeck. In einer **Kopie** der Installation die Zeile `disallow decks bio_deck` aus `missions/01/mish01.txt` streichen, dann führt im Szenario `click 64 45` (Knopf "Jump to Biodeck") dorthin. Zurück und hoch gehalten, zeigt die Kamera die Station von außen. Die Kopie aus der sauberen Installation ziehen, nicht aus der des Orakels: deren Profil fragt nach dem Überschreiben.

## Schutz

- Eigener, versteckter Desktop. Ein Wächter auf dem sichtbaren Desktop bricht ab, sobald das Spiel dort ein Fenster zeigt, den Vordergrund nimmt, den Bildmodus ändert, eine Audiositzung öffnet oder ein Tonmodul lädt.
- Job-Objekt: 1 GB Speicher (gemessen rund 600 MB), ein Prozess, keine Anzeigeänderung, Zeitlimit.
- Ohne geladene Haken startet das Spiel nicht.
- Erstes Bild: Es muss die Größe des Spiels haben und zu mindestens 95 % dem Ladebildschirm aus den Spieldaten gleichen (`data/Screens/loading screen.tga`). Sonst endet der Lauf mit Exitcode 3.

## Was nötig war

| Befund | Lösung |
| --- | --- |
| Windows kennt `startopia.exe` und verlangt Adminrechte (Fehler 740) | Kopie `st-oracle.exe` mit eigenem Manifest `asInvoker` |
| Beim Start fragt ein OK/Abbrechen-Fenster | Haken antwortet OK |
| Auf dem versteckten Desktop meldet `TestCooperativeLevel` `DDERR_NOEXCLUSIVEMODE`, das Spiel zeichnet dann in der Mission nichts | Haken meldet `DD_OK` |
| Eingaben kommen auf dem versteckten Desktop nicht an | `GetCursorPos`, `GetKeyState`, `GetAsyncKeyState` ersetzt, dazu Fensternachrichten |
| Ton | `DirectSoundCreate` abgelehnt, das Spiel läuft stumm weiter |

Die Eingabeschleife läuft damit: vom Start über Profil und Hauptmenü bis in Mission 1 und ins Pausenmenü.

## Gleiche Standbilder

Zwei Läufe von `mission1.txt` ergeben mit `masks.txt` an allen sechs Prüfpunkten höchstens 0,09 % Abweichung (19.12.2026). Ladebildschirm, Profil, Hauptmenü, Missionswahl und Pausenmenü brauchen dafür außer dem Ladebalken keine Maske.

In der Mission sind nur Geldanzeige und Banner an der Rückwand maskiert, sie ändern sich mit der Zeit. Der Boden wird Pixel für Pixel verglichen.

## Boden: fester Startwert

Das Original dreht beim Laden jede Bodenkachel und streut Verzierungen ein, mit seinem eigenen Generator (`0x6C0320`, Zustand `0x7B33C8`, gleiche Formel wie `rand` von Visual C++, aber mit Maske vom Aufrufer). Belegt:

- Startwert ist `GetTickCount()` beim Start eines neuen Spiels (`0x4AC900`), `0x4BB9A0` setzt ihn an zwei Stellen (`0x4BBB45`, `0x4BBC87`) und baut danach den Boden (`0x4B7570`).
- `0x4B7570` füllt 2 x 8192 Zellen (zwei Decks) mit je einem Zufallsbyte und streut dann je Deck `rand % 1000` und `rand % 200` Verzierungen (`deck00` plus `rand % 19`) auf zufällige Zellen. Die beiden Zahlen 1000 und 200 sind in Mission 1 abgelesen.
- Die unteren drei Bit des Zufallsbytes bestimmen Drehung und Spiegelung der Kachel (`0x642A80`). Reihenfolge der Würfe: [engine/station.md](engine/station.md#floor).

Der Haken gibt an den zwei Stellen immer `0x2A3D5` weiter. Bei diesem Wert sind beide Verzierungszahlen in Mission 1 null: Es bleiben gedrehte Grundkacheln. Andere Aufrufer von `0x6C0300` bleiben unberührt, und bei einer anderen Exe lädt der Haken nicht.

## Originalfunktion aufrufen

```powershell
uv run --no-project python -I tools/oracle/run.py tools/oracle/scenarios/call.txt --seconds 120
```

Der Haken ruft die Funktion auf dem Thread des Spiels auf, wenn dieser eine Nachricht abholt: Das Spiel kann also nicht dazwischenfunken. Erste Funktion ist der Generator `0x6C0320`. Er nimmt eine Maske in ECX, rechnet `Zustand = Zustand * 214013 + 2531011` (32 Bit) und gibt `(Zustand >> 16) & Maske` zurück, das Schieben mit Vorzeichen. Der Schritt `random <Startwert>,<Maske> <Werte>` setzt den Zustand, ruft bis zu 8-mal auf, stellt den alten Zustand wieder her und scheitert (Exitcode 4), wenn ein Wert abweicht.

Belegt am 19.12.2026: `call.txt` liefert für Startwert 1 und Maske `0x7FFF` die bekannte Folge 41, 18467, 6334, ... von `rand`, dazu zwei weitere Eingaben wie berechnet.

Eine weitere Funktion bekommt ihren eigenen Schritt: Adresse, Aufrufkonvention und erwartete Anfangsbytes vorher in der Exe prüfen.

Zweite Funktion ist die Platzprüfung der Räume `0x46D520` (`__fastcall`: Ausdehnung entlang des Rings in ECX, quer in EDX, dann vier Argumente auf dem Stack: Zelle als `x | y << 8 | Deck << 13`, ob der Raumtyp an eine lange Wand muss, Raumtyp, Spieler von `0x9B4CD4`; 1 heißt: der Raum passt). Der Schritt `space <Typ>,<entlang>,<quer>,<Wand> <Deck>:<x>,<y>=<0|1>;...` fragt bis zu 32 Plätze ab und scheitert, wenn eine Antwort abweicht.

```powershell
uv run --no-project python -I tools/oracle/run.py tools/oracle/scenarios/space.txt --seconds 150
```

Belegt am 20.12.2026: `space.txt` stellt in Mission 1 35 Fragen, das Ergebnis steht unter „Bauplatz" in [engine/simulation.md](engine/simulation.md). Kisten ließen sich so nicht prüfen: Im stummen Lauf setzt das Skript sie nicht ab.

Dritte Funktion ist der Abriss `0x523750` (`__fastcall`: Spieler von `0x9B4CD4` in ECX, der Raum in EDX, auf dem Stack, ob er abgenutzt ist). Der Schritt `demolish <Deck>:<x>,<y> <0|1>` reißt den Raum ab, der auf der Zelle steht. So zeigt `scenarios/demolish.txt` in Mission 1 die Explosion eines abgenutzten Raums, ohne ihn erst zu verschleißen.

The step `chart` calls `0x526B20`, which takes nothing and opens the research chart as the button of a laboratory's window does. `scenarios/chart.txt` photographs it in mission 1 without building a laboratory first.

## Takt der Spiellogik

**Fest, nicht an die Bildrate gekoppelt:** eine Runde alle 166 ms (6 je Sekunde).

- Gemessen in Mission 1 mit Speicherabzügen (`dump`), einmal bei rund 232 Bildern je Sekunde und einmal mit `delay 60` bei rund 15. Der Rundenzähler `0x877710` steigt beide Male um 60 bis 61 in 10 s.
- Im Code: Die Funktion bei `0x4AE2A0` teilt die Zeit aus `QueryPerformanceCounter` durch 166 (Faktor bei `0x74370C`) und erhöht den Zähler, bis er aufgeholt hat, höchstens zehn Runden je Bild.
- Die Oberfläche (`CInterface::Process`, Zähler `0x9BF9FC`) läuft getrennt davon mit 24 je Sekunde, ebenfalls unabhängig von der Bildrate.
- Nicht gemessen: Verhalten unter 6 Bildern je Sekunde und bei geänderter Spielgeschwindigkeit.
