# Architecture

An own engine that reads the data of the player's StarTopia installation. No code from the original programs.

## Modules

| Path | Content | Depends on |
| --- | --- | --- |
| `engine/core` | whole-file reading and a bounds-checked byte reader | nothing |
| `engine/formats` | one reader per file format, data only, no drawing | `core`, `gfx/image.h` |
| `engine/gfx` | `Image`, the `Renderer` interface (Direct3D 9, software with GDI), BMP writer | anvil (`re/viewport.h`) |
| `engine/platform` | the window, including background mode | anvil (`re/background.h`) |
| `app` | `startopia.exe`: command line, wiring | `engine` |
| `tests` | `startopia_test.exe` on anvil's test frame | `engine` |

Shared code of the sibling projects comes from [anvil](https://github.com/maluramichael/anvil), fetched by CMake on a fixed tag.

## File formats

| Files | Format | Reader |
| --- | --- | --- |
| `*.ddt` | DirectDraw Surface: DXT1, DXT3 or 32-bit ARGB, with mip levels | `formats/dds` (decodes the largest level) |
| `*.ssm` | own model format, see below | `formats/ssm` |
| `*.txt` | Windows-1252 with CRLF: string tables, data tables, mission scripts, lists | `formats/text` (lines with section, key, value) |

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

## Rendering

`Renderer::draw` clears to black, puts a texture into a rectangle with nearest sampling and can return the drawn frame (`-shot`). Both implementations produce the same pixels; `gfx_d3d9_readback` checks it at integer and fractional scales. `d3d9.dll` is loaded at run time.

## Invariants

- A reader accepts a file only if it consumes it completely and all indices are in range. Errors are exceptions.
- Everything runs without taking the focus when `STARTOPIA_BACKGROUND` is set.
- XP SP3 is the minimum: toolset v141_xp, static runtime, `tools/xp_check.py` checks the imports.
