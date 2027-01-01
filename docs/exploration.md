# Exploration: StarTopia vermessen und Weg festlegen

Stand: 18.12.2026. Gemessen an der GOG-Fassung (`setup_startopia_2.0.0.17.exe`, englisch).

## Empfehlung

**Fan-Engine:** eine neue C++-Engine, die die Daten einer eigenen Installation liest. Das Original läuft daneben als Prüfmaßstab (Orakel), Funktion für Funktion wird nur dort gehookt, wo eine Regel sonst nicht zu belegen ist.

Gründe:

- Der eigene Code ist rund 2,5 MB groß, etwa das Neunfache von Funk Flitzer (268 KB Spielcode). Byte-genaues Nachbauen liefert erst sehr spät etwas Spielbares.
- Ziel der Fan-Engines sind native Builds auf jeder Plattform. Dekompilierter Code bleibt an x86, Windows und DirectX 7 gebunden.
- Viel Spielinhalt liegt außerhalb der Exe: Missionsskripte, Stellwerte und Handelstabellen sind Textdateien, Texturen sind DDS, das Modellformat ist überschaubar.
- Das Repo bleibt veröffentlichbar, ohne Code oder Daten des Originals.

Das Risiko liegt in der Simulation (Bedürfnisse, Wirtschaft, Gegner-KI): Diese Regeln stehen nur in der Exe und müssen mit Ghidra gelesen werden. Dafür hilft das Orakel (unten).

### Verworfene Wege

| Weg | Dafür | Dagegen |
| --- | --- | --- |
| Matching Decompilation (byte-genau) | Verhalten ist per Vergleich belegt, gleicher Compiler wie bei Funk Flitzer | rund 8.300 eigene Funktionen ohne Namen, C++-Ausnahmen, spielbar erst kurz vor Ende, nur x86 |
| Funktion für Funktion im laufenden Original ersetzen (wie stta Stufe 1) | immer spielbar, jede Funktion einzeln prüfbar | nativ und plattformübergreifend erst, wenn alles ersetzt ist |

Wer das Ziel auf "befehlsgenauer Quelltext" ändert, nimmt Weg 1. Die Toolchain dafür ist vorhanden.

## Die Exe

`startopia.exe`, 3.915.825 Byte, SHA1 `dadc10b489e055bffd3077bbd3a37d19437003fe`, Dateiversion 1.1.21.0, gebaut am 09.08.2001.

- 32-Bit-PE, Basis `0x400000`, **ohne Relokationen**: feste Adressen, Hooks sind einfach.
- **Compiler:** Visual C++ 6.0. Rich-Header: `cl` 12.00.8168 für 221 C- und 343 C++-Objekte, Linker 6.0. Derselbe Build wie bei Funk Flitzer.
- CRT statisch gelinkt, C++-Ausnahmen an (3.521 Unwind- und Catch-Stücke).
- Kein Kopierschutz sichtbar: vier normale Sektionen, keine SafeDisc- oder SecuROM-Zeichenketten.
- Keine Symbole. Verraten sind der PDB-Pfad `C:\STATION\Release\StarTopia.pdb` (PDB liegt nicht bei) und 23 Quelldateipfade unter `C:\Station\source` und `C:\Station\DXPCEngine`.
- Grafik DirectDraw 7 / Direct3D 7, D3DX statisch, Video Bink (`binkw32.dll`), Netz Winsock, Ton DirectSound.

### Codegröße

Ghidra 12.1.4, automatische Analyse: 14.189 Funktionen, 2,88 MB in Funktionen (`.text` 3,39 MB).

| Bereich | Funktionen | Byte | Inhalt |
| --- | ---: | ---: | --- |
| `0x401000` bis `0x5a0000` | 5.804 | 1.432.758 | Spiel (`source`) |
| `0x5a0000` bis `0x6c0000` | 2.535 | 1.042.869 | Engine (`DXPCEngine`) |
| ab `0x6c0000` | 2.329 | 372.673 | Bibliotheken (D3DX, CRT, iostream) |
| Ausnahme-Stücke | 3.521 | 35.848 | vom Compiler erzeugt |

Die Grenzen zwischen den Bereichen sind grob aus den Fundstellen der Quellpfade und Bibliotheksmeldungen geschätzt, nicht je Funktion geprüft.

4.392 Funktionen sind höchstens 16 Byte groß, 32 größer als 4 KB (die größte `0x52fab0` mit 12,8 KB).

**Zuordnung zu Quelldateien:** Die Objektdateien liegen in alphabetischen Blöcken (`Animal` `0x401010`, `Cargo` `0x403070`, ... `Tree` `0x44bda0`; `BioLand` `0x5af360`, ... `ETree` `0x637ef0`). Zwischen zwei belegten Funktionen lässt sich so die Datei eingrenzen.

### Der Patch 1.02

`StarTopia.exe` aus dem halboffiziellen 1.02 (2004) ist ein Neubau mit Visual C++ .NET (Linker 7.0, `.text` 4,76 MB) aus demselben Quelltext mit Schattenpuffern. Ziel der Engine ist er nicht. Als zweite Übersetzung derselben Quellen kann er beim Lesen einer unklaren Funktion helfen.

