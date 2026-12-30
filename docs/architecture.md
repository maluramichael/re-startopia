# Architecture

An own engine that reads the data of the player's StarTopia installation. No code from the original programs.

## Modules

| Path | Content | Depends on |
| --- | --- | --- |
| `engine/core` | whole-file reading, bounds-checked readers for bytes and bits, and the clock | anvil (`re/ci_path.h`) |
| `engine/formats` | one reader per file format, data only, no drawing | `core`, `gfx/image.h`, `platform/files.h` |
| `engine/gfx` | `Image`, the `Renderer` interface (Direct3D 9, software), what a picture is made of (`frame`), where it goes in the window (`layout`), sprites and bitmap fonts (`canvas`), a triangle rasteriser (`raster`), BMP writer | `platform/window.h`, anvil (`re/viewport.h`, `re/perf.h`) |
| `engine/menu` | the screens from start to mission choice and the display options, as a `Frame` | `core`, `formats`, `gfx`, `platform`, `world`, anvil (`re/menu.h`, `re/log.h`, `re/perf.h`) |
| `engine/world` | the simulation (`world`, `scuzzers`, `class_data`, see [Simulation](#simulation)), the start of a mission (`mission`), the station with its segments and decks (`station`) and from outside (`exterior`) as 3D scenes, the game camera (`camera`), the player's actions and panels (`hand`, `panel`, `roster`), the mission script (`mission_run`), saved games (`save`) | `core`, `formats`, `gfx`, `platform/files.h`, anvil (`re/ci_path.h`) |
| `engine/platform` | the window with its modes, mouse and keyboard, including background mode; `startopia.ini` (`settings`); sound output (a small mixer on waveOut, on SDL outside Windows); folders (`files`). Win32 and, for macOS and Linux, SDL ([macos.md](macos.md), [linux.md](linux.md)) | `core`, `formats/tfa.h`, `gfx/image.h`, `gfx/layout.h`, anvil (`re/background.h`, `re/ci_path.h`, `re/perf.h`, `re/sdl`) |
| `app` | `startopia.exe`: command line (`options`), wiring, the station while played (`station_play`: camera ticks and game rounds), the films before the menu (`films`), the autopilot of `-autopilot` (`autopilot`), its caption and video for `-showcase` (`showcase`, see [durchspielen.md](durchspielen.md)) | `engine`, anvil |
| `launcher` | `re-startopia-launcher.exe`: the controls of this game (`startopia.cpp`: one per switch and ini key, the game folder, the title picture from the player's loading screen) on the launcher of anvil (core and window "Big Box") | anvil (`re/launcher`), `engine`, `setup/game_check` |
| `tests` | `startopia_test.exe` on anvil's test frame | `engine`, sources of `app`, `launcher`, `setup`, anvil |

`gfx` and `platform` include each other, and so do `formats` and `platform`.

Shared code of the sibling projects comes from [anvil](https://github.com/maluramichael/anvil), fetched by CMake on a fixed tag.

## File formats

| Files | Format | Reader |
| --- | --- | --- |
| `*.ddt` | DirectDraw Surface: DXT1, DXT3 or 32-bit ARGB, with mip levels | `formats/dds` (decodes the largest level) |
| `*.ssm` | own model format, see below | `formats/ssm` |
| `*.txt` | Windows-1252 with CRLF: string tables, data tables, mission scripts, lists | `formats/text` (lines with section, key, value) |
| `*.tga` | uncompressed true colour TGA, 24 or 32 bit: fonts, cursor, loading screen | `formats/tga` |
| `*.tfa` | own sound compression, see below | `formats/tfa` |
| `*.bik` | films, see below | `formats/bink` |

### SSM

Little endian. A file is a list of objects up to its end, each starting with a type byte.

| Type | Object |
| --- | --- |
| 8 | empty, no data |
| 1 | light: name, parent name, 9 floats, 4 bytes |
| 0, 4, 5 | mesh: `u32` point count, that many float triples, then optional animation (marker 1) and optional geometry (marker 0) |

Animation: joints (name, 3x4 matrix stored by columns, position, next, parent, child), frame count and rate, one matrix and position per joint and frame, per point a list of (joint, weight) pairs closed by a negative number and one more negative number after the last list, then named takes with their first frame.

The joints are stored in another space than the points: y and z run the other way (half a turn around x). A point therefore moves by `R * key * inverse(joint matrix) * R` with `R = diag(1, -1, -1)`, summed over its weights (`formats/pose`). Seen on every animated model (the points lie at negative z, the joints at positive z) and confirmed with the wall flag against the original. Without `R` a model still looks right in its bind pose and falls apart in any other.

Geometry: `u16` submesh count, two bytes, the submeshes, the mesh name and, for type 0 only, the parent name. A submesh starts with 0 (no material), 1 (material name only) or the texture name followed by the material name, then an optional reflection map and a few flag bytes. Vertices are point index, UV and normal; faces are three vertex indices (low 24 bits, the high byte is a flag) and a normal.

A light has its position in values 0 to 2 (space of the joints), its range in value 4 and its colour (0 to 1) in values 5 to 7; range and colour are what the original hands to Direct3D. Open: the meaning of the flag bytes, of light values 3 and 8 (3 is below the range, perhaps where a falloff starts) and of the face flags.

### TFA

A 16-byte PCM wave format (16 bit, mono or stereo, the game uses 22050 Hz), a zero `u16`, the sample count (`u32`) and a stream of 4-bit fields, low half of each byte first. Stereo samples are interleaved and treated as one sequence. Each sample starts from a prediction, the line through the two samples before it (`2*s1 - s2`, wrapping at 16 bit).

A field 0 to 14 adds that step of the current row to the prediction. Five rows of 15 steps exist; the step is multiplied by a scale (256 means 1). Field 15 is an escape, the next field says what follows:

| Field | Meaning |
| --- | --- |
| 1 | new shift (4 bit), then as 0 |
| 0 | signed byte, shifted, added to the prediction |
| 2 | plain 16-bit sample |
| 3 | new row, then one step code |
| 4 | byte n: n+1 samples of silence |
| 5 | byte n: n+1 plain samples |
| 6 | new row, exponent e, mantissa m (scale = `(m|16) << (e+4)`), then one step code |
| 15 | byte 0 and a `u16`: version marker (0 or 1) or end; any other byte: the prediction |
| 7 to 14 | the prediction itself |

The stream ends with a marker of up to 20 bytes. All 1209 files of an installation decode to their announced length. The `.tfb` files beside some of them are not read.

### Bink films

The seven `.bik` files are Bink revision `i`; `formats/bink` reads only what they use (no alpha, no grey, at most one sound track of the RDFT kind). Everything is little endian, bits are taken lowest first (`core/bits.h`).

**File:** `BIKi`, `u32` file size, number of pictures, largest picture, number of pictures again, width, height, rate and its divider, flags, number of sound tracks. With a track: 4 bytes, `u16` sample rate, `u16` flags (`0x2000` stereo, `0x1000` cosine kind), `u32` id. Then the offsets of all pictures and of the end, the lowest bit marks a key picture. A picture is, with a track, the `u32` length of its sound and the sound, then the video.

**Video:** a `u32`, then three planes: brightness, red difference, blue difference (these at half the size), each ending on a multiple of 32 bits. A plane is coded in blocks of 8x8. What the blocks need is stored apart from them, in nine sources: kind of block, kind inside a double block, colours, bits of two-colour blocks, movement x and y, first frequency of whole blocks, the same of differences, lengths of runs. A plane begins with the codes of the sources, and before each row of blocks every used-up source gets a new batch (its count has as many bits as `most + 511`, `most` being the values a row can need; an empty batch is the last).

- **Codes:** values of 4 bits in one of 16 prefix codes plus an order of the values, either named or shuffled by merging. Colours are two such values, the code of the upper one depends on the upper one before.
- **Blocks:** 0 as before, 1 double (16x16 from one of 3, 5, 6, 8, 9), 2 moved, 3 runs along one of 16 paths, 4 moved plus small differences, 5 frequencies, 6 one colour, 7 moved plus frequencies, 8 two colours, 9 plain.
- **Frequencies and differences** come bit plane by bit plane. A list of groups (20 places, 16, 4, 1) says for each plane where something new appears (`PlaceTree`).
- **Factors** of the 16 qualities are computed, not stored: a base table times the scale of the cosine transform times the quality. Twenty of the 2048 are off by one in the format and corrected by a list.

**Sound:** pieces of 2048 (22050 Hz stereo) or 4096 values (44100 Hz stereo), stereo taken as one mono stream of twice the rate. Two floating point values, a volume (steps of 0.0664 decades) for each band of hearing, then the frequencies in runs of a common bit size. The piece is the real transform of that; its first sixteenth fades over from the end of the piece before.

**Sources.** The decoder is ours, with no code of another one, but not written blind: before it was written, the descriptions "Bink Container", "Bink Video" and "Bink Audio" of the MultimediaWiki (wiki.multimedia.cx) and FFmpeg's `bink.c`, `binkaudio.c`, `binkdsp.c` and `binkdata.h` (LGPL 2.1 or later) were read. "DLL" below: the number or table is in the original's `binkw32.dll` as plain bytes (checked in the GOG release).

| Part | Learned from | What it is |
|---|---|---|
| Head, list of pictures | container description | layout of the file |
| Codes of 4 bit values, naming and shuffling their order | video description, FFmpeg | format; code lengths: DLL |
| Sources, their batches, width of the counts | description, FFmpeg (the width only there) | format |
| Kinds of block, zigzag, paths of runs | description, FFmpeg (tables only there) | format; zigzag and paths: DLL |
| Frequencies and differences bit plane by bit plane | FFmpeg only, the description has none | format; the list that holds the groups is ours |
| Factors of the qualities | FFmpeg (`binkdata.h`, base matrix from its `binkb` seeds) | format: all 2048: DLL. Our formula and 20 corrections give them |
| Inverse transform | FFmpeg (`binkdsp.c`) | the fast transform of Arai, Agui and Nakajima; its four constants: DLL. The integer steps fix every pixel |
| Order of the planes, moved blocks | FFmpeg (the container description gives another order for `i`), description | format |
| Sound: floats, bands, runs, fade | audio description, FFmpeg | format; bands and run lengths: DLL |
| Sound: transform | textbook | our own FFT |
| Planes to colours | BT.601 | not from either |

Our reading of the licence, not legal advice: a table or an order of bits without which a film cannot be read is a fact of the format, whoever we learned it from, so FFmpeg's LGPL does not reach it. The code that expresses these facts (structures, names, the split into functions) is ours. The one place that had followed FFmpeg's shape, the list of groups (an array filled from its middle, the entry's kind changed in place), was rewritten as two lists of our own.

**Checked** against ffmpeg by `bink_films_match_the_reference`: all 7626 pictures bit for bit, the sound within one step of 16 bits (0.1 % of the samples, rounding). ffmpeg is needed only to write the checksums (`tools/bink_reference.py`). From planes to colours (BT.601, television levels, colour differences not smoothed) is an assumption about the original.

### Fonts and sprites

A font is a TGA sheet with glyphs in rows of fixed height, starting at `!`; a glyph ends at the first empty column. The glyphs are white with a black shadow baked in, the caller's colour replaces the white. The sprite sheets of the interface are premultiplied by their alpha: `out = source + target * (1 - alpha)`.

## Front end

`menu/front_end` holds the screens (profiles, new and delete profile, main menu, quit question, missions, pause menu, saved games) and reacts to mouse and keys; it returns which button sound to play and, once a mission is started, its number. It knows nothing about windows, so tests click through it directly (mouse in design pixels, see [Windows and scaling](#windows-and-scaling)). Options leads to buttons of our own: window, size, interface scale, language, manual and credits. Sandbox leads to the rules of a sandbox game: a box, a bar or a list per row, at the pixels of the original. Texts come from `text/<language>/FrontEnd.txt`, `Patch1.txt` and `option.txt`, our own ones from `menu/own_text` (see [Languages](#languages)). Profiles are one line each in `%APPDATA%\re-startopia\profiles.txt`: the name, a tab and how many missions of the campaign are won. A win opens the next mission of the profile, in the order of the campaign (folders 1, 2, 3, 11, 12, 5 to 9).

`menu/backdrop` draws what lies behind the widgets, as the original does: the flat picture `data/Screens/backdrop texture.tga.ddt` stretched over 640x480 (there is no 3D sky in the menus) and in front of it the whole avatar model `data/Avatar/avatar.SSM` through the rasteriser of `gfx/raster`. What looks like a station beside the screen is the avatar's own body.

- Camera: at the origin of the model, looking along -y with z pointing down, focal length 340 pixels (the original passes 217600 / screen width). A pixel is sampled at its whole coordinates.
- Each menu is one take of the avatar, held in its first frame: `rightarm1out` (profile, main menu, questions), `leftarm1out` (missions, the Load and Save screens), `rightarm2out` (name box, every Yes/No question), `fullscreenpanel` (sandbox rules). The screen the arm holds lands on the widgets without any fitting.
- Light: the three lamps of the file (position in the space of the joints, so y and z reversed; values 5 to 7 are the colour), diffuse per vertex. How strong each lamp is and the ambient light are fitted to the original's pictures; its own formula is not known. The lower inner bevel of the frame is brighter in the original.
- The glass (`screen.tga`) gets a dark gradient fixed to the lines of the picture.

**Animation** (`FrontEnd::set_animated`, `advance`; off in tests, on in the program). Measured with the oracle at 14 ms steps (main menu to missions, profile to new name, profile to main menu, the opening):

- The takes of the file between the holds are `<hold>toopen` and `opento<hold>` (`rightarm1outtoopen` 7 frames, `opentoleftarm1out` 10, `leftarm1outtoopen` 11 and so on; the holds are one frame). A change of screen that keeps the arm (profile to main menu, main menu to the quit question) only fades the buttons; a change of arm plays the old arm's `toopen`, then `opento` the new one.
- Buttons of the old screen fade out in about 0.07 s, the ship moves with the buttons gone, the new buttons fade in in about 0.07 s. Controls do not react meanwhile.
- The ship plays at about half the file's 30 frames a second (measured 15 to 17: the best-matching frame of the engine against the original's pictures runs at a slope of 0.97 once set to 15). Main menu to missions takes 1.27 s in the engine against about 1.2 s in the original. The poses agree by eye; the original may ease its start and end a little (not resolved).
- The opening: no motion of the ship, the picture comes up from black in about 0.85 s (brightness grows faster than linear, the engine uses `t^1.5`), the buttons in its last quarter second. Its start was not captured, the 0.85 s are the part after the first picture.
- Observed: the order of takes and the fades. Assumed: the exact speed curve, whether the original's time runs by clock or by frame (a run with 30 ms extra per frame took about twice as long, so it is not purely clock), the fade shape of the opening.

Fixed pixels of each screen are compared with the original in `front_end_click_to_mission_1`, whole pictures with `tools/oracle_compare.py` (the masks and what they hide are listed in `tools/oracle/masks.txt`).

## Films

`app/films` shows `Intro/eidos.bik` and `Intro/startopia.bik` before the menu, in the order of the original (`0x4AE4F0`, list at `0x78AD80`). Like there, either mouse button, Esc, Enter or space leaves the film that runs, and a missing one is left out. A film is fitted into the window, at 640x480 that is the original's place. The pictures follow the clock, the sound runs beside it in one piece; the second film is read while the first runs. Every film writes a line to the log: pictures and seconds of its sound that were mixed.

They run at every start into the menus unless `-skipintro` or `skip_intro=1` in `startopia.ini` says otherwise. The launcher's box is on from the start, so a start from there skips them. Runs of one picture (`-shot`, `-quit`) and the autopilot leave them out; `-playintro <seconds>` shows them there too, for a test (`app_plays_the_films`).

The other five films (`credits3a`, `3b`, `3c`, `2`, `1`, without sound) belong to the background of the credits.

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

## Credits

`menu/credits` turns seconds into a picture and knows no window. Options starts them, `-credits <second>` too; either mouse button, Esc, Enter or space ends them, like a film. The original goes there by its game state 0x10: the "leave" button of the victory screen sets it (`0x58EC10`) if the mission was the last one of the campaign, folder 9 (`0x4DD9C0`, `0x513390`), and state 3, the main menu, follows. `ends_campaign` in `menu/front_end` does the same here; the autopilot ends with the won mission, so the step from the victory screen into the credits is tested only by its parts. That Options has a button for them is our own choice: its main menu has none.

From the exe (`Credits::Draw`, `0x49BAE0`):
- `credits.txt` is split at carriage returns. One tag may start a line: `<big>` (1.5 times), `<small>` (0.7 times), `<scene>` (a film starts once the line has come in).
- Time counts in rounds of 166 ms, 10 units of the plane each. A line takes 80 units times its scale and its number of rows, is drawn from 300 to 2000 units and wrapped at 280 pixels of the font (`titlefont1.tga`, cell 42) over its scale. The end is the first round after 200 without a line.
- The films stand behind the text between two black bars (290 of 480 rows), are uncovered from the left in their first 12 pictures and covered in their last 12. The order is `3a`, `3b`, `3c`, `2`, `1`, at the 1st, 3rd, 4th, 5th and 7th scene. Without a film 500 stars drift to the left.

Fitted, not read: the tilt (40 degrees) and height of the camera, from the places of five lines in a recording of the original. The exe takes them from a variable nothing writes statically.

### Opening scene

`menu/opening`: in English only, 84 seconds before the text; the second of `-credits` counts from its start. Only Esc leaves it, and with it the credits (the original allows that from the speech on, we do from the start).

From the exe (`Credits::Update` `0x49F640` states 0 to 4, `0x4A0280`, `0x4A0BB0`, `0x60F430`):
- Models `Portal/EndScene.SSM` and `Arona/arona.ssm`, both with their middle at x = y = 512. Lens 340 instead of 554.
- 512 steps turn the twelve petals of the dome (`portal part01`, turned by 1/12 each) into the floor and bring up the light. From step 256 on the doors slide apart by 320 and the lift rises by 640, one unit a step. Arona stands on it 25 higher. The steps are pictures of the original: 30 a second in a recording.
- Once the lift is up and the take `stand` ends, `talk` and the speech `aronaend.TFA` begin. The camera runs by the clock from there: nine moves between eleven places, eased by a cosine. At the end of the take two seconds fade to black.
- Sounds: `BACKGROUNDHUM` throughout, `StartRiser1`, `Riser1` as a loop while the lift moves, `Locked2`. The music from before fades while the light comes up.
- Light: no ambient light. Lamps as for the models of the station (5 x distance / range), the port's four green ones 1.5 times. A model gets at most eight lamps, those with the largest colour / distance (`0x5EEEE0`).

Measured in a recording, not explained: Arona is lit by the port's four white lamps, one green one and one of the model's own four. The rule above, as read, would choose others.

Left out: the soft shadow under Arona (a picture of 512 x 512 on the lift).

## Languages

The languages are the folders of `text/` that hold a `FrontEnd.txt`. Options goes through them and writes `language` to `startopia.ini`; the switch `-language` goes before the file, and a language the installation lacks becomes English. A mission keeps the language it was started in.

Only `English` holds every file. `Texts`, `Applications` and the menus therefore take each text a language lacks from English, and speech files as well: an installation can have German menus and English messages. `languages_lack_no_text` compares every text of the menus, of `interface.txt`, `GeneralMessages.txt` and missions 1 to 3 in every installed language.

What the engine itself writes in the menus stands in one table with a column per language, `menu/own_text.cpp`.

The manual is the `Manual.pdf` of the installation, opened in the system's own program (`open_document`); without the file the button is grey. Hidden runs open nothing.

## Performance display

Frames per second and frame time (anvil `re/perf.h`), off by default, `performance_display=small|detailed` or Ctrl+F11; there is no network game, so no latency. The renderer counts every picture it shows and lays the display over it: Direct3D 9 after the shot is read back, the software renderer after the shot is copied. Shots, videos and comparison pictures never have it, and `performance_allowed` keeps it off in hidden runs and under the autopilot. While it is on, menus that stand still are drawn all the time too.

## The menu behind F10

`menu/internal_menu` is our own, the original has none: the settings of the launcher as tabs (anvil `re/menu.h`) and, with `cheats=1` in `startopia.ini`, a teleporter. Its list is every folder of `missions/` that has a script (`FrontEnd::levels`). Nothing is carried from one mission to the next, so a jump only asks whether the mission starts as in a new game or with everything known and the energy full (`World::give_everything`). A mission reached by a jump opens nothing in the campaign. While the menu is open the mission is paused; the key that opened or closed it is swallowed until it comes up. F10 is a system key of Windows: the window keeps `WM_SYSKEYDOWN` and `WM_SYSKEYUP` of it, else the window's own menu would take the arrows. Hidden runs have no such menu unless `STARTOPIA_MENU_TEST` is set (`cheats`: with the teleporter), which is how `app_internal_menu_teleports` drives the game with posted messages.

## Missions

`world/mission` reads `missions/NN/mishNN.txt` with its `{missions\00\x.txt}` includes. A block is `:label`, `if`, conditions, `then`, commands, `end`; `;` starts a comment. Without the script VM it takes the commands of the `:autorun` blocks and of the opening block (the first with `cam_pos`):

| Command | Arguments |
| --- | --- |
| `disallow decks` | `sub_deck`, `mid_deck` or `bio_deck` |
| `place_room` | x, y, two numbers (1 1 in mission 1), deck, room type, north, east, south or west |
| `placeportable` | type, x, y, deck, angle (2048 per turn), optional content |
| `exterior_graphics` | a folder; only `torusN`, `hubN` and `space\N` count, anything else is ignored |
| `cam_pos` | x, height, y, yaw, pitch of a camera move, see [camera.md](camera.md) |

The defaults of the exterior folders are `torus1`, `hub1` and `space\1`; mission 1 keeps them.

## Mission script

`world/script` reads the blocks and parses conditions; `world/mission_run` runs them. After every round of the world
it walks all blocks in file order (a turn is four of the original's per round) and executes those whose conditions
hold. `set x .. after say ..` hangs a command on a message: it runs when the player removes the message. Traders,
incoming calls and objectives are messages too. An unknown condition or command throws when the mission is loaded.
An include is text put in its place, also inside a block; `{file|OPT_X=n}` takes it only when the option is n.
Scripts and trader lists name rooms as the exe's room table does (`one_star_hotel`, `two_star_hotel`,
`three_star_hotel`, `general_store`, `music_shop`); `engine_name` (`world/script`) turns them into the engine's names
while reading, and `text_key` back into the keys of `interface.txt`.
A name the exe does not register (`0x4F4370`: a counter per race, furniture, room and plant, and a handful of others)
is a variable of the script and reads 0 until it is set. So does `lab_count` in `AIpeephelp00.txt`: there is no kind
called "Lab", and in the original too that block hires no Turakken.
What mission 1 needs step by step: [mission1.md](mission1.md).

### Computer administrators

From folder `05` on the computer administers part of the station too: `AI_PLAYERS` and `AI_PLAYER<n>_RACE` of the
tuning say how many and which race, `PLAYER_<n>_SEGMENT` where each starts. As in the exe (`0x4D9170`) every player
has a script of its own, `mishNN.txt` for the human and `mishNN-<n>.txt` for the others, with its own variables.

Here each computer administrator is a whole `World` of its own behind the human's `MissionRun` (`opponents()`): its
rooms, crates, people, energy, technology and pattern buffer. Closed bulkheads keep the players apart, so nothing has
to be told apart inside a `World`, and the picture and the panel show the human's only. What crosses:

- `multitrigger` runs the block in every player's script.
- `array own...deck n` gives the number of the holder (1 the human), `players` counts the holders,
  `decksegmentcount` adds everybody's decks, `human` is 1 in the human's script only.
- A segment somebody else holds is not to be had (`World::holder`), and the station map draws it in the holder's colour:
  red, blue, yellow and green (`0x5F4100`, the human's is assumed to be green).
- Saved games carry all of them.

The scripts of the opponents run before their rounds, else an energy node would find the store empty in the first one
and switch off for good (assumption about the original's order). How the players get at each other is in "War".

In a sandbox there are as many as the rules ask for, at most `AI_PLAYERS` (exe `0x4BB9A0`), with the scripts
`mish98-2.txt` to `mish98-4.txt`. The tuning is one for all of them, so the files the difficulty loads in the human's
script count in their `World`s too. `UNLOCK_ALL_SEGS` of the sandbox offers every segment to everybody (exe
`0x4FAC80`). The scripts' `place_peep spy ... enemies` puts one agent into the station of everybody the sender is at war
with (exe `0x435320`), and `enemy_count` counts those (exe `0x4F5170`). A droid ordered without a spot turns up beside
the script's crates (assumption).

**Thinking** (`world/computer.cpp`, after `ComputerPlayer::Update` `0x4C6D00`). Each round it thinks
`AI_THINKS_PER_TURN` thoughts. It holds tickets, a thought queued three times is three times as likely to be drawn, and
one is picked at random with the computer's own dice. A thought looks at something and queues more thoughts or puts a
wish on the spending list: a segment (38000), a room to place (20000), a room's plans from the factory (11000), a hire
(10000) or a crate from the trader (60000). Each think it weighs one wish, keeps the one worth the most for its price
(priority / ln(price)), pays for it once it has seen all others again, and then rests for
`AI_SPLASH_SEPARATION` x thinks x 6 thinks. It never spends the last 1000 E per deck.

- **Rooms:** it unpacks the crates its script sets down, builds a room somebody lacks (what a visitor needs most decides
  which), one it has the plans of and none of yet, and the ones that follow from others (a comsensor for the Star Dock).
  Plans it lacks it buys from a trader, only for rooms it has wanted to build.
- **People:** the rooms it looks at decide whom it hires, up to the original's limits (five Salt Hogs for each recycler
  and factory, a Grey for each piece in a sick bay, four Karmaramas to a segment, and so on).
- **Segments:** only those a script has unlocked (`unlock` offers them to every player, exe `0x4FCD40`), and only when it is rich
  (`AI_EXPAND_FOR_HELL_OF_IT`), a bio deck is asked for, or the deck is full (`AI_EXPAND_SUB`, `AI_EXPAND_MID`, less
  `AI_EXPAND_RELAX` for every time it found no room). A segment next to somebody's is also wanted to get at them.
- **Pace in mission 6:** its script waits for the player to finish the first task. From then on it takes a second
  segment within a minute, as the walkthroughs report for the bio decks. The original sells each deck on its own, so
  there the technical decks come much later; here they come with the bio deck (STP-6218).

Left out: building weapons (Security Columns), auctions, research, unblocking rooms, demolishing to make room,
furniture added to a standing room, and the orders to droids, which here find their work by themselves. Assumptions, not
read from the exe: the threshold at which somebody's need counts, one room of a kind for every twelve people, how
`AI_HIRE_SPEND_PER_MINUTE` spaces hirings.

### Tutorials

Die Skripte `30` bis `34` führen mit `tutorial "tutorial_tutorialNN" set <Variable> <Wert> [Bedingung]` (Original `0x4EEFF0`, Panel `0x56CEB0`). Es gibt höchstens ein Panel, das nächste ersetzt es. Ist die Bedingung erfüllt, bekommt die Variable den Wert und das Panel verschwindet. Die Bedingungen:

| Im Skript | Erfüllt, wenn |
| --- | --- |
| nichts | rechte Maustaste auf dem Panel (vermutet: das Original prüft nur ein Klick-Flag, die Texte nennen die rechte Taste) |
| `special <Wert>` | der Skriptwert ist nicht 0 |
| `special placeroom [n]` | der Zeiger hat den Zustand (`0x9BF8A0`): ohne `n` oder 0 = Plan liegt und wartet auf Accept (`0x56`), 1 = Plan am Zeiger (`0x55`), 2 = erste Ecke gesetzt (`0x57`), 3 = Seite oder Ecke aufgenommen (`0x58`). Die Bedeutung der Zustände ist aus den Tutorialtexten erschlossen. |
| `message N` | die Meldung mit der Nummer N ist weg |
| `"Knopfname"` | der Knopf wird gedrückt (`opencratebutton`, `roompanelokbutton`, `addfurniturebutton`, `segmentdoor`, `OSDpeepmanagement`, `managementoverview`, die Knöpfe des Biodecks `OSDbiodeck…`) |
| `findportable`, `findpeep`, `findroom` | das Fenster dazu geht auf (Exe `0x56CB20`, `0x56DDC0`, `0x56DB90`); gibt es nichts Passendes, gilt die rechte Taste |

Das Panel steht wie im Original mittig, 0,175 der Bildhöhe von oben, mit weißer Linie zum Ziel (Kiste, Knopf). Liegt der Knopf neben dem Panel (Schublade des Biodecks), läuft die Linie quer, hoch, quer und um den Knopf pulsiert ein grüner Rahmen (Video des Tutorials 4; Takt geschätzt). Nimmt das Skript das gezeigte Deck weg (`disallow decks`, Tutorial 4), geht die Ansicht auf das erste freie. Aussehen nach Aufnahmen des Originals von Hand gezeichnet. `pbuffer <Variable>` schreibt die Zahl der Kisten im Puffer in die Variable (vermutet aus der Verwendung), `evaporate <Typ> <n>` entfernt Kisten.

### Sandbox

Mission 98 with `world/sandbox`: the 17 rows of the original's settings page and what the script reads of them
(`OPT_...`, [mechanik.md](mechanik.md)). The same options go to `load_mission` (includes, what a collector holds) and
`MissionRun`. `load_builds`, `load_class` and `load_moods` of the autorun blocks are read by `World` over the mission's
numbers. The time limit is checked by `MissionRun`: the best score wins (exe `0x4F4100`, a tie goes to the human,
assumed). What meteors and quakes do is under [Events](#events), computer players and their spies under
[Computer administrators](#computer-administrators). Where a script sets a crate on a crate, it goes to the nearest free
cell. `sandbox_*` checks each rule, `front_end_sandbox` the screen.

## Interface

`world/panel` draws what belongs to the mission (energy, V button, messages, trader, win and lose screen),
`world/hand` what the player does with it (pattern buffer, blueprints, build menu, build window, alien panel). Both
draw the original's art at one design pixel per art pixel, scaled by the interface factor of `gfx/layout`, and take
clicks in the same coordinates. The panel gets a click first, then the hand.

A crate opened by its window is unpacked where it stands: it needs no slot, stays on the floor until its room is laid
out and is only closed again if the plan is put away (exe `0x407D20`). Assumed: the cell under it stays taken until then.
Crates with a room's plans, a piece of furniture, a technology or a scuzzer open with the takes of
`data/Cargo/pod2 ani.SSM` (`crateopening`, `crateopen`, `crateclosing`, `folddown`, see [What moves](#what-moves)).
`World::crate_shows` holds them for the picture only, it is not part of a saved game.

`world/roster` is the management window behind the button with the alien: residents or visitors with talents, price or
rank and mood. A click on a heading sorts, a click on the same one turns the order round; an icon at the bottom lets a
race in or out, a double click leaves only that race. A click on a row opens the alien panel, where it is hired, fired
and promoted; the rank of who expects a promotion blinks, and a click on it promotes. The portrait takes the camera to
the chosen alien. Places, orders and the blinking are read from the exe (`0x541A90`, `0x543F90`, `0x53F480`), where the
window stands on the screen is assumed. Each tab keeps its own filter, and only the kinds that are there have an icon.

The tab for droids lists the scuzzers by the name of their model; a click chooses one and the portrait takes the camera
to it, a panel of its own is missing. The overview has its own art. Its bars are the means of the needs over everybody
on the station (`World::moods`), in the order of the mood pictures; the long bar takes the lowest of mind, body and soul
of each. The graph shows what came into the store and what left it in each of the last ten minutes (`World::balance`),
on a logarithmic scale up to 100000, income green over outgoings red. Every payment therefore goes through
`Energy::take`. The original draws the pie chart from how attractive each administrator's station is (`0x436B50`);
without opponents it is one disc in the player's colour, and the three places for opponents stay empty. The formulas are
read from the exe (`0x430ED0`, `0x4BDD00`, `0x4D9EA0`, `0x604D60`, `0x605170`). Assumption: the original may only write
down the minutes while the overview is open, here they always count, as its tooltip promises.

The map of the station comes out left of the energy display with the small button at its corner. `MissionPanel::draw_map`
computes it per pixel: sixteen segments clockwise from the top, the sub deck as the outer ring, ellipse and colours from
the exe (`0x5F4230`, `0x5F4AD0`, `OSD_MAP_*`). The white dot is the camera. A click on a segment of the player's glides
there with the same height and view; that the camera goes to the middle of it is assumed, and so is the green as the
player's colour. The sub deck and the middle deck each have a ring, the ring of the bio deck stays empty.

The HUD at the top left, the corner at the bottom left and the label under the pointer are the original's quads, texel
for texel, read from its draw calls at 640x480 (`tools/oracle`). The label names what the pointer rests on, after half a
second (`TOOLTIP_DELAY`). `StationScene::view` takes an `Aim`: it finds the thing drawn nearest under the pointer, else
what stands on the floor cell behind it, and lays the corners of `hilite/border1.tga` around it or around the free cell
(exe `0x6A6020`, `0x6A6530`). How the original picks a thing is not read, the triangle test is our own. Over a picture of
the interface and while a blueprint is shown there is neither label nor marks.

## Simulation

`world/world` holds the state of a played mission: rooms, scuzzers, portables, litter, energy, a round counter and per deck an occupancy grid of the whole ring (256 x 32 cells, 16 per segment). It knows no window and no renderer, a test steps it directly. The original runs its logic in rounds, 6 a second (see [oracle.md](oracle.md)); the app catches up with the clock, at most ten rounds per picture, next to the 24 camera ticks. Chance in a round comes from seeded generators of `World` and nothing depends on the clock, so the same seed and the same steps give the same state.

`world/class_data` reads `missions/00/Class Data In00.txt` (`[ROOM x]`, `[PEEP x]`, `[FURN x]`) and `build changers in00.txt` (name, description, value), then the same files of the mission's folder, which hold what differs. The exe names only `Class Data In`; `Class Data Out.txt` beside it (other recycle values) is not read.

### Energy

Read from the exe (`0x4A2180`, `0x46F4B0`, `0x4A1410`, `0x455A80`, `0x4B0F10`, `0x4A2540`) and compared with the running original (`tools/oracle/scenarios/energy.txt`: mission 1 supplies 24800, what is available is that plus the store, the store drops by 25 each time).

- **Running costs are a budget, not a consumption.** A round starts with what is stored as available. Each room costs cells x `RunningCostPerMapSquare`; below zero it adds to what is available (collector 6x8 x -100 = 4800, node 2x2 x -5000 = 20000). Nothing of this changes the store.
- **Shortage:** rooms are served in the order of their priority. The first one whose cost is more than what is left gets nothing and leaves nothing for those behind it. A room's power level (0 to 255) moves by 8 a round, it works above 127: it fails after 16 rounds without energy.
- **Priority:** the sum over the collectors (16) and nodes (4) of the same deck of strength x 65536 / whole cells between the middles, x around the ring. The furthest rooms fail first.
- **Collector:** each working one holds 100000 (a sandbox 200000, 100000 or 50000 by its energy rule). What is stored beyond that drains by at most 40 a round.
- **Node** (the power booster): takes `COLLECTOR_NODE_SPEND` (25) from the store every `COLLECTOR_NODE_STORE` (30) of its seconds, the first time at once. Its second is seven rounds (next = round + 6, due when the round is later), so every 210 rounds. If the store does not have it, the node switches off.
- `COLLECTOR_CAN_STORE_THIS_MUCH` in the tuning file is not read by the exe, the 100000 are in the code.

Not built: what the mission script adds and takes (segment upkeep, energy from content visitors: script VM), the running cost of furniture, the cost per use of a room, the debt the original keeps when more is taken than is stored. Not read: in which order the original sorts rooms of equal priority.

## Building

Kisten, Musterspeicher und Räume (`world/world`, `world/hand`).

| Raum | Typnummer der Exe | Grundriss nach Norden (längs x quer) | Deck | Modell |
| --- | --- | --- | --- | --- |
| Port | 1 | 4 x 4 | Technik | `data/Portal/portal.SSM` |
| Energiesammler | 3 | 6 x 8 | Technik | `data/Collector/collector.SSM` |
| Power Booster | 4 | 2 x 2 | Technik, Vergnügung | `data/flag/flag.SSM` |
| Recharger | 12 | 1 x 1 | Technik, Vergnügung | `data/Charger/charger.ssm` |
| Dine-o-Mat | 13 | 3 x 3 | Technik, Vergnügung | `data/Vending/vending.SSM` |
| Lavotron | 24 | 2 x 3 | Technik, Vergnügung | `data/refresh/refresh.SSM` |
| Star Dock | | 14 x 10 | Technik | `data/DryDock/drydock.SSM` |
| Fabrik | | 7 x 10 | Technik | `data/Workshop/workshop.SSM` |

| Koje | 5 | frei, je Seite ab 3, Fläche höchstens 256 | Technik | `data/bunk/bunk double.SSM` |
| One-Star-Hotel (Motel) | 21 | 4 x 3 | Vergnügung | `data/Hotels/1star.SSM` |
| Two Star Hotel (Space Inn) | 22 | 6 x 5 | Vergnügung | `data/Hotels/2star.SSM` |
| Three Star Hotel (Palace Galactica) | 23 | 8 x 6 | Vergnügung | `data/Hotels/3star.SSM` |
| Music Shop | 26 | 3 x 4 | Vergnügung | `data/shops/shops.SSM`, Meshes `shop01` |
| General Store | 31 | 3 x 4 | Vergnügung | ebenda, `shop06` (aus der Reihenfolge der Typen, vermutet) |
| Love Nest | 39 | frei, ab 3 x 3 | Vergnügung | `data/Love/love.SSM` |
| Parkbank, Laterne | | 3 x 1, 1 x 1 | Vergnügung | `data/plaza/bench.ssm`, `streetlamp.ssm` |

Die Grundrisse stehen in der Raumtabelle der Exe (Einträge zu 0x41 Byte, der Name von Typ 1 bei `0x785F89`), die Grundflächen der Modelle (Mesh `below`) passen dazu. Eine Viertel- oder Dreivierteldrehung tauscht längs und quer. Die Maße in [mechanik.md](mechanik.md) sind größer, weil sie den Rand mitzählen.

**Bauplatz** (`World::can_place`, Vorbild `0x46D520`): das Deck ist für den Raum erlaubt und nicht gesperrt; 1 <= x, x + längs <= 15, 1 <= y, y + quer <= 31; Grundriss samt einem Feld Rand teilt kein Feld mit dem Rand eines anderen Raums oder Lifts, der Grundriss liegt auf keinem anderen; keine Kiste darunter. Mit dem Original verglichen (`tools/oracle/scenarios/space.txt`, Orakel-Schritt `space`, 35 Fälle in Mission 1: Segmentwände, Deckenden, Sammler, Booster, Lifte, Deckerlaubnis).

Offen: ob das Original eine Kiste als Hindernis zählt, ließ sich nicht prüfen (im stummen Lauf legt es keine ab, und im Dekompilat von `0x46D520` steht keine Kistenprüfung). Nicht gebaut: die Prüfungen auf Personen, Wegpunkte und freie Seiten, und die Räume, die an eine Längswand müssen.

**Freier Grundriss (Koje):** zwei Klicks auf zwei Ecken, blau oder rot. Die Grenzen sind `ROOM_MIN_SIZE` (3) und `ROOM_MAX_SIZE` (16, als Fläche 16 x 16) aus `build changers`, geprüft wie in der Exe bei `0x472CF0`; Missionen setzen eigene Werte (Mission 1: 4 und 6). Mit dem Rand ist das allgemeine Minimum das bekannte 5 x 5. In der Raumtabelle stehen für die Koje außerdem 3 und 4; vermutlich sind das die Maße für den Computerspieler, sie werden nicht benutzt. 

**Gezeichneten Plan ändern** (Vorbild `0x5206C0` Klick, `0x522110` Ziehen, `0x520200` Verschieben; Tutorial 30 bis 35 und Handbuch S. 18): Nach dem zweiten Klick zeigt das Baufenster nur Accept und Decline. Ein Klick auf eine Kante oder Ecke nimmt diese Seiten an den Zeiger (auch ein Klick jenseits der Seite), ein Klick ins Innere den ganzen Plan; der nächste Klick legt ihn ab. Accept bestätigt den Plan, erst dann kommt die Möbelliste. Abweichung: das Original lässt auch einen roten Plan ablegen und sperrt erst Accept, hier bleibt er am Zeiger, bis er passt (wie beim Zeichnen).

**Fester Grundriss (Port, Lavotron, Dine-o-Mat und so weiter):** Der erste Klick legt die Blaupause nur ab, sie wartet auf Accept (Zustand `0x56`). Ein Klick an beliebiger Stelle nimmt sie wieder auf, dann hängt sie mit ihrer Mitte am Zeiger (`0x55`; belegt: `0x5206C0` und `0x520200`, Räume ohne das Bit `0x20` der Raumtabelle). Erst Accept baut, bei einer Bestellung aus dem Baumenü wird auch erst dann bezahlt; Decline verwirft ohne Kosten. Auch hier bleibt eine rote Blaupause am Zeiger, statt sich wie im Original ablegen zu lassen.

**Bogen beim Einrichten:** Solange ein neuer Raum eingerichtet wird, liegt sein blauer Bogen auf dem Boden, die Möbel stehen darüber (im Video des Tutorials 2 zu sehen). Er liegt wie jede Blaupause 10 Einheiten über dem Boden. Ein fertiger Raum, der wieder geöffnet wird, hat seinen eigenen Boden und bekommt keinen Bogen (Annahme).

**Einrichten:** Danach setzt man Kojen und Türen in den Plan, ein Klick auf ein Stück nimmt es wieder heraus, Accept baut, Cancel verwirft ohne Kosten. Eine fertige Koje öffnet der Knopf ihres Raumfensters wieder (Rechtsklick auf den Raum).

**Room window** (exe `0x54B950`, show `0x54C220`, update `0x54C5A0`; recording of tutorial 2): a right click on any room, a building site too, brings up its window; free furniture has none. Three slots on `32newmain`: power (left, not on the energy collector), edit contents (middle, only a finished room of free size; the cargo hold has its auction field there) and demolish (right, not on a star dock with a ship in it). The manual also lists repack and info, the window has no button for either. Demolish lights the two bars above the slots and the text line asks what will happen; the right bar leaves the room standing. The cargo hold and the factory share this window below their lists.

**Panels over the room window** (`RoomPanel::Show`, exe `0x54C220`, picks one by the number of the room type; only finished rooms, `SHOW_ROOM_PANELS_ON_BLUEPRINTS` is 0). Each lies 7 pixels right of the window (the price panel 6) and reaches 10 to 12 pixels down over it, as the recording of tutorial 2 shows.

| Rooms (type numbers) | Exe | Picture | What it shows | Engine |
| --- | --- | --- | --- | --- |
| Port 1, lavotron 24, love nest 39, numbers 18, 19, 25 and 32 to 36 | `0x557000` | `32berth` from y 164, 147 x 49 | price with arrows, two empty counters | built for port, lavotron, love nest |
| Berth 5 | `0x55A630` | `32berth`, 146 x 144 | sleeper of a pod with arrows to the next, text field, eject, price | built |
| Hotels 21 to 23 | `0x55BE20`, derived from the berth's | as the berth | the same for guests | built |
| Dine-o-mat 13 | `0x558560` | `32dino`, 146 x 128 | three food sources (energy, cargo, ore), two gauges, price | built |
| Sick bay 6, shops 26 to 31 | `0x5594D0` | `32manage-7` from 63/126, 146 x 70 | icon and gauge of the stock, price | built |
| Laboratory 7 | `0x560EC0` | `32room`, 146 x 253 | one button: the tech tree | not built: the engine has no tech tree screen |
| Cargo bay 10 | `0x561600` | `32room`, 146 x 253 | the five kinds of cargo | built as a list |
| Factory 11 | `0x55D080` | `32room`, 146 x 253 | six rows of the queue and what it makes | built as a list |
| Types 14 and 16 and any not named | none or `0x5581B0` (16) | | | the engine has none of type 16 |

**Who sleeps** (`engine/world/hand_panels.cpp`, `vendor.cpp`): the berth's arrows go through all bunks, the motel's only to compartments with a guest (exe `0x55C430`). The picture is the race's `32portraitN` (N from 2 in the order of the races), in an empty bunk the noise `32portraitfuzz01` to `03`; below it stands the name, for hired aliens with a star for each rank. A click on the picture throws the sleeper out (the berth's sleep ends, the motel's guest leaves through the door). The exe does it as a slap of `SLAP_PEEP_LEAVE_BERTH` (60); what else a slap does is not built. Its text field also draws name only (exe `0x55B200`).

**Food of the dine-o-mat** (exe `0x47D660`, `0x47DF30`): three switches, any number of them on, at first only the energy one. An empty food that is switched on fills itself with `VENDOR_MAX_*_LEVEL` servings: from the store for `VENDOR_ENERGY_COST`, or from one crate of food supplies or of ore in the pattern buffer. A guest gets the food in stock that does the most for its race (the sum of `MOOD_INC_USE_VENDING_MACHINE_CHEAP`, plain, `_EXPENSIVE`) and pays when it has it. The two gauges show the stock of food from crates. Assumed: an empty machine is not visited (in the original the guest shakes its head), it fills only while it has power, and a switch that is on glows in the colour the exe gives it. The samples the original names for the switches (`SFX_panel_dinomat_food1on` and so on) have no files.

**Price of a room** (`World::visit_price`, saved with the room): at first `ROOM_ENERGY_USE_COST_*` of its type (the sick bay's 200 is named by no file). An arrow moves it by 1, by 2 above 50, by 5 above 100 and by 10 above 200 (exe `0x557BA0`), between 0 and `ROOM_ENERGY_MAXIMUM_MULTIPLIER` (2) times that first price (exe `0x556E80`); the field shows five digits (exe `0x641940`). A visitor pays what is set when it goes in, in a shop when it leaves, and who cannot pay goes home. Nobody pays at a port: its panel has the field, but no routine of the port calls the payment (`0x426810`). With a price other than the first one, paying also changes the visitor's mood: `MOOD_COSTS_DOUBLE` or, below it, `MOOD_COSTS_ZERO`, each times how far the price is off (1 at double and at free), then the tip is counted from that mood (exe `0x426810`).

The price also counts when a visitor picks a place (`World::wish`). The exe (`0x433300`) scores every place and draws one by lot: what `0x433A00` expects it to do for the needs, times `ROOM_SCORE_SCALE_PER_SQUARE` (0.99) for every square of the way, and for a visitor times 1 at the first price, `ROOM_SCORE_COST_DOUBLE` (0.7) at double and `ROOM_SCORE_COST_ZERO` (1.4) for free, linear in between; a resident ignores the price. Built of that are the last two factors: among places for the same need with queues alike, the best one is taken, so a place at double price is passed over for one up to 35 squares further off. With the first prices that is the nearest, as before. Not built: the lot, the expected gain (and with it the price's share in it) and the other factors of the score. Also not built: an arrow that is held down.

**Demolish** (`World::demolish`, exe `0x523750`):

| Room | What comes back |
| --- | --- |
| finished, wear up to `ROOM_DETERIORATION_START` | the room's hardplan crate and a furniture crate for every piece |
| building site from a crate | the hardplan crate; the pieces' `RecycleValue` straight into the store |
| building site from the build menu | `RecycleValue` of room and pieces straight into the store |
| damaged | no crates; `RecycleValue` of room and pieces; a finished one goes off in an explosion |

Every door adds the room's `RecycleValue` once more (price category 8 in the exe). What a finished room gives in energy lies on its floor as pieces of rubbish (number of pieces: fittings / 4 + 5) that the scuzzers take to the recycler. Who was on the way to the room or in it lets go and stands there, prisoners of a brig included. Differences: the pieces of rubbish are counted from the fittings instead of the occupied cells, and the factory's orders and what lies in a recycler or on a shop's shelves is lost (assumption). A furniture crate goes into a room like a beamed piece.

**Bulkhead button, single pieces** (recordings of tutorial 2 and manual): a right click on a closed bulkhead the script has offered brings up the large button (`door icons/32unlock`), a left click on it buys that deck of the segment. The button (`door icons/32unlock price`) shows the price, the mission's `SEGMENT_FROM_SCRATCH_COST` (10000 unless it names another: 0 in missions 1 to 3, 20000 in folder 05, 15000 in 06, 5000 in 08), red while the stored energy is short; the click then takes it, or only says what is missing (exe `0x4FB3A0`, `0x56A100`, `0x569E10`). Every bulkhead is bought deck by deck, each for that price; with `SEGMENT_MUST_OWN_ALL` (no mission sets it) a player advances from a segment only once it has all of its decks that the script allows (exe `0x4FAF20`). On the bio deck the button comes up when the pointer's ray meets the floor past the player's own segments, which is where the wall is (a simplification). A bench or a lamp comes straight out of a `furniture_plan_crate`, also onto the engineering deck: the first click lays its blueprint, the second sets it up at once, without a scuzzer. Not built: bench and lamp cannot be turned by dragging, and the build menu offers them on the entertainment deck only (assumption).

| Regel | Beleg |
| --- | --- |
| Koje 500 (`CostToBuyFurniture`), Tür 500 (`CostToAddDoor` des Raums), Unterhalt 50 je Feld | Klassendaten |
| Mindestens eine Tür und eine Koje, Türen an einer Wand | Tutorial des Originals |
| Eine Koje belegt zwei Felder: Kapsel und davor die Rampe | Boden im Modell, vermutet |
| Auch die erste Tür kostet; eine entfernte Koje bringt `RecycleValue`, eine entfernte Tür nichts | vermutet |

Die Koje wird Feld für Feld aus den Teilen des Modells gesetzt: `floor` je Feld (liegt 64 unter dem Stationsboden), `wall in` und `wall out` je Außenkante, `corner` an den vier Ecken, an einer Türkante stattdessen `doorframe`, `door left`, `door right`; je Koje `bunk base` samt Rampe, `bunk pod`, `bunk door`, `bunk inner`. Die Teilenamen sucht auch die Exe (`0x615910`). Nicht gebaut: Erreichbarkeit der Stücke von der Tür aus, laufende Kosten der Möbel.

**Kisten und Musterspeicher:** zehn Plätze. Ein Klick auf eine Kiste beamt sie hinein, ein gewählter Platz und ein Klick auf ein freies Feld setzt sie ab. Auspacken lassen sich `hard_plan_crate` und `scutter_crate`: beim Plan liegt die Blaupause mittig unter dem Zeiger, blau auf gültigem, rot auf ungültigem Grund, der Klick legt sie ab, Accept setzt den Raum ohne Kosten als Baustelle und verbraucht die Kiste, Abbrechen (Knopf oder rechte Maustaste) kostet nichts. Aus der Scuzzerkiste steigt auf dem gewählten freien Feld ein Scuzzer. Die Zähler (`port_count`, `vendor_count` usw. der Missionsskripte) liefert `World::count`, sie zählen nur fertige Räume.

Jede Kiste ist dasselbe Modell mit dem Bild ihres Inhalts aus `data/Cargo/cargo types` (Exe `0x635A70`). Die rechte Maustaste auf einer Kiste öffnet ihr Fenster, der Klick auf das Bild darin packt sie aus.

### Beaming

`world/beam.cpp`. Not only crates go into the pattern buffer: a click beams up scuzzers, furniture and the dead as well, a click on the floor puts them down again. There they are a `PortablePlacement` of the types `kBeamedScuzzer`, `kBeamedPiece` and `kDeadBody`; a body on the floor is one, too.

| Rule | Source |
| --- | --- |
| Every object says itself whether it can be beamed up. Living peeps never can, a body can once its death has been played | exe, virtual slot `0x70`: `0x4328F0`, `0x426320`; the guide on the disc: only what is not sentient |
| Beaming costs no energy, up or down | exe `0x4D65E0`, `0x4D6B90` |
| A scuzzer always can. It gives up its job, the crate it carries stays behind and somebody else brings it to where it was to go | exe `0x442940`, `0x4424A0`; that the order goes on is assumed |
| Put down it has at least `SCUZZER_BEAMING_GIVES_THEM_CHARGE` (50 of 10000) in its battery | exe `0x4D6B90` |
| Furniture can while nobody uses it, doors cannot. It goes into any room of free size it belongs in and fits into; what hangs on a wall turns to it | exe `0x414CC0`, `0x473140` |
| The last bunk or the last health charts can go as well: the room then has no place until there is a new one | assumed |
| Who dies falls (take `0x55`, `diefromhunger`) and lies there until one round in 2048, by its number, the body bursts | exe `0x426320`, `0x40E660` |
| Bodies are in nobody's way, but no room is built over them. Who dies inside a room lies in front of it | assumed |
| `scutter_count` includes the scuzzers in the pattern buffer | assumed |

**Furniture standing free** (`World::beam_free`, `can_stand`): bench, lamp and litter bin are single pieces in the original and are rooms of their own here (`room_is_furniture`). A click on one beams it up as a `kBeamedPiece` with its type as content and takes the room out of `rooms_`; the rooms behind it move up, so the indices peeps (`target`, `bin`), scuzzers and recycler arms hold are moved with them (`erase_room`). It stays while a peep is on its way to it or a scuzzer has it as its job. Put down it needs nothing but free floor cells, no outline of its own and no distance from walls, as the original checks only the cells and its navigation map (`0x473140`, `0x413900`). Out of the buffer it is blue or red over the cells the pointer is on, centred like any blueprint of fixed size.

| Rule | Source |
| --- | --- |
| A click that cannot beam something up (a door, a piece in use, a body still dying) shows `Cannotbeamup` in the line at the bottom and plays `general/cannotbeamup.TFA`; a full buffer gives `Patternbufferfull` and its voice, `Hand::refuse`, `MissionPanel::say` | exe `0x4D65E0` (text ids `0x9B32C8`, `0x9B32CC`), `0x508FB0`, `0x539EA0` |
| What is in a litter bin goes with it | assumed |
| The clock and the image projector hang on walls and stay in rooms | assumed: the engine has no wall free of a room for them |

Not built: the beams themselves and their sounds.

**Spätere Bauplankisten:** Mission 1 legt die Pläne für Lavotron, Dine-o-Mat und Recharger erst nach Zielen ab. Ohne Skript-VM sammelt `load_mission` den ersten solchen Befehl je Raumart, und nach jedem fertig gebauten Raum fällt die nächste bekannte Kiste in die Station, nach der Koje erst ab fünf Schlafplätzen (`berth_count > 0`, `bunk_count > 4` im Skript).

**Zeigen:** `pick` schneidet den Sehstrahl durch den Bildpunkt mit dem Zylinder des Bodens (oder einer Höhe darüber) und liefert Gitterkoordinaten. Wie die Blaupause aussieht, steht im nächsten Absatz. Die Leiste mit den zehn Plätzen erscheint, sobald etwas im Speicher ist, und ist eine eigene, einfache Fläche, noch nicht die Oberfläche des Spiels.

**Aussehen der Blaupause** (`StationScene::draw_ghost`, was gezeigt wird, sagt `Ghost::look`):

| Teil | Beleg |
| --- | --- |
| Bogen 10 Einheiten über dem Boden (`BLUEPRINT_HEIGHT`), Bild `data/blueprint/blueprint01` bis `04` nach der Nummer der Raumart; fester Grundriss: einmal über die Fläche und mit dem Raum gedreht, freier Grundriss: alle 6 Felder wiederholt | Exe `0x5BD470` |
| Passt der Plan nicht, ist der Bogen dunkelrot, verbotene Felder schwellen in 32 Runden auf und ab | Exe `0x5BD470` |
| Modell in zwei Durchgängen: erst grau und durchsichtig, auf 0,88 verkleinert und zum Auge gezogen, mit Tiefe; dann dasselbe Modell in Blau oder Rot, von dem nur der Umriss übrig bleibt | Exe `0x5BD0B0` |
| Rand von einem Feld um den Plan, blau oder rot, bis Accept | Exe `0x614710`; Farben aus dem Video gemessen |
| Gewähltes Möbelstück als blaues oder rotes Modell über seinen Feldern | Video |
| Helligkeit der Flächen; die beim Einrichten gesetzten Möbel stehen in ihren eigenen Bildern auf dem Bogen | nach Augenmaß; Video |
| Pfeile (`data/arrows/arrows.SSM`, ohne eigenes Bild) an den Seiten eines freien Grundrisses, die dem Zeiger folgen: beim Aufziehen und Ziehen die gezogenen Seiten, beim Tragen alle vier; je ein halbes Feld außerhalb, 128 Einheiten hoch | Exe `0x6141A0`; welche Seiten: `0x522110` und `0x5206C0` |
| Am gewählten Möbelstück je Benutzungsplatz ein Kegel mit `glow.tga` (unten 128, oben 64, 64 hoch, blau oder rot), darüber in 32 Höhe ein Pfeil, der zeigt, wie es benutzt wird; dreht mit dem Möbel | Exe `0x5D8640`; Plätze aus der Formtabelle, `0x412CF0` |
| Farbe der Pfeile: ein Braungelb, die Seitenflächen dunkler | an Bildern des Originals gemessen, die Beleuchtung der Exe ist nicht nachgesehen |

Für den ersten Durchgang schreibt ein durchsichtiges Dreieck mit `Triangle::deep` trotzdem seine Tiefe. Welche Felder verboten sind, sagt `World::blocked_cells`.

## Handel und Fabrik

**Händler** (`world/mission_run`): `trader <datei.csv>` zieht für jede Ware den Verkaufs- und den Ankaufsprozentsatz aus den Spannen der Datei und zählt `price adjust` zu beiden (Exe `0x57BDC0`). Der Preis ist der Listenpreis mal diesem Prozentsatz; Waren haben die Listenpreise `CARGO_BASIC_RRP_0001` bis `0008` in der Reihenfolge der Frachttypen der Exe (Industrie, Medizin, Nahrung, Hardware, Technik, Luxus, Erz, Schwarzmarkt). Wie viele Stück er verkauft und ankauft, sind zwei eigene Zahlen, verteilt nach je einer Spalte; was er ankauft, dann mindestens fünf je Ware. Arona handelt jederzeit, jeder andere nur bei fertigem Star Dock und einem eingestellten Targ am Comsensor; sonst dreht er ab, und eine Zeile (`Trade.txt`, `ShipDetected`) sagt, dass ein Schiff in der Nähe war (Exe `0x57E1F0`). Dasselbe gilt, wenn Dock oder Comsensor wegfallen, solange sein Ruf noch offen ist (`0x57DC10`). Die Händler würfeln mit eigenen Würfeln, damit eine längere Warenliste nichts am `rnd` des Skripts verschiebt. Während ein Händlerschiff da ist, liegt ein Frachter im Dock (Meshes `carrier` und `cargopod` aus `data/DryDock/ships.SSM`, die Lage vermutet).

**Fabrik** (`World::produce`): bis zu neun Aufträge (Exe `0x47F460`), bezahlt bei der Bestellung mit `CARGO_BUILD_GENERIC_PERCENT`, `_SCUTTER_PERCENT` oder `_HARDPLAN_PERCENT` des Listenpreises; der letzte Auftrag lässt sich gegen volle Erstattung zurücknehmen. Bis zu vier eingestellte Salthogs arbeiten daran, die fertige Kiste steht neben der Maschine. Vermutet: die Arbeit je Kiste (`CARGO_BUILD_ENERGY_TO_LABOUR` Prozent des Preises, je Salthog Talent + 1 in der Sekunde) und die Liste der herstellbaren Dinge (Waren, Scuzzer, Pläne der baubaren Räume). Das Fenster der Fabrik ist eine eigene, einfache Liste.

Gekauftes geht in einen Frachtraum mit freiem Platz, sonst auf den Boden (Exe `0x405260`). Verkauft wird aus dem Musterspeicher, vom Boden, dann aus dem Frachtraum (Reihenfolge angenommen).

## Cargo hold

`world/cargo`. Its dice are the world's own (`World::decay_`), so that nothing else shifts when something spoils.

| Rule | Source |
| --- | --- |
| Every crate but junk and damaged goods spoils. Its clock runs from `CARGO_ROT_TIMER` seconds plus 0 to 31 after it came up, then every `CARGO_ROT_TIMER` seconds | exe `0x4061B0`, `0x406630`; defaults 10 s and 0.02, `missions/00` has 5 s and 0.01, mission 3 has 10 s |
| On the floor it rots by `CARGO_ROT_RATE` each time, in a hold it recovers by twice that, in the pattern buffer and in a scuzzer's arms nothing happens | exe `0x406730` |
| At 1 it becomes a crate of damaged goods in the same place, worth `DAMAGED_GOODS_RECYCLE_PERCENTAGE` of what it would have brought in the recycler | exe `0x409070` |
| From a half on the mould shows: `degen_trashed.tga` over the picture of the crate | exe `0x635C70`; the strength in eighths is ours |
| The hold is a room of 4 x 5 cells, not of free size. It has to stand at one of the two long walls of the hull with its back to it (`room_at_wall`) | exe `0x46D520`, flag 8 |
| It has 36 places in six rows of shelves | exe `0x576BE0`, `CARGO_*` in the tuning |
| Scuzzers stow what has stood on the floor for 180 rounds and nobody wants elsewhere (`Scuzzer::Job::kStow`). At the cell beside the barrier one waits for it to open (40 of 2048 units a round up to 540), drives 384 units in, puts the crate down and backs out | exe `0x440940`, `0x441AA0`, `0x43F2F0` |
| With no hold on its own deck a scuzzer stows in one on another deck and takes the lift with the crate. Things on another deck stand far behind everything on its own in the choice. A scuzzer low on battery on a deck without a charger rides to one (the ride for it assumed) | exe `0x43F2F0`, `0x4409D0`, `World::stow_hold`, `charger_elsewhere` |
| A click on the hold, left or right, opens its window (the tutorial's "findroom cargo_bay" is the right one) with five kinds to choose from: hardplans, equipment (furniture and its plans), technology, droids and basic cargo, each with its number. A kind lists what lies there of it, a click on a row beams one into the pattern buffer. A crate from the buffer dropped onto the hold goes in | recordings of tutorial 3 |
| A crate that comes in gets a free place picked by chance and lies waiting. The droid fetches the one a scuzzer has just put down, else looks at one place a round; it flies with 22 units a step (four steps a round) and turns by a sixteenth of the way left, draws the crate in beside it and pushes it into the shelf. Without power it stands still | exe `0x5752D0`, `0x575800`, `0x576460`, `0x576640`, `0x5750F0` |
| Droid and barrier are the meshes `cargo droid` and `barrier` of `cargo.SSM`; the crate rides `CARGO_POD_OFFSET_*` in front of it, the barrier swings about `BARRIER_PIVOT_Y`/`_Z`; resting, the droid bobs by 17 units | exe `0x61C980`, `0x61C730` |
| With something from the pattern buffer in hand a click on the middle slot of the window's panel auctions it for `AUCTION_SECONDS` (40). Only other players bid; with none of them it goes back into a hold, or the buffer, and VAL says that nobody bid | exe `0x573690`, `0x573C30` |
| No flag hangs behind it | recordings of tutorial 3 |

Assumed: the row "<<" that leads back to the five kinds (the recording does not show the way back) and that the droid's picture rate in the exe is 30 a second. Missing: bidders in an auction (they come with the computer players of mission 6) and the sound of droid and barrier.

The segments (`World::span`, one run per deck): 0 is the one the mission starts with, those before it count down from -1, and so do their cells. The script's numbers go around the whole ring; `World::segment_numbered` turns them into ours the short way round. Either neighbour can be opened once `unlock` has offered it, with the button a right click on the bulkhead brings up.

## Scuzzers

`world/scuzzers.cpp`. Ein Scuzzer steht auf einem Feld seines Decks, geht in vier Richtungen um Räume und Kisten herum (Breitensuche über das Raster, der Ring schließt sich nicht: durch ein offenes Schott geht es ins nächste Segment) und sucht sich Arbeit in dieser Reihenfolge, bei gleicher Art die nächste: sich laden, eine Kiste tragen, bauen, reparieren, Müll zum Recycler bringen, Müll und Leichen aufheben, einen Mülleimer leeren oder eine Kiste in den Frachtraum bringen. An einem Raum wird von den freien Feldern daneben gearbeitet, mehrere Scuzzer bauen am selben Raum.

| Regel | Beleg |
| --- | --- |
| Raum: je Grundfeld 255 Bauarbeit, ein Scuzzer leistet je Runde `SCUTTER_BUILD_RATE` (15, nur als Vorgabe in der Exe) x 4 | Exe `0x46F860`, `0x441790` |
| Baustelle in drei Dritteln der Arbeit, siehe unten | Exe `0x5BCA40` |
| Ein unfertiger Raum gibt und nimmt keine Energie und zählt nicht | vermutet |
| Abnutzung je Benutzung `FURNITURE_DETERIORATION_RATE`, repariert ab `..._FIXIT`, je Runde `..._FIX_RATE` x 4 | `build changers`, Faktor aus `0x441110` |
| Akku und Zustand `SCUTTER_BATTERY_SIZE`; je Sekunde sinkt der Akku um 2, der Zustand um 1 | Zeile `(Scutter)` unter `MOOD_INC_DEFAULT` in `moods in<NN>.txt` |
| Laden, sobald der Akku unter `SCUTTER_BATTERY_LOW` oder der Zustand unter `SCUTTER_FIXEDNESS_LOW` liegt; am Recharger `SCUTTER_CHARGE_COST` für den Akku und noch einmal für den Zustand | `build changers`, Exe `0x442220` |
| Müll sind Kisten der Art `junk` und `litter`, beide 10 E wert (`JUNK_DEFAULT_VALUE`); `junk_count` zählt beide | Exe `0x41B160`, `0x4F3F40` |
| Ein Scuzzer trägt bis zu 10 Stück (`SCUTTER_MAX_JUNK`). Ist er voll und liegt noch Müll herum, leert er sich in einen Recycler, der läuft; gibt es keinen, räumt er weiter auf und das Aufgehobene ist verloren | Exe `0x442020`, `0x440470` |
| Was der Spieler gerade abgelegt hat, rührt für `SCUZZER_LEAVE_CRATES_ALONE_TIME` (10, nur als Vorgabe in der Exe) x 6 Runden kein Scuzzer an | Exe `0x4D6B90`, `0x43F2F0` |
| Beim Leeren wird nur die Stückzahl zurückgesetzt, nicht der Wert: jede Ladung bringt die Summe aller bisherigen. Ein Fehler des Originals, übernommen | Exe `0x4423B0` |
| Durch ein Schott geht es nur zwischen den Flügeln, die Felder werden von der Mitte nach außen frei | Exe `0x4F9110` |
| Ein Feld in zwei Runden, Laden 18 Runden, Aufheben 12 Runden, Leeren 3 Runden | vermutet |
| Ein leerer Scuzzer bleibt stehen | vermutet |

Die Vorgaben der Tuning-Werte, die keine Datei nennt, stehen in der Exe an der Stelle, die den Namen anmeldet. Gezeichnet wird `data/scutter.ssm` (MkI) mit den Takes `stand`, `Walk`, `work`, `work2`, `sweep`, `throwobject`, `charge`, `boxstand`, `boxshuffle`, Müll ist je Stück ein Teil aus `data/Garbage/garbage.SSM` (Müllkisten) oder `vending garbage.SSM` (Abfall der Gäste), ausgewählt nach der Nummer (Exe `0x402EA0`). Die getragene Kiste sitzt zwischen den Händen des Modells, kleiner als am Boden; `SCUTTER_CARRY_X`, `_Y`, `_Z` (42, 225, 179) der Exe sind noch nicht gedeutet.

**Baustelle** (`StationScene::raise`, `rises`): Die Höhe, bis zu der ein Modell gebaut ist, läuft in jedem Drittel der Arbeit vom Boden zu seiner Oberkante; was in einer Grube liegt, ist von Anfang an dabei (Video: der Boden des Recyclers ist nach Sekunden Gerüst). Ob die Exe die Grube zur Höhe des Modells zählt, ist nicht geklärt.

| Teil | Beleg |
| --- | --- |
| Solange niemand gearbeitet hat: Bogen ohne Rand und darauf das Modell durchsichtig mit Umriss wie bei der Blaupause | Exe `0x614B60`, Video des zweiten Tutorials |
| Erstes Drittel: unter der Höhe das Gerüst (`data/building/3and1.tga`), darüber die Blaupause. Die Exe füllt darüber zusätzlich flach blau (`0x80000080`); im Video ist davon am wachsenden Modell nichts zu sehen, weggelassen | Exe `0x5BCA40`, Video |
| Zweites Drittel: unter der Höhe wächst das Innenleben (`internals.tga`) ins Gerüst | Exe `0x5BCA40` |
| Letztes Drittel: unter der Höhe das fertige Modell, darüber Innenleben und Gerüst | Exe `0x5BCA40` |
| Möbel eines Raums mit freiem Grundriss bleiben blau (`0x80000080`), bis der Raum steht; der Raumboden wächst auch unter ihnen | Video; der Boden darunter vermutet |

Die Höhe wird an den Dreiecken geschnitten; die Zeile des Originals, die je nach Dreieck das zweite Gerüstbild `2.tga` wählt (`0x5BCE30`), ist nicht nachgebaut.

Nicht gebaut: Scuzzer MkII und MkIII, Security Scuzzer, die Oberfläche zum Befehlen (Kisten tragen geht über `World::carry`), Abnutzung durch Benutzer und neuer Müll (kommen mit den Bewohnern, Schritt 5), andere Decks als das Technikdeck.

## Besucher und Bewohner

`world/peeps.cpp`. Salt Hogs und Greys kommen durch den Port, gehen wie die Scuzzer von Feld zu Feld und suchen den Raum für das niedrigste Bedürfnis, das unter seiner Grenze liegt: Toilette im Lavotron, Nahrung am Dine-o-Mat, Schlaf im Berth (so viele Plätze wie Kojen, betreten durch die Tür). Vor einem vollen Raum steht eine Schlange: ein Peep je Feld, in der Reihenfolge, in der sie ihren Platz erreicht haben. Ihr Kopf ist die Tür des Berth, sonst das Feld mitten vor der Vorderseite (+y des Modells), von dort geht sie gerade weg und um Hindernisse herum. Am Dine-o-Mat sieht man den Peep: Knopf drücken (`pressbutton`), kurz stehen, Essen nehmen (`getitem`). In das Lavotron und in eine freie Koje geht er hinein (`Walk`) und ist dort außer Sicht. Die Bedürfnisse sind die neun Spalten der Stimmungsdatei (mind, body, soul, love, nourishment, sleep, fun, toilet, drunkness), 0 bis 10000. Besucher gehen, wenn mind auf `CUTOFF_LEAVE` fällt oder das Geld für den nächsten Raum fehlt. Einstellen macht aus einem Besucher einen Bewohner, Feuern macht ihn wieder zum Besucher; im Bild wählt ein Klick auf den Peep ihn aus, darüber stehen Hire oder Fire.

| Regel | Beleg |
| --- | --- |
| Gelesen wird `moods in<NN>.txt`, die Mission überschreibt `missions/00` je Block und Art | Exe `0x4BE3F0`; `moods out` geht einen anderen Weg (`0x4BEEB0`) |
| Werte bei Ankunft `MOOD_AT_BIRTH`, je Sekunde `MOOD_INC_DEFAULT`, `MOOD_BAD_*` unter `CUTOFF_BAD_*`, beim Benutzen `MOOD_INC_LAVOTRONING`, `..._RESTING` (je Sekunde), `..._USE_VENDING_MACHINE` (einmal), dazu `MOOD_HIRED`, `MOOD_FIRED`, `MOOD_UNABLE_TO_LEAVE`, `MOOD_GONE_FOR_A_PISS` | Stimmungsdatei; welcher Block wann gilt, folgt aus den Namen und ist vermutet |
| Ankunft: `<art>_every` Sekunden im Schnitt, bis `<art>_max` | Exe um `0x4F4DA4` und `0x4210D0`; das Original würfelt, hier genau alle `every` Sekunden |
| Salt Hogs kommen, sobald der Plan des Lavotron da ist (`set salt_hog_every 10` im selben Block) | `mish01.txt`; das Skript selbst läuft noch nicht |
| Preis zum Einstellen: `PEEP_COST_HIRE_SCALER` x (skill + dedication + loyalty)² + 50 | Exe `0x432A60` |
| Skill, Dedication, Loyalty je 0 bis 5, gewürfelt bei der Ankunft: `rand % 22` mit Grenzen 6, 11, 15, 18, 20, niedrige Werte häufiger; das Skript (`place_peep ... skill N`) geht vor | Exe `0x435650`; der Startwert des Würfels ist hier fest, bei der Beförderung siehe unten |
| Im Lavotron und im Berth unsichtbar, am Dine-o-Mat Knopf, Warten, Nehmen | Exe `0x462B10`, `0x452760`, `0x47DF30` |
| Vorderseite von Dine-o-Mat und Lavotron | Tür des Lavotron-Modells; Blickrichtung am Automaten aus Exe `0x47DF30`, `0x42AA10` |
| Ein eingestellter Salt Hog ohne dringendes Bedürfnis arbeitet am Recycler, solange dort Müll wartet und ein Sammler läuft: bis zu vier zugleich, jeder an seiner Seite der Maschine. Je Durchgang nimmt er skill + 1 Stück, ihr Wert wartet auf den Schuss des Arms, siehe [Recycler](#recycler); dabei gilt `MOOD_INC_WORK` | Exe `0x43C8D0`, `0x46A540`, `0x46A820`, `0x46A8E0` |
| Ein Durchgang am Recycler (`fix`) dauert 6 Runden | Länge des Takes; `MOOD_INC_WORK` je Sekunde ist vermutet |
| Krank verliert ein Peep je Sekunde die Werte seiner Krankheit, siehe [Sick bay and diseases](#sick-bay-and-diseases) | Stimmungsdatei |
| Eine Behandlung dauert 9 + 10 x (6 - skill) Bilder zu 1/30 s und danach 50 Runden, kostet 50 E und bringt `MOOD_INC_CURING`; gesund ab `CUTOFF_ILLNESS` | Exe `0x477850`, `0x47A260` |
| Lebenslauf (`world/cv`): Zufall mit der Nummer des Peeps als Startwert; 1 von 50 hat einen eigenen Namen, sonst Name aus drei Teilen, ein bis drei Hobbys nach Gewicht, Planet, Vorstrafe | Exe `0x53ED30`, `0x53EE60`; `hobbies.nam` |
| Kosten der Beförderung: `PEEP_COST_HIRE_SCALER` x (3 x (Stufe + 1))² + 50, geteilt durch 10 | Exe `0x432A90` |
| Beförderung: Rang 0 bis 5, Beginn bei 0, nur für Bewohner; bringt `MOOD_HIRED` | Exe `0x431810` |
| Erwarteter Rang: ein Drittel von skill + dedication + loyalty, nie unter dem eigenen; je fehlendem Rang gilt `MOOD_INC_UNDERRANKED` | Exe `0x4329A0`, `0x4272A0`; der Takt von einer Sekunde ist vermutet |
| Bewohner lernen: alle 10 bis 20 Minuten steigt eines der drei Talente um 1, bis 5; der erste Zeitpunkt wird bei der Ankunft gewürfelt | Exe `0x4272A0`, `0x435650` |
| Schlange in gerader Linie, ein Feld je Peep | vermutet; wie das Original die Wartenden stellt, ist nicht gelesen |
| Besucher zahlen `ROOM_ENERGY_USE_COST_<Raumnummer>` in den Energiespeicher, Bewohner nichts | `build changers`, `docs/mechanik.md`; der Geldfluss in der Exe ist nicht gelesen |
| Geld bei Ankunft: Mitte zwischen `POOREST` und `RICHEST` | Stimmungsdatei; die Verteilung ist vermutet |
| Ein Platz am Dine-o-Mat und im Lavotron, 24 Runden am Automaten, ein Feld in zwei Runden, ohne Ziel ein Spaziergang | vermutet |

### Vergnügungsdeck

Tasten 1 und 2, die Deckknöpfe und die Ringe der Karte wechseln das Deck; das Skript sperrt und öffnet es (`disallow decks`, `allow decks`). Boden aus `data/flooring/pleasure deck`, Rumpf `data/hull2` (am Video abgelesen: helle Wand; welches Deck welchen der beiden Rümpfe lädt, ist in der Exe nicht gelesen).

| Regel | Beleg |
| --- | --- |
| Peeps und Scuzzer wechseln das Deck an einem Lift. Sie sind sofort drüben und kommen mit einer halben Drehung heraus. Auf dem neuen Deck erscheinen sie 16 Runden lang und tun so lange nichts, auf dem alten verschwinden sie 32 Runden lang | Exe `0x4638E0`, `0x423AB0`, `0x5CBA90`, `0x5CC0B0` |
| Verzerrung der Fahrenden (`station.cpp`, `suck`): nach oben wird die Figur zum Faden in die Länge gezogen, nach unten in den Boden gesaugt, beim Ankommen rückwärts; der verzerrte Teil wird dunkel. Der Ton der Fahrt fehlt | Exe `0x5CC200` |
| Ein Raum auf dem anderen Deck gilt als um `ROOM_SCORE_DISTANCE_FOR_CHANGE_DECK` Felder weiter entfernt | Tuningdatei; die Bewertung der Räume im Original (`0x433A00`) hat mehr Glieder |
| Hotels: zwei Gäste im Motel, je drei in Space Inn und Palace, `MOOD_INC_HOTEL_ONE`, `_TWO` oder `_THREE` je Sekunde, bis der Schlaf voll ist. Wo die Zeile einer Rasse keinen Schlaf bringt (Gem Slug im Motel), geht niemand von ihr hin; das Original bewertet so ein Haus mit null | Exe `0x45F850`, `0x4600C0`, `0x784C1C`; Moods-Datei |
| Tür des Space Inn: eine runde Schale, die sich um 180 Grad um ihre Achse dreht. Tür des Palace: zwei Flügel, die um ihre Breite zur Seite fahren. Beide haben 4 Fenster und 4 Abteile. Angenommen: wo der Gast hinläuft (aus den Meshes) | Exe `0x625D10`, `0x626230` |
| Tür der Hotels (Motel): öffnet in 5 Runden, der Gast geht hinein, sie schließt, er nimmt eines von 9 freien Abteilen; nach dem Schließen 7 Runden Pause. Die Hälften drehen sich um 180 Grad, die obere fährt um ihre Höhe hoch, die untere in die Plattform. Fenster `roomNN` leuchtet (`windowon`), solange Abteil NN belegt ist, sonst `windowoff` | Exe `0x45FA70`, `0x4600C0`, `0x625670`; Werte `HOTEL_DOOR_OPEN_RATE`, `HOTEL_DOOR_DELAY` |
| Lavotron: die Lampe zeigt `refresh engaged`, solange jemand drin ist, sonst `refresh vacant`. Die Tür bewegt sich nicht | Exe `0x626D70` |
| Laden: drei Kunden, 80 Runden, dann einmal `MOOD_INC_SHOPPING_*`. Bestand `SHOP_MAX_STOCK_LEVEL_*`; ist er leer, füllt ihn der nächste Kunde für `SHOP_STOCK_RECHARGE_COST_*` aus dem Speicher | Exe `0x475B80`, `0x476F60`, `0x476080`. Bezahlt wird am Ende |
| Ladendiebstahl: ein Krimineller geht mit der Wahrscheinlichkeit Verbrechen / 255 ohne zu zahlen. Gerufen werden nur Polizeidroiden in Hörweite (bei einem Angestellten auf dem ganzen Deck), die Sicherheitszentrale würfelt nicht | Exe `0x476F60`, `0x433F70` |
| Love Nest: offen nur mit einer angestellten Siren auf dem Sessel, je Liebesbank ein Gast, ohne Bank einer | Exe `0x464400`, `0x464490` |
| Parkbank und Laterne sind Zierde | vermutet: die Tuningdatei hat für sie keinen `MOOD_INC`-Wert |

Offen: die übrigen Räume des Decks.

Offen: Greys kommen in Mission 1 erst in der zweiten Etappe (`set grey_every 20`), die ohne Skript nicht erreicht wird. Drunkness hat noch keinen Raum, Soul nur den Star Temple. Die Türen von Lavotron und Koje bewegen sich nicht, die Lifte sind stumm. Außerhalb der Schlange teilen sich Peeps beim Gehen ein Feld.

## Recycler

`world/recycler.cpp`. Alles, was der Spieler aus dem Puffer auf den Recycler legt, ist weg und wartet dort als Stückzahl und Wert (`Room::units`, `value`), auch wenn der Raum gerade keine Energie hat. Der Arm (`Arm`) bringt die Energie zum Sammler: `World::swing` rechnet je Runde 16 Schritte.

| Regel | Beleg |
| --- | --- |
| Stück je Art: Tote, Scuzzer und Möbel 20, Müll 1, Ware und Unbekanntes 10, verdorbene Ware 5; Pläne, Technologie und Scuzzerkisten Wert / 200, das kann 0 sein | Exe `0x46B480` |
| Wert: `RecycleValue` von Raum, Möbel, Scuzzer oder Art des Toten, Technologie wie ihr Raum, Ware Listenpreis x `CARGO_BUILD_GENERIC_PERCENT` | Exe `0x408E70` bis `0x408ED0`, `0x409140`; die Tabelle `0x7EADB0` füllt `0x46A099` |
| Je Durchgang eines Salt Hogs geht die Klappe seiner Seite einmal auf und zu: 64 Schritte, je Runde einer, beim ersten Mal auf mit zweien. Ist sie zu, gilt das als ein Schuss | Exe `0x46B450`, `0x46A8E0` |
| Der Arm dreht sich zum Sammler, zielt 12 Runden und schießt; dabei kommt alles an, was wartet. Dann 40 Schritte Pause, und ohne weiteren Schuss zurück in die Ruhelage | Exe `0x46A8E0` |
| Welchen von mehreren Sammlern er nimmt: hier den ersten, der läuft | vermutet |
| Flamme an der Mündung: drei Kegel mit `specialfx/cloudcircular.tga`, die Helligkeit wächst beim Zielen | Exe `0x61C15C`, `0x648EA0`; Aufnahme des Originals |
| Der Schuss fliegt 10 Runden bis 512 über den Boden des Sammlers und zieht Funken nach | Exe `0x60A280`; das Verblassen der großen Funken ist vermutet |
| Der Müllberg hebt sich mit der Stückzahl, höchstens um 345 | Exe `0x61BC10` |

Kriminelle: Ankommende sind es zu `PEEP_CRIMINAL_PROBABILITY` Prozent, `place_peep ... criminal` immer, die Stufe wird gewürfelt (1 bis 127, Exe `0x435650`). Vor jeder Arbeit ist es mit Stufe / (`CRIMINAL_DOES_A_CRIME_EVERY_X_SECONDS` x 5) ein Verbrechen (`0x428010`). Der Salt Hog, auch ein Besucher, behält dann die Hälfte (`0x43C8D0`): sie wird ihm aus dem Energiespeicher ausgezahlt, und nur die andere Hälfte geht an den Arm. Der Station bleibt davon also nichts, wie im Original.

Nicht gebaut: der Diebstahl in der Fabrik und die Verbrechen der anderen Arten; die Geräusche des Arms.

## Sick bay and diseases

`World::attend`, `bay_for` and `bay_place` in `world/peeps`. Read in the original: whoever has a disease or a body below `CUTOFF_ILLNESS` goes to a sick bay, a hired Grey without a need of its own goes to a free diagnosis unit (`health_charts`). A patient takes one with a doctor, else a couch; from the couches the weakest goes first. Without a sick bay to go to, the ill carry on like anybody and leave when fed up: the original's choice of a room (`0x4272A0`, `0x433300`) asks for no disease, and the low mood is looked at first. Whoever stands about ill would chat all day and start an epidemic.

| Rule | Source |
| --- | --- |
| Diseases have the numbers 1 to 12 of the exe's own list, `infected 5` is the cold. Each lowers the values by its `MOOD_INC_DISEASE_*` a second | exe `0x5C44D0`, mood file |
| The doctor calls the droid down beside itself, types at it 6 - skill times (10 frames of 30 a second each), then it hovers over the patient's head and works for 50 rounds, the flight included. The patient is let go once the droid is home again; if doctor or patient are gone it breaks off (`World::tend` in `world/sickbay`) | exe `0x41A190` |
| The droid waits 384 above the middle of the charts and stands 160 high beside the doctor, 128 towards the wall. It flies in four steps a round, each a sixteenth of the way left and at most 10 units | exe `0x4786D0`, `0x49EE90` |
| Then `MOOD_INC_CURING`; with a body of `CUTOFF_ILLNESS` or more the patient is cured and pays 200, else `MOOD_BAD_CURE` and it comes again. Residents pay nothing | exe `0x4796E0`, price `0x46C700` |
| Before that, whoever is still too weak goes on with its doctor to a free piece for the hard cases and is given `MOOD_INC_CURING` there again: `dispenser`, `medi_bed` or `x_ray_machine` (`World::go_on`). The doctor works 6 - skill times, 15 frames at the bed and 18 at the other two. Supplies and price count once a visit | exe `0x478F20`, `0x41A190`; that they take the next one in the list is assumed |
| The player can put these three up once their plan is known, from a `furniture_plan_crate` of a trader or from the script (`World::can_furnish`) | script, trader lists |
| The unit is `monitor` with the flying droid `medterminal`, both of `sickbay double.SSM`; `medidroid.SSM` is the Medi Bed. Each piece has a red plate for the patient and a yellow one for the doctor | exe `0x5DD250`; the plates from the models and recordings |
| A visitor whose mood is above six tenths adds what is above as a share of the price, in every room that costs something | exe `0x426810` |
| A price other than the first one changes the mood of the visitor who pays it (`MOOD_COSTS_DOUBLE`, `MOOD_COSTS_ZERO`) | exe `0x426810`, moods file |
| A medical crate lasts for 20 treatments. If the sick bay has none, it takes one from the pattern buffer, else each treatment costs 50 energy. Without that energy too the patient is cured all the same and pays nothing | exe `0x47A260` |
| A body below `CUTOFF_DIE` is death | exe `0x430ED0` |
| The numbers after `infected` say which transports a peep belongs to; `curedsofar`, `deathssofar`, `arrivalssofar` and `departuressofar` count each apart | script and exe |
| Values at arrival lie at random between `MOOD_AT_BIRTH` and `MOOD_AT_BIRTH2`, the script's `mood` goes before them | exe `0x4BCFA0` |
| A trader's stock: percent and pieces drawn from the ranges of its list, what is essential once, the rest by the ratios | exe `0x57BDC0`; the surcharge column as percent is assumed |

Assumed: price of a medical crate (1000), that the patient of the x-ray machine stands between its plates, where the counter of cures is on screen. Missing: plans of technology: they are left out of the stock.

## Contagion and vermin

`world/contagion`. Its dice are the world's own (`World::chance_`), so that nothing else shifts when somebody chats.

| Rule | Source |
| --- | --- |
| Who has had nothing to do for 100 rounds chats with a neighbour of whom the same holds, for 30 to 59 rounds, then waits as long | exe `0x428010`, `0x424720` |
| At the end each may catch what the other has, by the `Contagion` percent of the disease in the class data. A chat with vermin brings a disease drawn by `VerminRatio`, by `DISEASE_VERMIN_CHANCE` | exe `0x425230`, `0x49E410` |
| The skin shows the disease the stronger the weaker the body is, from 6000 down to 3000, and clears after the cure | exe `0x49DFD0`; `data/disease/<name>.tga` is added to the skin and then lit, each picture repeating 2 to 10 times over it. Alien spawn, cold and radiation sickness have no picture (exe `0x64D430`, `0x5C4B60`, `0x7493A8`) |
| Whoever dies of the exploding head bursts: each triangle of the figure flies its own way at 72, falls with 7 a round, lies and is gone after 64 rounds | exe `0x5C7660`; the fading is assumed |
| Litter and junk that lie for 120 to 183 s bring forth vermin, then every 360 to 423 s, at most `VERMIN_PER_SEGMENT_DECK` (25) a deck of a segment. The mission's `vermin_count` counts them | exe `0x41B2C0` |
| It climbs out of the floor, runs about and dives under again when its mind is used up | mood file |
| It stands, then runs to a spot up to four cells away in each direction, the near ones likelier | exe `0x429340`; that it decides once a second and goes straight at the spot is assumed |
| A memau (mission 8: a crate of Arona, content 20, or `place_peep memau`) is kept with the vermin. It eats litter until `MEMAU_TARGET_LEVEL`, does not chat and does not tire; the scripts count it as `memau_count`, not as vermin | exe `0x41D6D0`; one to a crate and the length of a meal are assumed |
| Of a hundred visitors who arrive, `DISEASE_DOCKING_CHANCE` come ill, with a disease drawn by `VerminRatio`. 10 in missions 3 and 6, 5 in mission 5, 0 in 1 and 2. Guests of the script never do | exe `0x435650` |
| A meal leaves a wrapper: the peep drops it on the next cell without anything on it, not before round 600 and at most `LITTER_PER_SEGMENT_DECK` (50) a deck of a segment. After a shop it holds on to the wrapper for 36 to 48 rounds first | exe `0x428410`, `0x47751E` |
| Every 8 rounds a peep with a wrapper looks around, mostly a square of 3 x 3 cells and now and then of up to 11 x 11. A litter bin there that nobody else is at gets the wrapper (10 E) | exe `0x428550`, `0x429630` |
| A litter bin needs no room: it stands where its crate is unpacked | exe, furniture table `0x7BD8C8` |
| A scuzzer empties a bin with more than `LITTER_BIN_WORTH_EMPTYING` (3) in it, all at once; if it is full already the contents are lost | exe `0x43F2F0`, `0x442020` |
| Scuzzers carry the dead off like rubbish, a body being worth its `RecycleValue` | exe `0x43F2F0`, `0x442020` |

Missing: the lid of the litter bin does not move (`LITTER_BIN_OPEN_RATE`). A full memau does not infect anybody, so no alien spawn comes of it.

The scripts' `room_count` is the built rooms of the player without benches, lamps and bins (assumed; the exe keeps a counter `Room_Count`).

## Security

`world/security`, with dice of its own (`World::watch_`). Mission 4 has folder 11; `security_*` and `mission_4_*` check it.

| Rule | Source |
| --- | --- |
| A convict (`place_peep ... convict`) starts with a crime of -50. In a cell it goes back by one every 8 rounds, so a sentence is 400 rounds. Whoever has served it counts in `rehabssofar` and leaves, unless the player hires it on its way out. A convict that leaves before counts in `escapessofar` | exe `0x435650`, `0x42A0C0`, `0x4682A0` |
| A security scuzzer walks about and looks 3 cells far. It goes to a bomb first, then to a criminal, to a convict only if a cell is free. The prisoner gets any of the free cells; a criminal without one has to leave the station | exe `0x43AE10`, `0x43AEC0`, `0x43B6F0`, `0x453660` |
| A convict that has stood about for 100 rounds makes trouble: it is reported to the scuzzers of the whole deck if a cell is free | exe `0x428010` |
| A security control has six places for Kasvagorian residents. Each may see a crime, by `SECURITY_SPOTTINGNESS`, skill and dedication; then the nearest scuzzer of the deck comes, else only one within 9 cells | exe `0x474C40`, `0x433F70`; how skill and dedication count is assumed |
| Assassins shoot residents, their own race first; saboteurs lay a bomb beside a room that works, 300 rounds before it goes off. Both again after `SPY_NAUGHTINESS_DELAY` | exe `0x429BF0`, `0x429D50`; range (3 cells), one shot a second and the repetition are assumed |
| A bomb sends the nearest scuzzer within 3 cells, within 5 with a guard on duty. It hurts everybody within `BLAST_RADIUS_BOMB` and wears the rooms by the share of them that lies in it. In the pattern buffer its fuse stands still | exe `0x404420`, `0x40C5D0`; the 12 rounds of defusing are assumed |
| `prison double lod.SSM` has the fence, the ramp of a door, the cell with its door open and the pictures of ten races for its roof | model, recordings |
| The Security Column (room 38, script word `gunner`, discovery `@gunner2`) takes 2 x 2 cells on the sub or middle deck, 5000 E and 200 E a cell to run | exe, room table `0x785F89`; class data |
| It looks `GUNNER2_MIN_RANGE` (3) to `GUNNER2_MAX_RANGE` (8) cells far, the farther the more skill and dedication are at the security controls, and keeps its target up to `GUNNER2_SHOOTING_RANGE` (2) times that. The range is whole cells, cut off | exe `0x45C730`, `0x45BC30`, `0x474A50`; a thirtieth a point of skill is assumed |
| While it is placed and built, a blue ring shows 3 cells (`GUNNER2_MIN_RANGE`), whatever the security controls add. A built column with power sends a green ring out to its range every 256 rounds: a quarter sine in 128 rounds, then 15 rounds of fading. No ring belongs to picking the column | exe `0x61EF70`, `0x648EA0`, `specialfx\circular.tga`; recording youtube `A0jjxHdDDcw` from 13:40 |
| It comes out for whoever is near, an agent first, and shoots only agents, each hit `BLAST_AMT_GUNNER` (2) lasers strong. A criminal it sees it reports to the security scuzzers instead, at one look in twenty | exe `0x45C730`, `0x45B4D0`; looking once a second, 8 rounds to come out and 8 from shot to shot are assumed |
| Whoever is shot at fights back if it is an agent, a criminal or a Salt Hog, Grey, Gor or Targ; at a column it shoots the column, which wears it. Everybody else panics: 1 to `PANIC_TIME` (4) runs to spots up to 4 cells away, one more for each further hit | exe `0x419D20`, `0x4A9960`, `0x4A96E0`, `0x4A9200`, `0x4A99E0` |
| Residents of those four races that see a resident or an agent shot at may join in from `PEEP_FIGHT_PICKUP` (2000) away, the loyal ones likelier | exe `0x433F70`; one chance a shot is assumed |
| Every laser hit frightens the deck (`PEEP_FIGHT_SCARY_HITBY`) | exe `0x4A9140` |

Drawn by eye after recordings: the bars of the fence, the ball over a convict (green, then red the nearer it is to leaving). Assumed: the explosion, that a convict cannot be hired, that `scutter_count` leaves the security scuzzers out. It also shoots intruders and whomever the player has set the fighters on (see Combat).

## Combat

`world/combat` with dice of its own (`World::fight_`); `combat_*` in `tests/combat_test.cpp` check it. A station has up to four sides. `Peep::side` 0 is the administrator of this World, any other value an intruder, who comes through a broken bulkhead (see War).

| Rule | Source |
| --- | --- |
| Salt Hogs, Greys, Kasvagorians and Targs fight, everybody else runs or panics | exe `0x4A9960`, `0x4A96E0` |
| There are no hit points of their own: a laser hit takes `MOOD_HIT_BY_LASER` of the race from the body (Kasvagorian 500, Targ 550, Salt Hog 600, Grey 700, others 1000 and more), times `PEEP_LASER_POWER_UNSKILLED` (0.5) to `_SKILLED` (1.2) by skill. Below `CUTOFF_DIE` it falls and its body stays | exe `0x4A9140`, `0x4A7A60`; class data |
| A target (intruder, agent, the latter also on the station that sets the fighters on it) takes up to ten calls a side (`ATTACK_SPRITES_MAX`): left click one more, right click one fewer. So many fighters go for it, the nearest free ones, another deck counting as about four cells. A further click on a full target takes one call from another target | exe `0x4A60E0`, `0x4AA070`, `0x4AA3E0` |
| An intruder that comes into another segment is marked once by itself | exe `0x4AAA70` |
| `peepstat` counts the peeps of the races named, of all races if none is named; `allset`/`allunset resident` narrows it, `stationwide` counts the stations of all players (mission 8). An agent counts as race `spy` (`spy_count`), not as what it looks like. Who has died is no peep here, so `allset dead` counts nobody | exe `0x4E8680` (race mask 0 becomes all ones); that the dead are not counted is left out |
| The right button held a second on an empty spot of the floor (`COMBAT_MUSTER_HOLDDOWN`) sets down a muster point, one a cell. It is called like a target; without a call it waits, and it goes when the last call is taken back | exe `0x51F060`, `0x41FB50`; mission script of folder 10 (tutorial texts) |
| A laser has its full strength up to a segment from what its side holds (two on the nearer half); fired from farther out it has 0.1, and a beam that flies out of that reach loses `LASER_EFFECTIVENESS_LOSS` (0.8) four times over each round, down to 0.05. A weak beam is drawn shorter (0.2 + 0.8 x its strength). An agent's keeps everything. Side 0 holds the whole station, so this only weakens intruders (`World::hold`) | exe `0x40F300`, `0x40FA00`, `0x40F440`, `0x5CFF10` |
| Nobody shoots through a wall or a shut bulkhead (`World::line_of_fire`). The original drops the attack and the peep strolls until it has a line; assumed here instead: it walks on towards the target. Every room but a bench, lamp or bin counts as walled all round; peeps in the way do not block, in the original the first one of another side does | exe `0x4A7BC0`, `0x40E960`, `0x4A7F30`, `0x4AAB80` |
| The reticle over a target is larger (half size 70 + 3.3 a call, to 9) and brighter (half at one call, three quarters at two) the more fighters are called, and its number counts those that have gone for it; it does not pulse with time | exe `0x6A4520`, `0x753B34`; recording of the combat tutorial |
| Whoever is employed carries the logo of its side over the head (`RESIDENT_LOGO_SIZE` 50 is half its side). The player wears the Yegda wings; which of the other logos the second and third side wear is assumed | exe `0x5FF270`; recording of the combat tutorial |
| No scatter by skill and no strafing: `PEEP_LASER_ACCURACY_*` is in the data but no code reads it, and no code ever sets the strafing goal. `RELOAD_DELAYS` is 0 for every race but the police scuzzer (20), which does not shoot here | exe `0x80AA08`, `0x4A72E0`, `0x4A6CD0` |
| A fighter comes closer from `PEEP_FIGHTING_TOO_FAR` (2000, seven cells) on, up to `PEEP_FIGHTING_FURTHEST_ACCEPTABLE` (1700) | exe `0x4A7F30` |
| One shot per run of the race's attack take (`firelazer`, the Kasvagorian's `lazerfire`; 6 rounds a second) and two rounds to aim anew: Targ 3.2 rounds, Kasvagorian and Grey 3.6, Salt Hog 3.8, Karmarama 4. A race without such a take fires once a second (`since_shot`) | exe `0x4A7F30`, `0x4A8840`, `0x4A7A60`, `0x5B96CE`; the race models |
| A beam flies 680 units a round and is a streak of its step, from `specialfx\weapons\bolts.tga`: one strip per player colour, red, blue, yellow, green as the players are made, so the station's is red. It lights the floor. Assumed: the colours start anew with each mission (the original's counter goes on through a sitting), the size of the light | exe `0x40FA00`, `0x5CFF10`, `0x5F4020`, `0x4D9170`; recording of the combat tutorial |
| A room a side has been set on is shot until it is worn out. Intruders shoot back when shot; who of the station sees it may join | exe `0x4A8A80`, `0x433F70` |

Assumed or left out: every shot hits (the original scatters them by `PEEP_LASER_ACCURACY_*`); all walk at one speed; a fighter is taken from a target with fewer calls at once, the original only now and then; Over a target stands `papalmagnet/32attack.tga` with the number of calls from `numbers.tga` (recording of the combat tutorial, youtube `wvDBc3Zrpe4`); how it pulses there is not built.

## War

`world/war`; `war_*` in `tests/war_test.cpp` check it on mission 7 (folder 06). `War`, how hostile the players are,
which bulkheads are broken and who is out, lives in the human's `MissionRun`; every `World` gets a copy. `DISABLE_WAR`
of the tuning forbids it (folders 05 and 07).

| Rule | Source |
| --- | --- |
| Hostility between two players is 0 (friend) to 100 (foe) and the same both ways. It falls by one every 36 rounds, so peace returns after ten minutes. Work at a lock and a broken bulkhead set it to 100 again | exe `0x4DDE10`, `0x4DDDC0` |
| The player switches friend or foe per opponent in the overview of the management window | the mission's tutorial text; which of the three rows is whose is assumed |
| A bulkhead to a held segment offers: break it open (at war), then take the segment or lock it again. A security scuzzer of the nearer side does it, in `SCUTTER_FIDDLE_SEG_LOCK_TIME` (120 s); ordering it again cancels | exe `0x4FAC80`, `0x4FB3A0`, `0x43B2D0`, `0x43A910` |
| Taking a segment gives its rooms and everything that stands in it to the taker. Rooms arrive switched off, except collectors and energy nodes; a collector brings the energy it holds. The droids in it shut down, its people go neutral | exe `0x4D50D0`, `0x4D5520`, `0x4F8BD0` |
| Who loses the last energy collector is out: the droids shut down, the doors to its segments need no breaking, and `players` no longer counts it. The human loses the mission (`general_lose01`, assumed) | exe `0x4DD840` |
| The sandbox rule "Allow war between players" off: nobody can declare war | exe `0x4DDC10`, `LEVELOPT_DECLARE_WAR` |
| The computer declares war on a neighbour when its `AI_FIGHT_*` of the tuning allows it, sends for a security scuzzer, breaches and takes segments (`AI_TAKEOVER_DELAY`) and sends half its fighters through | exe `0x4C7E20`, `0x4CA270`; how it counts its strength is assumed |
| Each side has its own door at a bulkhead to a held segment, locked at first. A friend unlocks or locks its own at once; the way is open while both are unlocked. War locks both, and they stay locked in the peace after it | exe `0x4FAC80`, `0x4FB3A0`, `0x4DDC10`, deck constructor |
| Friends with an open bulkhead share their visitors and lend each other the plans for the build menu (not for the factory or research) | guides (`docs/mechanik.md`); in the engine a visitor walks over now and then, as likely as the other side's share of the finished rooms, which is our own rule |
| The computer unlocks its door to a friend once it would grow that way (rich, or the deck full) | exe `0x4D2F20`, `0x4D2B80` |
| The computer that looks at somebody hurt builds, one time in three, a Security Column within ten cells: at most two to a segment, not on the bio deck, without needing its plans | exe `0x4D0280`, `0x4CC2B0`; that it needs no plans where the order is taken, and how the spot is chosen, is assumed |
| A forced bulkhead slides open like a new one, 16 a round, and the neighbour's segments behind it are part of the station one sees | exe `0x43A7F0` (door state 9), `0x4F9110` |
| As it starts to part it throws sparks for 18 rounds, four times a round one chance in eight, and once a round after that. A spark lives 5 to 19 rounds, falls and bounces; red stays full, green and blue flicker | exe `0x411AE0`, `0x4F9110`, `0x609C30`; how many a burst has and how fast they fly is assumed |

A hand-over moves walkers, rooms and things from one `World` into the other and shifts them, since each counts its cells
from its own first segment. Simplified: a segment is held on all three decks at once (STP-6218), so it is taken with
all of them; both locks of a bulkhead are worked from one side; a bulkhead that is shut again closes at once; on the bio deck only who walks in a
neighbour's part is drawn, not its plants; a station reaches 8 segments one way from its own start and 7 the other
(`World::on_grid`), so nothing is bought, breached or taken across the seam opposite the start.

**Beyond an open bulkhead** (`StationPlay::beyond`, `MissionRun::campaign`, `MissionRun::share`). Rooms, crates, rubbish and walkers of the
neighbour are drawn behind it, and the player calls its fighters onto people, rooms and muster points there as in its own
part (at war only). As many as are called walk up to the bulkhead and go through, and walk back once nothing there is
called any more. There they are intruders: `Peep::side` names the human by the number of the station's owner
(`World::side_for`), since 0 is always the owner. The computer's fighters still turn up behind the bulkhead without
walking to it.

## Research

`world/research`, with dice of its own (`World::study_`). Mission 5 has folder 12; the `research` cases in `tests/research_test.cpp` and `autopilot_wins_mission_5` check it.

| Rule | Source |
| --- | --- |
| The technology tree is fixed: every technology has up to three successors, some bring a second one along. `Tech NN.csv` of the mission (and of `00`) says which can be researched and how many points it takes | exe `0x4C5050`, tables |
| A crate put down on the laboratory goes into its analyser. It teaches its own technology or, where that is known or cannot be researched, the first successor that is missing; a known one without successors is improved, up to level 10 | exe `0x460C30`, `0x4C58B0` |
| Technology out of its own crate takes one look | exe `0x4154DD` |
| A resident Turakken takes a free piece of the laboratory, workstations first. A round of work brings the points of the piece (100 to 140) times a factor of its skill (0.1 to 1) | exe `0x43DB70`, `LAB_EQUIPMENT_VALUE`, table `0x77FCE8`; how long a round takes is assumed |
| With nothing on the analyser a Turakken improves a known technology of the lowest level by itself | exe `0x43D4A0`; which one is assumed |
| Every level above the first makes the factory's goods 5 % cheaper | assumed |
| Only direct discoveries count, not the ones that come along | script `@x` |

**The crate on the analyser** (`crate_poses`, `world/station`). What is researched lies on the projector, 90 above the floor (exe `0x4D6B90`), and turns counter-clockwise until it is found out. The exe counts its angle down by 3 a round (`0x415160`); that 1024 of those are a full turn is measured in a video of mission 5 (about 6 degrees a second), not read from the code. Assumed: it also turns while nobody works there, as in that video, though the angle of the exe only moves while the light burns.

**What shines over the analyser** (`Effects::analyser`, `world/effects`). The analyser of the original is the projector: a crate put on the laboratory lies on it. It shines for four seconds after that and then as long as a Turakken works in the laboratory and something is on it, about four seconds coming and going.

| Part | Source |
| --- | --- |
| A green cone, narrow (radius 73) 512 above the floor, wide (281) on it, 16 sides, `specialfx\cloudcircular.tga`: black in the middle, so it fades out towards the top | exe `0x5DAD20`, `0x648EA0`; the strength (twice the picture's green) by a video |
| Every third round two letters start 512 to 640 above the floor, up to 225 beside the middle, and fall 25 a round, each with a fading trail of letters above it (`specialfx\sillyfont.tga`) | exe `0x60B920`, `0x60BB80` |
| The name of what is looked at, on two planes that cross at 256 above the floor (`JohnTestFont1.tga`). Every four rounds some letters are blank or wrong, the fewer the further the work is | exe `0x5DAD20`; the glyph size fits a video |

The model `lab\bin.SSM` with its lid of 42 frames is never drawn by the original: its table of furniture models (`0x5DD250`) has no entry for the analysis bin, and no mission places one. It cannot be researched (`Tech00.csv`), so the engine does not offer it either; a laboratory needs a door and the projector.

Assumed: the disguise a spy arrives in. Missing: what was discovered in earlier missions is not carried over.

## Star Temple

`world/temple.cpp` holds the whole temple; the rules are in `docs/mechanik.md`, "Star Temple".

- The temple is a room of type `temple` like any other, so that drawing, saving and tearing down come for free. Only the monks place it.
- Its state is `World::Temple`: which of the twelve stones stand, how high each still hangs, and how far an ascension is. Everything else is read from the peeps: who kneels, who fetches a stone, who waits for a blessing.
- Inside the temple a peep is not on the cell grid: `Peep::act` says what it is at, `Peep::spot` from where to where it walks, in 256ths of a cell, `Peep::stride` how far it has got.
- A penitent is the peep itself with the race `penance_suit`; the script counts it as that race.
- Only the twelve on the stones ascend (`0x47BFF0`); a further penitent finds no stone and waits for the next temple full.
- Drawing: altar, crystal and stones are drawn each picture at their height (`StationScene::shrine`), because a new temple comes down out of the sky (`Temple::descent`). Stone n is the mesh `temple(n+1)` of `temple/temple.SSM`.
- The wrath of Zedem is `Temple::wrath`, counted by the temple itself and drawn by `Effects::wrath`.
- Tests: `temple_from_the_first_stone_to_the_ascension` and `the_temple_comes_down_out_of_the_wrath_of_zedem`; with `STARTOPIA_SHOTS` set they write pictures.

## Viewing Gallery

`world/gallery.cpp`: the shutters (`Room::shutter`) and a visit (`World::gaze`). Shutters and stars lie beyond the hull, so the station cuts a window into the wall behind a gallery (`cut_window` in `world/station.cpp`). The statue of Father Zeodorus is a piece of furniture like the bench: a room of one cell. Tests: `tests/gallery_test.cpp`.

## Bars

`world/bar.cpp`: seats and the round of a guest (`World::drink`). `Peep::place` is the counter or table, `charge` the seat, `act` what it does there and `spot` where its walk inside the bar started, so saved games need no field of their own. The rules are in `docs/mechanik.md`, "Bars". What only shows is not saved: the pianist droid (`Room::playing`, `played`) is a `Figure`, the steam over a counter is `Effects::steam`, the loops are started by `app/station_sound`. Tests: `tests/bar_test.cpp`; with `STARTOPIA_SHOTS` set they write pictures.

## Disco

`world/disco.cpp`: the record, the DJ and the lights (`World::play_disco`, state in `Room::disco`) and a guest's round (`World::dance`). The station draws a `DiscoPose` per disco, the lights and their spots come from `Effects::spotlight`. Rules in `docs/mechanik.md`, "Disco". Tests: `tests/disco_test.cpp`.

## Events

`world/disasters`, with dice of its own (`World::fall_`). The scripts call it with `meteor_shower`, `quake` and `evacuate`; `disasters_*` checks each, and that the sandbox rule "Never" leaves the station whole.

| Rule | Source |
| --- | --- |
| **Meteors:** three are in the air at a time, each flies 8 or 9 rounds along a slanted line and hits up to five cells beside its aim. Every cell of the 6 x 6 around it takes `BLAST_AMT_BOMB`, so a room takes it once for each of its cells there: three cells wreck most rooms. Peeps and scuzzers are hurt, crates become damaged goods, a bomb goes off a second later | exe `0x411250`, `0x4063E0`, `0x404D70` |
| **Meteors on the bio deck:** under the land one digs a crater of 3 to 5 cells radius, again every round until it goes off: a spot sinks to 64 for each cell² inside the radius below the middle, never rises, and starts 1 round later for every 20 cells² from the middle. Trees and bushes in the 6 x 6 are gone at once, with the light of a beamed crate where they stood | exe `0x411250`, `0x4B36F0`, `0x4B3300`, `0x44E0B0` |
| **What is seen of a meteor:** a black cone, 75 puffs of `steamy.tga` from fire to smoke and six cones of `flameball.tga` and `fatglare2.tga`; where it comes to the ground, 48 balls of fire in three rings that a spring pulls back for 6 rounds. `meteor1.TFA` loops while one falls, `explomulti2.TFA` when it goes off | exe `0x5CA0E0`, `0x5C8090`, `0x5C8670` |
| **Starquake:** of all cells with a room, `strength` in 16 give it `BLAST_AMT_QUAKE`. Nobody is hurt, no crate breaks. The picture shakes by the distance to the middle of the segment, for up to four seconds, and `starquake.TFA` loops as loud as it shakes | exe `0x411F10`, `0x412040`, `0x5C08E0`, `0x5BF880` |
| A blow wears a room by `ROOM_DETERIORATIONS_LASER_<number>` x power. At 65535 it takes no energy and fails, until a scuzzer has repaired it | exe `0x4716F0`, `0x46F4B0` |
| **Evacuation:** a segment deck counts down the rounds in which it is dangerous, 6 for each second of `evacuate`, 20 after a blow at a room. Whoever is there and not busy in a room runs for `MOOD_INC_FLEE` to the calmer neighbouring segment, or over the lift to the deck above or below (up from the sub deck, down from the others) where that one is no more dangerous. Convicts stay | exe `0x4FCBA0`, `0x4F93BE`, `0x4A6880`, `0x4A9C30` |
| **Takes:** who runs away plays `run`; who stands where it is dangerous plays `loopingcower`, if its model has it | exe `0x4A9C30`, `0x42DDC0` |

Assumed: 60 pictures a second for the shaking, which the original calms once a picture (a [recording](https://www.youtube.com/watch?v=yAYIpaBT7Yk) from a fast computer shows it for less than a second at 36:10), that a resident does not ride down to the sub deck while it is dangerous there, and the loudness of a falling meteor, which the engine does not take from its distance. Missing: the dark smoke of a meteor is added to the picture instead of laid over it, the light of an impact, the splash in water, and trees that lasers and bombs hit.

## Station geometry

One grid cell is 256 model units. x runs along the ring, 16 cells per segment; y runs across the tube, 32 cells. The floor is at z = 0 and z points down. `place_room` names the cell of a room's smallest corner; the collector covers 6x8 cells before rotation, the collector node 2x2.

| Seen | Model |
| --- | --- |
| inside of a segment: long wall, end wall with two doors, lock, ceiling | `data/hull double height/hull with lock.SSM`, centred on the floor: what the sub deck shows; the entertainment deck shows `data/hull2`, which has the same parts |
| bulkhead between two own segments: the leaves (`door left`, `door right`) slide apart by 16 units a round up to 3534, after that the short `door left open`, `door right open` stand there | same model; the way from the exe, `0x4F9110` and `0x5E7FE0`, when which leaf is drawn is assumed |
| the station from outside | `data/exteriors` (`torusN`, `hubN`, `space\N`), see [Exterior](#exterior) |
| floor | one `data/flooring/deckNN` per cell, see [Floor](#floor) |
| outline of rooms and lifts, rail along the long walls | `deck13` and `deck09` of the red player tiles, `flooring/door track alpha` |
| the two lifts | `data/Lift/lift.ssm`, the platform only (`lifthood` shows while the lift runs, assumed) |
| flag on the long wall | `data/wallflag/wallflag.SSM` |
| collector, collector node, crate | `data/Collector/collector.SSM`, `data/flag/flag.SSM`, `data/Cargo/crate.SSM`; the other rooms in [Building](#building) |

A model's texture lies in its folder or in `data/`.

### What moves

Of the models placed at the start of mission 1 only the wall flag has joints; collector, collector node and crate are static. The flag plays its take `flagflap` in a loop. The file says 30 frames a second, the original plays it at 7.65: measured with 40 pictures over 9 and 52 seconds, matched against every frame of the engine (the height of the emblem on screen agrees within 0.2 pixels). The speed hangs on time, not on the frame rate.

The crate that opens is the mesh `pod1` with joints in `pod2 ani.SSM`, drawn in the skin of its kind (exe `0x635DE0`). A closed one takes 3 rounds to open and to close and 6 to fold up once its content is out; a scuzzer's stays open 22 rounds (exe `0x407790`). Assumed: the takes run at 10 pictures a second, which fits the opening in the footage; the reach of the beam's light, 384.

**Blinking lights** are meshes named `name*A/B+C`, hung on the mesh they belong to: the two halves of the ceiling windows (`ceiling01*50/100+0`, `ceiling02*50/100+33`) and the lamps of the lifts. Lit while `(place + 4 x rounds of the game + C) % B` is at most `A`, with 6 rounds a second (see [oracle.md](oracle.md)), so one period of 100 takes 4.2 s. `place` shifts by the model's x along the ring: `((x / 2 + x) & 0xFFF) x B >> 12`. They are drawn without lamps in the picture's own colours; the `si0N` pictures of the windows are added to what is behind them, the lift lamps cover it (`0x6560A0` onwards).

**Effects the exe draws itself** (`world/effects.cpp`), no model holds them:

| Effect | What is drawn | Original |
| --- | --- | --- |
| plasma ball, 512 above the collector | a sphere of 162 corners, pushed out by 16 wandering blobs: first `eplasma.tga` with a colour per corner from its normal, then `eplasmaenvmap.tga` added | `0x606150` |
| lightning | every 11th corner that comes within 530 of one of the pit's four posts throws a bolt there: a jagged strip of `litebolt.tga` and 30 sparks of `glowbright.tga` or `border.tga` | `0x606410` |
| amount over a place | the energy sign and the digits of `numbers.tga`, red if paid and yellow if earned; rises 50 a second from 256, grows and fades within 5 s (`World::price_tags`) | `0x6AE570` |
| light under a crate that was beamed down | for 20 rounds four pairs of sparks a round on a ring of 86 around it, 40 high: a big `glow.tga` that lasts 20 rounds, yellow and white, then orange, and a bright `glowbright.tga` that flares up blue for five | `0x609460` |
| crate being beamed down | over 1.916 s (`BEAM_GHOST_TIME`) the crate turns solid; out of every face grows a spike up to 255 high, `spark01.tga` in (0.3, 0.9, 1.0) at its foot and black at its tip, lit by the sine of half a turn; a point light of that colour swells and fades with it | `0x5CF5C0`, `0x5D15D0`, `0x5D17B0` |
| sheet over an open crate with a room's plans | eight times eight squares of colour `0x00FFA8`, 15 apart, on a plane that turns in two ways (40 and 64 of 2048 a round), 150 above the floor once open; a grid of dots while the crate opens, fading while it folds up | `0x636A70` |
| light of the droid in the sick bay | for half the treatment two blue cones of `cloudcircular.tga` between droid and patient that open and close, then a red one of `circular.tga` that goes over the patient from head to foot | `0x5E3530` |
| explosion of a worn out room that is torn down | over the middle (size `(longer side + shorter / 2) x 128`) and over every piece (size 128): three rings of 16 balls at 0, 30 and 60 degrees start `size` away and fly out, their speed falls to a fifth a round; from each a streak of `cloudcircular.tga` reaches back to the middle, white, cyan, yellow or violet; up in 1.5 rounds, gone after 12. A sound room shows nothing. The original also lights floor and walls around it, the engine does not. Compared with pictures of the running original (`scenarios/demolish.txt`) | `0x5C8090`, `0x5C8260`, `0x5C82F0` |
| ring over the node | 255 squares of `border.tga`, the path of two swings that turn around at random strengths | `0x5D2730` |

The ball is a pure function of the clock: fitted to two traced pictures, the recomputed corners are off by 0.003 model units. Its size follows the collector's energy (200 at full, the mission starts with three quarters). Lightning and ring live on chance and the original advances them per drawn picture; the engine takes new chances 30 times a second, seeded, so the same moment gives the same picture. The point lights of collector and node belong to the lamps in [Light](#light).

`StationScene` holds the segment and turns it into screen triangles for a camera: it bends the grid around the ring, clips at the near plane and drops back faces. The camera is described in [camera.md](camera.md).

### Floor

`world/floor.cpp` follows the original (`0x4B7570`). The level seed comes from the clock when a game starts (the oracle fixes it at `0x2A3D5`, see [oracle.md](oracle.md)), the generator is that of `rand` in Visual C++ (`0x6C0320`), and the numbers are used in this order:

| Draws | Used for |
| --- | --- |
| 1 | the mission loader |
| 3 x 31 x 256 | heights, water and temperature of the bio deck (`world/land.cpp`, see [Land des Biodecks](#land-des-biodecks)) |
| 8192 | one byte per cell of the sub deck, cell `y * 256 + x` |
| 8192 + 1 | the other deck's cells, and one number nobody reads |
| 1 + 2 x count | `count` = draw % 1000 decals: a cell (draw & 8191), then its tile `deck02` + draw % 19 |

The low three bits of a cell's byte pick one of the eight positions of its tile (`0x642A80`). The rail along the long walls is `door track alpha` in the two positions of bytes 0 and 2. The red outlines of rooms and lifts overwrite the cells under them; a lift covers 3x2 cells.

Checked against the memory of the running original: with two seeds, all 8078 cells of the sub deck that are not under a room or an outline have the computed tile and byte, 453 decals included. Measured in mission 1 only: whether another mission draws other numbers before the floor, or has other numbers of decals, is open.

### Light

Read from the Direct3D 7 calls of the running original (`trace` in [oracle.md](oracle.md)). The first segment has nine lamps: the hull's ceiling lamp (once, although the hull model is placed twice), the two lock lamps and the four lift lamps come from the models; those of the collector and the collector node are in no file and are constants in `world/station.cpp`.

| Surface | Rule, per corner, clamped to 1 |
| --- | --- |
| floor | computed by the original itself: 60/255 plus, for every lamp in range, 0.8 x colour x (1 - distance / range), whatever the angle |
| models, walls included | Direct3D 7 fixed function: ambient 0.2 plus colour x max(0, cosine) x range / (5 x distance) for every lamp in range |

Textures are filtered bilinearly, with the nearest mip level of the DDS file and a LOD bias of -0.4 (`MIPMAPLODBIAS`, read from the draw calls). Surfaces in one plane draw in order, the later one wins (the rail lies on the floor tile). DXT3 pictures are blended over what is behind them (`ONE`, `INVSRCALPHA`: rail, the pit's fence, the node's flag), DXT1 pictures are not. The engine draws blended surfaces after the solid ones and without writing depth; whether the original writes depth there was not read.

## Exterior

The original draws the whole station when the camera is on the bio deck. Placement, light and blending below are read from the Direct3D 7 calls of that view (`trace` in [oracle.md](oracle.md)); `world/exterior.cpp` follows them. All coordinates are the grid's (x along the ring, y across the tube, z down).

| Seen | Model | Place |
| --- | --- | --- |
| hull of the player's segment | `torusN/singlehull inout.SSM` | x = (model x - smallest x of `outer lower`) x 4096 / its length, y = 1.02 x model y - 95, z = model z, then bent with the ring |
| hull of the 15 other segments | `torusN/singlehull inout messed.SSM` | the same, 4096 further per segment |
| bio doors | `torusN/biodoorsJOHNS NEW.SSM` | at every segment boundary: the same x, plus 125; y = 4096 + 1.02 x model y |
| door locks (`lock`, `red`) | same file | only at the two doors of the player's segment, facing into it |
| hub | `hubN/hub.SSM` | in the middle of the ring, not bent, not scaled: y = model y + 4001, z = model z - ring radius |
| far and near stars | `space\N/space.SSM`, `space` and `space01` | around the camera, turning around the ring's axis |
| planets | same file, `planetNN` with their atmospheres | around the camera, turning with the stars and spinning around their own vertical axis |

The ring's radius is 65536 / 2 pi = 10430.

- **Floor plates:** the hull mesh `floor` (`nanofloor`, z = 607) is not drawn where the land is. The lowest land is at z = 600, and the plates are long enough that their flat middles stand up to 14 units over the bent deck, so they showed through deep pits. The original draws them in a segment without an owner and the land in an owned one (exe `0x6A7FA2`, `0x5EAF00`, `0x5B3490`). The engine draws land in all sixteen segments, so it leaves the floor out on the whole ring.

- **Window lights:** the meshes of the player's hull and of the hub named `name*A/B+C` blink by the rule of [What moves](#what-moves). The original draws hull and hub at x = 0, so their place adds nothing. They are added to the picture (`ONE`, `ONE`), `*100/100` included. Checked in eight traces for the hull: the groups drawn fit the rule, and the engine's picture of the same state differs in 0.1 percent of the pixels around the lights, another state in 0.9. The hub was out of sight there: its position is from the exe (`0x5EBBC0`), its blending assumed to be the hull's.
- **Turning:** stars, planets and the sun turn 2.25 degrees a second, a planet spins 1.884 times as far. Where they stand when a mission starts is not known; the engine starts at 0.
- **Light:** one directional light, towards (0.583, -0.583, 0.583) before the turn, plus ambient (76, 25, 35)/255 outside and (76, 76, 76)/255 on the floor and inner walls of the player's segment: colour = ambient + max(0, normal . light), clamped to 1. Stars, window lights and the red lamps of the locks are unlit.
- **Blending:** window glass, the holed plating (`greeble messed`), atmospheres and the near stars lie over what is behind them (colour + rest x (1 - alpha)), the window lights are added to it. Neither writes depth.
- **Camera:** on the bio deck the original's camera may go back to y = 107972, 3800 above the floor, far outside the tube ([camera.md](camera.md), Start and limits). `Camera::go_outside` sets these limits and starts at y = 25808, a point on that way where the pictures were compared.

`station_exterior` draws this view and compares patches of it with the colours of the original's picture. Beside the interface, 1.5 percent of the pixels differ by more than 24 levels from that picture, most of them in the window through which the original shows the terrain of the bio deck. Not drawn: the `messed` doors. The terrain is drawn on the bio deck, see [Land des Biodecks](#land-des-biodecks). `-station 1 -outside` shows the view in the program.

## Land des Biodecks

`world/land.cpp` (`Land`) hält das Land des Biodecks und folgt dem Original (`Map::GenerateTerrain` `0x4B3890`, Pinsel ab `0x4B3150`, Fluss ab `0x4B4380`). Belegt heißt: Rechnung und Speicher des laufenden Originals stimmen überein.

**Raster.** 256 Spalten entlang des Rings (16 je Segment) mal 33 Reihen quer zur Röhre. Reihe 32 ist eine Kopie von Reihe 0, beide sind die Rumpfwände. Eine Zelle hat 8 Bytes: Höhe (int16), Temperatur, Feuchte, Wassertiefe (int16), Trübung (`min(255, Wasser * 4)`), im Original ab `0x88C1E0`.

**Erzeugung (belegt).** Aus dem Levelsamen (derselbe Würfel wie beim Boden, nach dem einen Zug des Missionsladers) in fünf Stufen von Mittelpunktverschiebung, Schritt 32, 16, 8, 4, 2. Je Quadrat gehen drei Züge an Höhe, Temperatur und Feuchte des linken Randpunkts und der Mitte, dazu bei Reihe > 0 drei an die obere Kante: das sind die 3 x 31 x 256 Züge der Tabelle bei [Boden](#station-geometry). Höhenrauschen `(r - 0xFFF) * (ALT_SCALER * Halbschritt) >> 12`, Byte-Rauschen `(r - 0xFFF) * (Halbschritt * 8) >> 12`. Danach Reihe 0 nach 32, Höhe zwischen `LAND_MIN_HEIGHT` und dem Rand der Reihe (`Kante + (Mitte - Kante) * sin(pi * Reihe / 32)`, Sinus auf sechs Stellen gerundet), Wasser `max(0, -400 - Höhe)`, Temperatur und Feuchte um `Höhe / Skala` verschoben. Der Meeresspiegel -400 steht als Gleitkommazahl im Speicher des Originals und wird nirgends geschrieben. `land_like_the_original` vergleicht den Fingerabdruck aller 8448 Zellen mit dem Speicherabbild von Mission 1 (Samen `0x2A3D5`, `ALT_SCALER` 70), mit `STARTOPIA_LAND_DUMP` auch Zelle für Zelle.

**Pinsel (belegt).** Ein Befehlsbyte (`0x4B5180`): Bit 0 und 1 was (0 Land, 1 Wasser, 2 Feuchte, 3 Temperatur), Bit 2 bis 4 Größe - 1, Bit 6 glätten, Bit 7 heben. Radius `LAND_RAISE_RADIUS * Größe + LAND_RAISE_RADIUS_MIN`, Wirkung nimmt mit dem Abstand zum Quadrat ab. Eine Änderung ist ein Ziel (`0x4B3300`, höchstens 2500): Höhe ändert sich um `LAND_VIOLENCE_HEIGHT * Menge`, Temperatur und Feuchte der Zelle gehen mit `Änderung / Skala` mit. Je Runde läuft die Zelle um drei Viertel auf das Ziel zu; nach `LAND_SWELL_TIME / 4` ist sie dort.

**Wasser (teils angenommen).** Eine Zelle zieht von ihren vier Nachbarn, wenn der Unterschied von Höhe plus Wasser mindestens 2 ist, die Hälfte, kappt bei der Wasserkante der Reihe und gibt dann ihrerseits weiter (`LAND_WATER_PROCESSING` * 4 Zellen je Runde aus einer Warteschlange). Belegt ist die Reihenfolge der ersten vier Züge. `assumption:` die genaue Menge, die eine Zelle abgibt, und dass alle vier Nachbarn dazugehören. Die Prüfung ist deshalb nur: Wasser geht nicht verloren, fließt bergab und kommt zur Ruhe.

**Zahlen je Segment (belegt).** Je Segment zählt das Original die neun Klimaanteile aller trockenen Zellen zusammen, für jede Zelle mit Wasser über 50 stattdessen 255 in eine zehnte Summe, und merkt sich die höchste Zelle (`0x4B3F70`, Summen ab `0x87E8D4`, höchste ab `0x87EB54`, neu nach der Erzeugung, nach dem Laden und jede vierte Runde). `Land::segment` zählt beim Aufruf, ohne eigenen Zustand. `land_like_the_original` vergleicht vier Segmente mit dem Speicher des Originals, mit `STARTOPIA_LAND_DUMP` alle sechzehn. Gelesen werden die Zahlen im Original nur von den Besuchern des Biodecks, die sich danach ein Segment und darin ein Ziel suchen (`0x433300`, `0x4B55D0`), nicht von den Pflanzen. In der Engine: [Visits to the bio deck](#visits-to-the-bio-deck).

**Nicht gebaut.** Die Prüfung der Segmentbesitzer beim Pinsel. Die Fläche unter Gebäuden (`0x4B4710`).

**Speicherstand.** `Land::archive`, seit Version 23: Runde, alle Zellen, die Ziele und die Warteschlange.

**Ansicht.** Der Deckknopf des Biodecks zeigt dieselbe Rumpfansicht wie `-outside`, mit der Kamera in der Röhre (Grenzen wie dort, `Camera::use_bio_limits`) und dem Land darin (`Exterior::view` mit `Land`). Je Zelle ein Viereck, Textur nach dem Klima aus `data/soils` (neun Böden, Reihenfolge trocken, mittel, nass mal kalt, mäßig, heiß). Das Original hält dafür eine Tabelle 9 x 64 x 64 (gebaut bei `0x5B36B0`, gelesen bei `0x5AF360`): je Schicht das Produkt einer Kurve der Feuchte mit einer der Temperatur durch 255, danach die neun Anteile einer Zelle zusammen auf 255 gebracht. `climate_scores` rechnet dasselbe und gleicht der Tabelle im Speicher Byte für Byte. Unter Wasser `soils/underwater`, die Wasserfläche mit `water.tga`.

`assumption:` Höhe und Wasser sind Rasterhöhen, eine Einheit hebt um eine Einheit (`kLandRise`). Die Zelle zeigt den stärksten Boden, die Übergänge des Originals fehlen. Beleuchtung, Wasserfarbe und die Grenze von kalt zu nicht kalt unter Wasser (Temperatur 0x60) sind geschätzt.

**Schublade (belegt).** Auf dem Biodeck kommt unter der Energieanzeige oben links eine Schublade heraus (Panel `0x52FAB0`, Bild `Interface/32osdnew5.tga`): vier Werkzeuge (Land, Wasser, Feuchte, Temperatur), das Schloss und vier Größen. Die Knöpfe heißen wie in `interface.txt` (`OSDbiodeckland` bis `OSDbiodecksize4`), ihr Klick ist `0x532EA0`: Werkzeug und Größe 0 bis 3 gehen so in das Befehlsbyte (`0x521C10`, `0x4B5050`). Am Anfang ist kein Werkzeug gewählt und die zweite Größe; das Schloss wählt das Werkzeug ab. Mit Werkzeug hebt die linke Maustaste, die rechte senkt, beide zusammen glätten, egal in welcher Reihenfolge. Eine gehaltene Taste pinselt weiter, einmal je Oberflächentakt, 24 in der Sekunde (links `0x521C10`, rechts `0x51F060`; die Tastenfunktionen ruft `0x51FC70`). Beim Glätten bleibt das Heben-Bit gesetzt (`0xC0`): Wasser kennt kein Glätten und steigt. Ohne Werkzeug markiert die rechte eine Pflanze zur Ernte (`0x5229B0`). `Interface/32bio.tga` lädt das Original und zeichnet es nie.

Lage der offenen Schublade und die hellen Bilder sind an einem Video des Tutorials 4 gemessen. `assumption:` sie springt heraus, statt zu gleiten; über der Anzeige setzt ein gehaltener Pinsel aus.

## Visits to the bio deck

`world/biodeck.cpp`. A visitor who wants no room looks every five seconds for a segment (`0x433300`): for every own segment the share of each climate (and of water) times the fun that climate gives the race (`MOOD_BIOROMP_*`), plus 3000 if that lifts its fun above `CUTOFF_BAD_FUN`. The best segment above `PEEP_USE_BIODECK_SCORE_NEEDED` wins; it rides up, one in four walks to the highest spot, the others to the best of four spots around the middle of the segment by the climate the race likes most (`0x4B55D0`; a race that likes water takes a wet one). After `PEEP_BIODECKING_HANG_TIME` rounds its needs move by the moods of that spot, each climate by its share, in water by `MOOD_BIOROMP_WATER` alone.

`assumption:` differences to the original, which draws by lot between the bio deck (score times `BIODECK_SCORE_SCALEUP`) and the rooms: here the rooms are only chosen by need, so the bio deck gets the visitors who want none of them, and residents never go. The scaling by an entry price is left out, there is none.

## Pflanzen und Ernte

`world/plants.cpp` hält die Bäume, Sträucher und Wasserpflanzen des Biodecks (im Original die Klasse `TREE`) und das Gärtnern der Karmaramas.

**Arten (belegt).** 21 Stück. Die ersten 18 sind `(Feuchteband * 3 + Temperaturband) * 2`, ein Strauch eins mehr; 18 bis 20 sind Binsen, Wasserkraut und Seerose. Die Skripte zählen sie als `tree_mtlm_count`, `bush_hthm_count` usw. (erstes Paar Temperatur, zweites Feuchte). Der Ertrag je Art steht in einer Tabelle, die `0x41B920` füllt; sie passt zur [Spielmechanik](mechanik.md): Bäume geben zwei Kisten, der Rest eine.

**Wachsen (belegt, `0x44CD10`, `0x44D150`).** Jede vierte Runde wächst eine Pflanze um das, was ihre Stelle hergibt, dazwischen um denselben Schritt. Das Ergebnis hängt von der Stärke ihres Klimas an der Stelle ab: unter `TREE_NO_CHANGE_MIN` geht sie ein, bis `TREE_NO_CHANGE_MAX` steht sie still, darüber wächst sie, ab `TREE_PERFECT` mit `TREE_GROW_MAX`. Wasserpflanzen brauchen die passende Tiefe, alle anderen trockenen Boden. `TREE_GROW_SCALERS_0000` bis `0020` geben jeder Art ihr Tempo. Eine Pflanze wächst bis zu ihrer eigenen Größe (`1 ± TREE_SIZE_VARIATION`), die Größe ist zugleich der Maßstab ihres Modells; bei 0 ist sie weg.

**Von selbst wächst nichts.** Die Werte `TREE_SPAWN_*` liest die Exe nirgends, die Nachricht, die eine Pflanze aus dem Nichts setzt, schickt nur die Cheat-Konsole. Pflanzen kommen also allein von den Karmaramas.

**Karmaramas (Ziel `0x41C180`).** Ein angestelltes Karmarama fährt ins Biodeck, geht ein paar Zellen weit und pflanzt: zufällig eine Art, die dort wachsen würde, mit der Wahrscheinlichkeit `(Können + 1) * KARMA_PLANT_CHANCE_UNIT` in Prozent den Baum, sonst den Strauch. Die Dauer ist `(1 - Wirkungsgrad des Könnens) * 500` Runden. Ein Bedürfnis geht vor, eine Krankheit nur, wenn es eine Krankenstation gibt (`World::called_away`): sonst bräche es jede Sekunde ab und pflanzte nie. Gepflanzt wird nur auf Zellen mit geradem x und y, nicht an der Wand, ohne etwas darauf oder daneben (`0x44C7A0`). `assumption:` die Wahl des Ziels und die kürzeste Dauer von 18 Runden.

**Ernte (belegt).** Die rechte Maustaste auf einer Pflanze markiert sie (nochmal: nicht mehr). Ist eine markierte Pflanze voll, verschwindet sie und lässt ihre Kisten liegen; alle haben dazu eine Meinung (`MOOD_INC_HARVEST_PLANT`, die Karmaramas eine schlechte). Die Kisten liegen im Biodeck, ein linker Klick holt sie in den Musterpuffer, von dort kommen sie ins Lager oder zum Händler. `assumption:` die Kisten landen auf den nächsten freien Zellen.

**Ansicht.** Rumpf und Land zeichnet `Exterior`, darüber legt `StationScene` alles, was darauf steht: Pflanzen (`data/vegetation/trees.SSM` und `weeds.SSM`, je Art die Netze mit ihrem Namen, das der Wasserbinsen heißt nur `rush`), Kisten und Figuren, alle auf der Höhe des Lands (`ground_height`) und von einer Sonne beleuchtet. Welkende Pflanzen werden braun. Über einer markierten Pflanze steht ein Ring aus `data/Interface/clock` (grün: gewachsen, rot: fehlt) um die Sichel aus `32harvest.tga`. `assumption:` Größe und Höhe des Rings, die Farbe beim Welken. Der Zeiger findet eine Pflanze an Fuß oder halber Höhe, nicht an jedem Blatt.

**Schatten (belegt, `0x63B900`, `0x63B750`).** Unter jeder Pflanze ab Größe 0.01 (`SHADOW_TREE_TOO_SMALL_LIMIT`) liegt `shadowtree.tga` in Schwarz auf dem Land, so stark wie die Alpha des Bildes mal `TREE_SHADOW_COLOUR` (203 von 255). Das Quadrat ist `3 * Größe / Wert` Zellen breit, der Wert steht je Art in einer Tabelle der Exe. Das Original legt ein Netz von 3 x 3 Zellen darunter; hier werden die Dreiecke des Lands auf das Quadrat zugeschnitten. `assumption:` Die Textur wird am Rand nicht wiederholt. Ein Bild eines Mission-6-Videos (youtube EhbQ46TTTYI) zeigt den weichen dunklen Fleck unter Sträuchern und Bäumen.

**Forschung (belegt, `0x44D150`).** Jede Verbesserung der Technologie einer Art hebt ihr schnellstes Wachsen: `TREE_GROW_MAX + Verbesserungen * TREE_RESEARCH_MODIFIER`. Alle 21 Arten sind von Anfang an bekannt (`0x4C5500`). Im Spiel des Originals kommt es dazu fast nie: die Turakken verbessern Pflanzen nicht von sich aus (`0x4C5920` lässt die Nummern 50 bis 70 aus), keine Kiste lehrt eine Pflanze, und forschbar führt sie nur die Tabelle `Tech00.csv`, die der Missionen nicht. `assumption:` Im Original setzt nichts anderes die Stufe einer Pflanze.

**Keine fallenden Blätter (belegt).** `TREE_DIEFROM` liest nur die Funktion `0x60CC90`, die Blätter von einer welkenden Pflanze streuen würde. Nichts in der Exe ruft sie auf oder zeigt auf sie. Deshalb baut die Engine sie nicht; welkende Pflanzen werden braun.

**Computerspieler (belegt, `0x4CC9F0`).** Bei seinem Blick aufs Biodeck markiert er eine zufällige Pflanze ab Größe 0.15, die noch nicht markiert ist, wenn sein freies Geld höchstens `AI_TREE_CHOPPYNESS` mal deren Zahl ist, und nicht, solange mehr als 25 Kisten im Biodeck liegen. Geschnitten wird sie wie beim Spieler, wenn sie voll ist.

**Speicherstand.** Seit Version 25: die Pflanzen und ihr eigener Würfel.

## Rendering

`Renderer::draw` clears to black, puts a texture into a rectangle with nearest sampling and can return the drawn picture (`-shot`). Both implementations produce the same pixels; `gfx_d3d9_readback` checks it at integer and fractional scales. `d3d9.dll` is loaded at run time.

`Renderer::draw_frame` draws a `Frame`: projected triangles in design pixels of 640x480, placed in the window by one scale and offset, and flat layers in window pixels over them. The triangles have a depth buffer, textures and a light value per corner, texels below half opacity are left out. Direct3D 9 does it on the card at the window's resolution; the software path (`compose` in `gfx/frame`) rasterises the window in design pixels and scales it up. The scene of a frame marked `steady` (the menus, whose textures never change) is kept (`SceneCache`) and rasterised again only when its triangles change: a standing menu costs the scaling and the layers only. Triangles are filtered bilinearly between mip levels chosen per pixel, pass a corner at equal depth, and interpolate light and texture in perspective. A `blend` triangle is laid over the picture by its texel's alpha and writes no depth. Layers are sampled nearest and laid over by their alpha (premultiplied). `station_from_the_menu` and `station_exterior` compare both paths: under 3 percent of the pixels may differ (seen: below 0.1); `display_d3d9_layers` wants the layers exact.

## Windows and scaling

`gfx/layout` turns a window size into where things go. The game's screens are designed for 640x480 ("design pixels").

| What | Factor | Place |
| --- | --- | --- |
| 3D view of the station | `min(width/640, height/480)` | centred, fills the window: wider screens show more to the sides, taller ones more above and below; nothing of the original's 640x480 is cut off |
| interface (panel, pause menu, pointer) | `re::fit_view`: nearest whole factor that cuts at most about 10 %, fractional if rounding down would lose more than a quarter (1024x768: 1.6, 1920x1080: 2, 2560x1440: 3, 3840x2160: 4) | the panel keeps to the lower left corner; the pause menu scales like the menus |
| menus | the interface factor | ship and buttons together in the middle; nebula and ship fill the window |
| loading screen | fitted | beside it the picture blurred, or black |

The mouse is turned back with the same numbers (`Layout::scene_x`, `ui_x`): the floor is picked in design pixels, buttons are hit in interface pixels. The picture edge that scrolls the camera is one design pixel wide at the window's edge.

`Window` has three modes. Borderless covers the monitor; full screen additionally switches the display mode (`ChangeDisplaySettingsEx`, given back on Alt+Tab). Alt+Enter goes between windowed and the configured full mode. The pointer is held in the window while a mission is played (not in the pause menu; in a window only after a click). `startopia.ini` beside the exe holds `window`, `width`, `height`, `ui_scale`, `integer_scale`, `borders`, `mouse_capture`, `performance_display`, `performance_corner`; unknown lines are kept (the launcher also keeps `game`, `language`, `renderer`, `profiles`, `skip_intro`, `menu_key` and `cheats` there and passes the first five as switches; the engine reads `language`, `renderer`, `skip_intro`, `menu_key` and `cheats` from the file too), the command line goes before the file, unattended runs do not read it. In background mode no display mode changes, the window stays off every monitor and the mouse is never held.

## Invariants

- Every switch of `app/options.cpp` and every key of `startopia.ini` has a control in the launcher. `tests/launcher_test.cpp` fails when a switch of `app/options.cpp` or a setting of `platform/settings.cpp` (`entries`) has none; the other ini keys are not checked by it.
- A reader accepts a file only if it consumes it completely and all indices are in range. Errors are exceptions.
- Everything runs without taking the focus and without sound when `STARTOPIA_BACKGROUND` is set.
- XP SP3 is the minimum: toolset v141_xp, static runtime, `tools/xp_check.py` checks the imports.

## Pausenmenü

Esc in einer Mission öffnet das Pausenmenü auf dem Schiff der Menüs (`FrontEnd::pause`), Esc oder Back auf der ersten Seite führt zurück ins Spiel. Die Uhr der Mission steht dabei still (`StationPlay::escape`: `seconds()` friert ein, beim Schließen wird `since_` verschoben), Runden und Kamera laufen nicht, die Station bekommt keine Eingaben.

Belegt am Original (Orakel und Exe):

- Knöpfe wie im Hauptmenü: Save, Load, Options, Quit Mission, Quit StarTopia, Zurück-Pfeil (`0x596F70`). Die Zeile `ReplayMission` in `FrontEnd.txt` liest die Exe nicht: Restart Mission gibt es nur auf dem Endbildschirm der Mission.
- Beide Quit-Knöpfe fragen erst: Yes und No auf dem breiten Schirm, den auch das Namensfeld benutzt (`rightarm2out`), mit `General.SureYouWantToLeave` bzw. `General.Sure` (`0x5976C0`). Quit Mission führt ins Hauptmenü. Derselbe Schirm fragt beim Quit des Hauptmenüs, beim Löschen eines Profils und bei den Spielständen.
- Esc schließt das Menü von der ersten Seite, von Options und von der Nachfrage führt es auf die erste Seite zurück.
- Über allem blinkt `Interface.Paused` aus `interface.txt` in `titlefont1`, in den obersten 50 Zeilen mittig, schwarz umrandet, 2048 ms an und 2048 ms aus (`0x6AC3F0`).
- Das Menü kommt wie beim Spielstart aus dem Schwarz.

Unsere Abweichungen: Save und Load sind grau, solange nichts gespeichert werden kann (Sicht von außen). Options führt auf unsere Seite für Fenster und Oberfläche, das Original auf Video, Audio und Controls. Ohne Menüs (`-station`) beendet Quit Mission das Programm. Der Titel hat harte Kanten, im Original sind sie weich.

In den Menüs vor der Mission schließt Esc weiter das Fenster. Das Fenster meldet Esc als `Input::Kind::kEscape`, nur ohne Eingabefunktion schließt es selbst.

## Spielstände

Eigenes Format, nicht das des Originals. Eine Datei je Spielstand neben der Profildatei: `save-<Profil>-slot-<Name>.sav`, in beiden Namen sind alle Zeichen außer Kleinbuchstaben und Ziffern als `%xx` geschrieben (`FrontEnd::slot_file`). Die Mission steht in der Datei. Ältere Stände ohne Namen (`save-<Profil>-mission01.sav`) bleiben in der Liste, unter dem Titel ihrer Mission. Ohne Menüs (`-station`) liegen die Dateien im Spielerordner. Wer ein Profil löscht, löscht seine Spielstände mit.

**Die Seiten** (Orakel `tools/oracle/scenarios/saves.txt`, Exe `0x591910` Load, `0x59ABA0` Save):

- **Save** (nur Pausenmenü): Titel `Pause.SaveGame`, Delete, Liste, Feld für den Namen, Zurück und Weiter. Ein Klick auf eine Zeile füllt nur das Feld. Weiter (oder Enter) ist blass, solange der Name nicht taugt: leer, nur Leerzeichen, Punkt am Anfang oder Ende, eines von `" * / : < > ? \ |` (`0x4E1130`). Gibt es den Namen schon (Groß und klein gleich), fragt `Save.SlotExists`. Nach dem Speichern geht es zurück in die Mission, unten steht zehn Sekunden „Saved.“ (`0x56AD40`).
- **Delete** ist immer angeboten und fragt `Save.DeleteConfirm`, auch wenn es nichts zu löschen gibt: wie im Original.
- **Load** (Pausenmenü und „Play Saved Game“): Titel `Pause.LoadGame`, alle Spielstände des Profils, gleich welcher Mission. Zeile wählen, Weiter. In der Mission steht danach „Loaded.“.
- Angenommen, nicht belegt: höchstens 32 Zeichen je Name, die Liste nach Namen sortiert. Eigene Ergänzung: mehr als 12 Zeilen scrollen mit dem Mausrad oder einem Klick auf den Balken.

- **Aufbau:** `RESTSAVE`, Version (`kSaveVersion`), Mission, Startwert des Bodens, Regeln der Sandbox, Zustand, Prüfsumme (FNV-1a über alles davor). Eine beschädigte Datei oder eine andere Version wird abgelehnt, die laufende Mission läuft dann weiter.
- **Zustand:** Welt, Missionsskript (Variablen, abgeschaltete Blöcke, offene Meldungen, Händler), Stand des Meldungsfensters, Kamera, Missionsuhr. Was aus den Spieldaten kommt, steht nicht darin. Was die Hand hält (Blaupause, offener Grundriss), geht verloren, bezahlt ist davon nichts.
- **Eine Feldliste für beide Richtungen:** `core/archive.h` liest oder schreibt je nach Aufbau, `world/save.cpp` zählt die Felder auf. Ein neues Feld in `World`, `Room`, `Peep`, `MissionRun` und den anderen kommt dort dazu, dabei `kSaveVersion` erhöhen.
- **Probe:** `mission_1_goes_on_from_saved_games` (ebenso `mission_2_...`, zehn Minuten lang) lädt die Mission jede Sekunde neu und muss in derselben Runde mit demselben Zustand gewinnen wie ein Lauf ohne Unterbrechung. Felder, die in Mission 1 nichts bewirken (etwa der Verschleiß), fallen dabei nicht auf.
