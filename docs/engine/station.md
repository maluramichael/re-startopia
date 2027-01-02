# Station and rendering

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
| collector, collector node, crate | `data/Collector/collector.SSM`, `data/flag/flag.SSM`, `data/Cargo/crate.SSM`; the other rooms in [Building](simulation.md#building) |

A model's texture lies in its folder or in `data/`.

### What moves

Of the models placed at the start of mission 1 only the wall flag has joints; collector, collector node and crate are static. The flag plays its take `flagflap` in a loop. The file says 30 frames a second, the original plays it at 7.65: measured with 40 pictures over 9 and 52 seconds, matched against every frame of the engine (the height of the emblem on screen agrees within 0.2 pixels). The speed hangs on time, not on the frame rate.

The crate that opens is the mesh `pod1` with joints in `pod2 ani.SSM`, drawn in the skin of its kind (exe `0x635DE0`). A closed one takes 3 rounds to open and to close and 6 to fold up once its content is out; a scuzzer's stays open 22 rounds (exe `0x407790`). Assumed: the takes run at 10 pictures a second, which fits the opening in the footage; the reach of the beam's light, 384.

**Blinking lights** are meshes named `name*A/B+C`, hung on the mesh they belong to: the two halves of the ceiling windows (`ceiling01*50/100+0`, `ceiling02*50/100+33`) and the lamps of the lifts. Lit while `(place + 4 x rounds of the game + C) % B` is at most `A`, with 6 rounds a second (see [oracle.md](../oracle.md)), so one period of 100 takes 4.2 s. `place` shifts by the model's x along the ring: `((x / 2 + x) & 0xFFF) x B >> 12`. They are drawn without lamps in the picture's own colours; the `si0N` pictures of the windows are added to what is behind them, the lift lamps cover it (`0x6560A0` onwards).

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

`StationScene` holds the segment and turns it into screen triangles for a camera: it bends the grid around the ring, clips at the near plane and drops back faces. The camera is described in [camera.md](../camera.md).

### Floor

`world/floor.cpp` follows the original (`0x4B7570`). The level seed comes from the clock when a game starts (the oracle fixes it at `0x2A3D5`, see [oracle.md](../oracle.md)), the generator is that of `rand` in Visual C++ (`0x6C0320`), and the numbers are used in this order:

| Draws | Used for |
| --- | --- |
| 1 | the mission loader |
| 3 x 31 x 256 | heights, water and temperature of the bio deck (`world/land.cpp`, see [Land des Biodecks](biodeck.md#land-des-biodecks)) |
| 8192 | one byte per cell of the sub deck, cell `y * 256 + x` |
| 8192 + 1 | the other deck's cells, and one number nobody reads |
| 1 + 2 x count | `count` = draw % 1000 decals: a cell (draw & 8191), then its tile `deck02` + draw % 19 |

The low three bits of a cell's byte pick one of the eight positions of its tile (`0x642A80`). The rail along the long walls is `door track alpha` in the two positions of bytes 0 and 2. The red outlines of rooms and lifts overwrite the cells under them; a lift covers 3x2 cells.

Checked against the memory of the running original: with two seeds, all 8078 cells of the sub deck that are not under a room or an outline have the computed tile and byte, 453 decals included. Measured in mission 1 only: whether another mission draws other numbers before the floor, or has other numbers of decals, is open.

### Light

Read from the Direct3D 7 calls of the running original (`trace` in [oracle.md](../oracle.md)). The first segment has nine lamps: the hull's ceiling lamp (once, although the hull model is placed twice), the two lock lamps and the four lift lamps come from the models; those of the collector and the collector node are in no file and are constants in `world/station.cpp`.

| Surface | Rule, per corner, clamped to 1 |
| --- | --- |
| floor | computed by the original itself: 60/255 plus, for every lamp in range, 0.8 x colour x (1 - distance / range), whatever the angle |
| models, walls included | Direct3D 7 fixed function: ambient 0.2 plus colour x max(0, cosine) x range / (5 x distance) for every lamp in range |

Textures are filtered bilinearly, with the nearest mip level of the DDS file and a LOD bias of -0.4 (`MIPMAPLODBIAS`, read from the draw calls). Surfaces in one plane draw in order, the later one wins (the rail lies on the floor tile). DXT3 pictures are blended over what is behind them (`ONE`, `INVSRCALPHA`: rail, the pit's fence, the node's flag), DXT1 pictures are not. The engine draws blended surfaces after the solid ones and without writing depth; whether the original writes depth there was not read.

## Exterior

The original draws the whole station when the camera is on the bio deck. Placement, light and blending below are read from the Direct3D 7 calls of that view (`trace` in [oracle.md](../oracle.md)); `world/exterior.cpp` follows them. All coordinates are the grid's (x along the ring, y across the tube, z down).

| Seen | Model | Place |
| --- | --- | --- |
| hull of a held segment | `torusN/singlehull inout.SSM` | x = (model x - smallest x of `outer lower`) x 4096 / its length, y = 1.02 x model y - 95, z = model z, then bent with the ring |
| hull of a segment nobody holds | `torusN/singlehull inout messed.SSM` | the same, 4096 further per segment |
| bio doors | `torusN/biodoorsJOHNS NEW.SSM` | at every segment boundary: the same x, plus 125; y = 4096 + 1.02 x model y |
| door locks (`lock`, `red`) | same file | at both ends of every held segment, facing into it; the lamp `green` instead of `red` where the same administrator holds the segment behind the bulkhead |
| hub | `hubN/hub.SSM` | in the middle of the ring, not bent, not scaled: y = model y + 4001, z = model z - ring radius |
| far and near stars | `space\N/space.SSM`, `space` and `space01` | around the camera, turning around the ring's axis |
| planets | same file, `planetNN` with their atmospheres | around the camera, turning with the stars and spinning around their own vertical axis |

The ring's radius is 65536 / 2 pi = 10430.

- **Who holds a segment** (`RingHolders`, filled from the world by `app/station_play.cpp`): the bio deck's owner decides about the hull, the floor, the window lights and the land, whichever administrator that is (exe `0x5EAF00`, `0x5EAF90`, `0x5EB100`, `0x5EB1A0`, each asking `0x4D50D0`). Only the lower skin (`outer lower`) is whole when somebody holds the sub or the entertainment deck there. The original also compares two numbers of the segment (`0x9B59E1`, `0x9B59E5`) and draws the derelict hull when they differ. assumption: they are always equal, no code that writes them was found.
- **Lock lamps:** a bulkhead between two segments of one owner has the door value 1, open (exe `0x4F9110`), and the lamp follows that value (`0x5EA320`). assumption: 1 is the mesh `green`. The engine shows every other bulkhead locked, also one that is broken or unlocked between friends.
- **Floor plates:** the hull mesh `floor` (`nanofloor`, z = 607) is drawn only in a segment nobody holds, the land only in a held one (exe `0x6A7FA2`, `0x5EAF00`, `0x5B3490`). Both together do not work: the lowest land is at z = 600, and the plates are long enough that their flat middles stand up to 14 units over the bent deck, so they showed through deep pits. `-outside` has no land and shows the floor of all sixteen.

- **Window lights:** the meshes of the whole hull and of the hub named `name*A/B+C` blink by the rule of [What moves](#what-moves). The original draws hull and hub at x = 0, so their place adds nothing. They are added to the picture (`ONE`, `ONE`), `*100/100` included. Checked in eight traces for the hull: the groups drawn fit the rule, and the engine's picture of the same state differs in 0.1 percent of the pixels around the lights, another state in 0.9. The hub was out of sight there: its position is from the exe (`0x5EBBC0`), its blending assumed to be the hull's.
- **Turning:** stars, planets and the sun turn 2.25 degrees a second, a planet spins 1.884 times as far. Where they stand when a mission starts is not known; the engine starts at 0.
- **Light:** one directional light, towards (0.583, -0.583, 0.583) before the turn, plus ambient (76, 25, 35)/255 outside and (76, 76, 76)/255 on the floor and inner walls of a held segment: colour = ambient + max(0, normal . light), clamped to 1. Stars, window lights and the red lamps of the locks are unlit.
- **Blending:** window glass, the holed plating (`greeble messed`), atmospheres and the near stars lie over what is behind them (colour + rest x (1 - alpha)), the window lights are added to it. Neither writes depth.
- **Camera:** on the bio deck the original's camera may go back to y = 107972, 3800 above the floor, far outside the tube ([camera.md](../camera.md), Start and limits). `Camera::go_outside` sets these limits and starts at y = 25808, a point on that way where the pictures were compared.

`station_exterior` draws this view and compares patches of it with the colours of the original's picture. Beside the interface, 1.5 percent of the pixels differ by more than 24 levels from that picture, most of them in the window through which the original shows the terrain of the bio deck. Not drawn: the `messed` doors. The terrain is drawn on the bio deck, see [Land des Biodecks](biodeck.md#land-des-biodecks). `-station 1 -outside` shows the view in the program.

## Rendering

`Renderer::draw` clears to black, puts a texture into a rectangle with nearest sampling and can return the drawn picture (`-shot`). All three implementations (Direct3D 9 on Windows, OpenGL 3.3 on macOS and Linux, software everywhere) produce the same pixels; `gfx_d3d9_readback` and `gfx_gl_blit` check it at integer and fractional scales. `d3d9.dll` is loaded at run time.

`Renderer::draw_frame` draws a `Frame`: projected triangles in design pixels of 640x480, placed in the window by one scale and offset, and flat layers in window pixels over them. The triangles have a depth buffer, textures and a light value per corner, texels below half opacity are left out. Direct3D 9 and OpenGL do it on the card at the window's resolution; the software path (`compose` in `gfx/frame`) rasterises the window in design pixels and scales it up. The scene of a frame marked `steady` (the menus, whose textures never change) is kept (`SceneCache`) and rasterised again only when its triangles change: a standing menu costs the scaling and the layers only. Triangles are filtered bilinearly between mip levels chosen per pixel, pass a corner at equal depth, and interpolate light and texture in perspective. A `blend` triangle is laid over the picture by its texel's alpha and writes no depth. Layers are sampled nearest and laid over by their alpha (premultiplied). `station_from_the_menu` and `station_exterior` compare both paths: under 3 percent of the pixels may differ (seen: below 0.1); `gfx_gl_scene` compares a small scene that needs no game data. `display_d3d9_layers` wants the layers exact, `gfx_gl_layers` allows one level, which is what the card's blending rounds differently.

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