## Ghidra-Projekt

Stand 22.12.2026. Das Projekt zur Exe liegt in einem eigenen privaten Repo `re-startopia-ghidra` neben der Engine, mit der Exe selbst, deshalb nicht öffentlich. `uv run tools/ghidra.py build` baut es aus Exe und Textdateien neu auf, `find <Adresse|Name>` zeigt Aufrufer, Disassemblat und Dekompilat.

- 22.102 Funktionen, nachdem auch die nur über Zeigertabellen erreichten angelegt sind (virtuelle Methoden, Ausnahme-Stücke).
- Benannt: 37 Funktionen und die Globals aus diesen Docs, dazu die Stellwerte. Die Exe meldet jeden mit Name, Vorgabe und Objekt an; bei `int` und `float` liegt der Wert bei Objekt + 0x20 (805 Werte mit Vorgabe im Kommentar).
- Structs: Raumtabelle (42 Einträge zu 0x41 Byte ab `0x785F48`), Anfang von Spieler (Energiekonto) und Raum.

## Daten

586 MB installiert.

| Endung | Dateien | MB | Inhalt | Stand |
| --- | ---: | ---: | --- | --- |
| `.tfa` | 1.209 | 382 | Sprache, Geräusche, Musik | eigener Delta-Codec, eigener Leser nötig |
| `.ddt` | 1.203 | 75 | Texturen | gewöhnliches DDS: 804 DXT1, 278 unkomprimiert 32 Bit, 121 DXT3 |
| `.bik` | 7 | 72 | Filme | Bink Revision i, eigener Leser |
| `.ssm` | 139 | 44 | Modelle mit Skelett und Animation | Aufbau noch nicht gegen alle Dateien geprüft |
| `.tga` | 27 | 12 | Bilder | Standard |
| `.txt` | 231 | 1,6 | Missionsskripte, Stellwerte, Texte | Klartext |
| `.csv` | 239 | 1,1 | Handelstabellen je Mission | Klartext |
| `.ttx` | 1 | 0,6 | `TinyTextures` | offen |
| `.ish` | 146 | 0,3 | liegt neben den CSV-Dateien | offen |
| `.fff` | 1 | 0,2 | `textures.fff`, enthält Texturnamen und DDS-Köpfe | offen |
| `.tfb` | 21 | 0,02 | zu den Musikstücken | offen |
| `.tom`, `.nam`, `.pal`, `.dat` | 5 | < 0,1 | Grafikkarten-Tweaks, Hobbys, Palette, Kleinkram | offen |

**Missionen** (`missions/<nr>/`): `mish*.txt` sind Skripte aus `if ... then ... end`-Blöcken mit Befehlen wie `set`, `placeportable`, `exterior_graphics` und Ausdrücken (`rnd%5000`, `turn`). `build changers`, `Class Data`, `Economy` und `moods` sind Stellwerte mit Klartextnamen. Der Interpreter steckt in der Exe und gehört zur Engine.

Nicht angesehen: Spielstände und Profile, Netzprotokoll.

Sprachausgabe hat die GOG-Installation nur auf Englisch, der deutsche Textordner ist unvollständig.

## Vorhandene Nachbauten

Gesucht am 18.12.2026 (Websuche, Repositorysuche, recomp.fyi): kein Nachbau, keine Decompilation und keine Recompilation gefunden. Die Engine entsteht ohne Fremdcode.

## Orakel

Das Original läuft unsichtbar und stumm mit Bildern aus dem Prozess: `docs/oracle.md`, dort auch der Takt der Spiellogik.

Die feste Adresse reicht auch für Aufrufe: Die eingeschleuste DLL ruft eine Originalfunktion mit eigenen Eingaben auf, als erste den Zufallsgenerator (`docs/oracle.md`, "Originalfunktion aufrufen", 19.12.2026).

## Plan

Meilensteine, Entscheidungen und Karten: `docs/plan.md`. Missionsreihenfolge und Abläufe: `docs/levels.md`.

## Nachmessen

```bash
uv run tools/exe_survey.py <startopia.exe>
uv run tools/data_survey.py <Spielordner>
uv run tools/limited.py 8 12 2300 <analyzeHeadless.bat> <Projektordner> startopia -import <startopia.exe> -scriptPath tools/ghidra -postScript ExportFunctions.java <functions.tsv>
uv run tools/function_stats.py <functions.tsv> <startopia.exe>
```

`tools/ghidra/DecompileAll.java` schreibt alle dekompilierten Funktionen nach Adressbereichen in einen Ordner (nur unter `.local/`, nie einchecken); danach reicht Textsuche statt einer offenen Ghidra-Sitzung.

Ghidra nimmt keinen Projektpfad mit einem Ordner, dessen Name mit einem Punkt beginnt (`.tmp`).

Die Spieldateien entpackt innoextract 1.9: `innoextract -s -d <ziel> setup_startopia_2.0.0.17.exe`.
