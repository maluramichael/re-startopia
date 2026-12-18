# Architecture

An own engine that reads the data of the player's StarTopia installation. No code from the original programs.

## Modules

| Path | Content | Depends on |
| --- | --- | --- |
| `engine/core` | whole-file reading and a bounds-checked byte reader | nothing |
| `engine/formats` | one reader per file format, data only, no drawing | `core`, `gfx/image.h` |
| `engine/gfx` | `Image`, the `Renderer` interface (Direct3D 9, software with GDI), sprites and bitmap fonts (`canvas`), a triangle rasteriser (`raster`), BMP writer | `formats`, anvil (`re/viewport.h`) |
| `engine/menu` | the screens from start to mission choice, drawn into a 640x480 `Image` | `formats`, `gfx` |
| `engine/platform` | the window with mouse and keyboard, including background mode; sound output (waveOut) | anvil (`re/background.h`) |
| `app` | `startopia.exe`: command line, wiring | `engine` |
| `tests` | `startopia_test.exe` on anvil's test frame | `engine` |

Shared code of the sibling projects comes from [anvil](https://github.com/maluramichael/anvil), fetched by CMake on a fixed tag.

## File formats

| Files | Format | Reader |
| --- | --- | --- |
| `*.ddt` | DirectDraw Surface: DXT1, DXT3 or 32-bit ARGB, with mip levels | `formats/dds` (decodes the largest level) |
| `*.ssm` | own model format, see below | `formats/ssm` |
| `*.txt` | Windows-1252 with CRLF: string tables, data tables, mission scripts, lists | `formats/text` (lines with section, key, value) |
| `*.tga` | uncompressed true colour TGA, 24 or 32 bit: backdrop, fonts, cursor, loading screen | `formats/tga` |
| `*.tfa` | own sound compression, see below | `formats/tfa` |

### SSM

Little endian. A file is a list of objects up to its end, each starting with a type byte.

| Type | Object |
| --- | --- |
| 8 | empty, no data |
| 1 | light: name, parent name, 9 floats, 4 bytes |
| 0, 4, 5 | mesh: `u32` point count, that many float triples, then optional animation (marker 1) and optional geometry (marker 0) |

Animation: joints (name, 3x4 matrix stored by columns, position, next, parent, child), frame count and rate, one matrix and position per joint and frame, per point a list of (joint, weight) pairs closed by a negative number and one more negative number after the last list, then named takes with their first frame.

Geometry: `u16` submesh count, two bytes, the submeshes, the mesh name and, for type 0 only, the parent name. A submesh starts with 0 (no material), 1 (material name only) or the texture name followed by the material name, then an optional reflection map and a few flag bytes. Vertices are point index, UV and normal; faces are three vertex indices (low 24 bits, the high byte is a flag) and a normal.

Open: the meaning of the flag bytes, of the light values and of the face flags.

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

`menu/backdrop` draws the picture behind the widgets once per glass size: `backdrop.tga` and the frame, which is the model `data/Avatar/avatar.SSM` in the pose of its take `fullscreenpanel`. A vertex moves by `key * inverse(joint matrix)` of its first joint. Only the part bound to the front screen joint is drawn. The projection is fitted so that the glass of the model covers the panel of the original; its camera and lights are not reconstructed, and the 3D sky with its station is replaced by the flat picture. Fixed pixels of each screen are compared with the original in `front_end_click_to_mission_1`.

## Rendering

`Renderer::draw` clears to black, puts a texture into a rectangle with nearest sampling and can return the drawn frame (`-shot`). Both implementations produce the same pixels; `gfx_d3d9_readback` checks it at integer and fractional scales. `d3d9.dll` is loaded at run time.

## Invariants

- A reader accepts a file only if it consumes it completely and all indices are in range. Errors are exceptions.
- Everything runs without taking the focus and without sound when `STARTOPIA_BACKGROUND` is set.
- XP SP3 is the minimum: toolset v141_xp, static runtime, `tools/xp_check.py` checks the imports.
