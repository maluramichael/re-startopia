# File formats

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
The loader drops extra weights below 0.1, replaces a main weight below 0.1 with the last surviving extra when there is one, and divides the remaining weights by their sum when that sum is nonzero.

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
