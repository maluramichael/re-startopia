# Architecture

An own engine that reads the data of the player's StarTopia installation. No code from the original programs.

## Modules

| Path | Content | Depends on |
| --- | --- | --- |
| `engine/core` | whole-file reading and a bounds-checked byte reader | nothing |
| `engine/formats` | one reader per file format, data only, no drawing | `core`, `gfx/image.h` |
| `engine/gfx` | `Image`, the `Renderer` interface (Direct3D 9, software with GDI), sprites and bitmap fonts (`canvas`), a triangle rasteriser (`raster`), BMP writer | `formats`, anvil (`re/viewport.h`) |
| `engine/menu` | the screens from start to mission choice, drawn into a 640x480 `Image` | `formats`, `gfx` |
| `engine/world` | the start of a mission (`mission`), the first station segment as a 3D scene (`station`) and the game camera (`camera`) | `formats`, `gfx` |
| `engine/platform` | the window with mouse and keyboard, including background mode; sound output (waveOut) | anvil (`re/background.h`) |
| `app` | `startopia.exe`: command line, wiring, the station while played (`station_play`) | `engine` |
| `tests` | `startopia_test.exe` on anvil's test frame | `engine` |

Shared code of the sibling projects comes from [anvil](https://github.com/maluramichael/anvil), fetched by CMake on a fixed tag.

## File formats

| Files | Format | Reader |
| --- | --- | --- |
| `*.ddt` | DirectDraw Surface: DXT1, DXT3 or 32-bit ARGB, with mip levels | `formats/dds` (decodes the largest level) |
| `*.ssm` | own model format, see below | `formats/ssm` |
| `*.txt` | Windows-1252 with CRLF: string tables, data tables, mission scripts, lists | `formats/text` (lines with section, key, value) |
| `*.tga` | uncompressed true colour TGA, 24 or 32 bit: fonts, cursor, loading screen | `formats/tga` |
| `*.tfa` | own sound compression, see below | `formats/tfa` |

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

A light has its position in values 0 to 2 (space of the joints) and its colour in values 5 to 7. Open: the meaning of the flag bytes, of the other light values and of the face flags.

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

### Fonts and sprites

A font is a TGA sheet with glyphs in rows of fixed height, starting at `!`; a glyph ends at the first empty column. The glyphs are white with a black shadow baked in, the caller's colour replaces the white. The sprite sheets of the interface are premultiplied by their alpha: `out = source + target * (1 - alpha)`.

## Front end

`menu/front_end` holds the screens (profiles, new and delete profile, main menu, quit question, missions) and reacts to mouse and keys; it returns which button sound to play and, once a mission is started, its number. It knows nothing about windows, so tests click through it directly. Texts come from `text/<language>/FrontEnd.txt` and `Patch1.txt`. Profiles are one name per line in `%APPDATA%\re-startopia\profiles.txt`.

`menu/backdrop` draws what lies behind the widgets, as the original does: the flat picture `data/Screens/backdrop texture.tga.ddt` stretched over 640x480 (there is no 3D sky in the menus) and in front of it the whole avatar model `data/Avatar/avatar.SSM` through the rasteriser of `gfx/raster`. What looks like a station beside the screen is the avatar's own body.

- Camera: at the origin of the model, looking along -y with z pointing down, focal length 340 pixels (the original passes 217600 / screen width). A pixel is sampled at its whole coordinates.
- Each menu is one take of the avatar, held in its first frame: `rightarm1out` (profile, main menu, questions), `leftarm1out` (missions), `rightarm2out` (name box). The screen the arm holds lands on the widgets without any fitting.
- Light: the three lamps of the file (position in the space of the joints, so y and z reversed; values 5 to 7 are the colour), diffuse per vertex. How strong each lamp is and the ambient light are fitted to the original's pictures; its own formula is not known. The lower inner bevel of the frame is brighter in the original.
- The glass (`screen.tga`) gets a dark gradient fixed to the lines of the picture.

Fixed pixels of each screen are compared with the original in `front_end_click_to_mission_1`, whole pictures with `tools/oracle_compare.py` (the masks and what they hide are listed in `tools/oracle/masks.txt`).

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

## Station geometry

One grid cell is 256 model units. x runs along the ring, 16 cells per segment; y runs across the tube, 32 cells. The floor is at z = 0 and z points down. `place_room` names the cell of a room's smallest corner; the collector covers 6x8 cells before rotation, the collector node 2x2.

| Seen | Model |
| --- | --- |
| inside of a segment: long wall, end wall with two doors, lock, ceiling | `data/hull double height/hull with lock.SSM`, centred on the floor: what the sub deck shows; `data/hull2` has the same parts |
| the station from outside | `data/exteriors` (`torusN`, `hubN`, `space\N`), not loaded yet |
| floor | one `data/flooring/deck00` per cell, see below |
| outline of rooms and lifts, rail along the long walls | `deck13` and `deck09` of the red player tiles, `flooring/door track alpha` |
| the two lifts | `data/Lift/lift.ssm`, the platform only (`lifthood` shows while the lift runs, assumed) |
| flag on the long wall | `data/wallflag/wallflag.SSM` |
| collector, collector node, crate | `data/Collector/collector.SSM`, `data/flag/flag.SSM`, `data/Cargo/crate.SSM` |

The exterior models do not use these coordinates as they are. `FUN_005e9190` moves the hull and the bio doors by minus the smallest x of the mesh `outer lower`, then scales x so that this mesh is 4096 wide (one segment), y by 1 and z by 1.02 (read in the decompiled code, not yet tried in the engine). `singlehull inout.SSM` holds the meshes `outer`, `inner`, `outer window`, `inner window`, `floor` and `outer lower`; the bio doors are thin in x, centred on y = 0 and belong at both ends of a segment (x = 0 and 4096, y + 4096).

A model's texture lies in its folder or in `data/`.

### What moves

Of the models placed at the start of mission 1 only the wall flag has joints; collector, collector node and crate are static. The flag plays its take `flagflap` in a loop. The file says 30 frames a second, the original plays it at 7.65: measured with 40 pictures over 9 and 52 seconds, matched against every frame of the engine (the height of the emblem on screen agrees within 0.2 pixels). The speed hangs on time, not on the frame rate. The crystal and the lightning of the collector and the ring of the node also move in the original; the exe draws them itself, they are not part of any model. Meshes named like `name*50/100+33` are blinking lights.

`StationScene` holds the segment and turns it into screen triangles for a camera: it bends the grid around the ring, clips at the near plane and drops back faces. The camera is described in [camera.md](camera.md). Not drawn yet: the crystal and glow effects, the blinking lights, the interface.

The original turns every plain floor tile at random and sprinkles other `deckNN` tiles in, from a level seed taken from the clock when a game starts (`0x4B7570`; the oracle fixes it, see [oracle.md](oracle.md)). The engine draws every free tile unturned.

### Light

Read from the Direct3D 7 calls of the running original (`trace` in [oracle.md](oracle.md)). The nine lamps of the first segment (place, colour, range) are a table in `world/station.cpp`.

| Surface | Rule, per corner, clamped to 1 |
| --- | --- |
| floor | computed by the original itself: 60/255 plus, for every lamp in range, 0.8 x colour x (1 - distance / range), whatever the angle |
| models, walls included | Direct3D 7 fixed function: ambient 0.2 plus colour x max(0, cosine) x range / (5 x distance) for every lamp in range |

Textures are filtered bilinearly, with the nearest mip level of the DDS file. Surfaces in one plane draw in order, the later one wins (the rail lies on the floor tile).

## Rendering

`Renderer::draw` clears to black, puts a texture into a rectangle with nearest sampling and can return the drawn frame (`-shot`). Both implementations produce the same pixels; `gfx_d3d9_readback` checks it at integer and fractional scales. `d3d9.dll` is loaded at run time.

`Renderer::draw_3d` draws projected triangles (640x480) with a depth buffer, textures and a light value per corner, texels below half opacity left out. Direct3D 9 does it on the card; the software path (`draw_scene` in `gfx/raster`) draws at 640x480 and scales the picture. Both filter bilinearly between mip levels chosen per pixel, pass a corner at equal depth, and interpolate light and texture in perspective. `station_from_the_menu` compares both: under 3 percent of the pixels may differ (seen: below 0.1).

## Invariants

- A reader accepts a file only if it consumes it completely and all indices are in range. Errors are exceptions.
- Everything runs without taking the focus and without sound when `STARTOPIA_BACKGROUND` is set.
- XP SP3 is the minimum: toolset v141_xp, static runtime, `tools/xp_check.py` checks the imports.
