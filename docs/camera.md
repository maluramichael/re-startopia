# Camera

How the camera of the original behaves, read from the exe and checked against the running game (`tools/oracle/scenarios/camera.txt`). Code: `engine/world/camera`, `app/station_play`.

## Space

Station coordinates: x along the ring, y across the tube, height above the floor; one cell is 256 units. Angles count 2048 per turn. At yaw 0 the camera looks towards smaller y, a positive pitch looks down.

The grid is a ring: 16 segments of 16 cells close the circle (x wraps at 65536), so the radius is 10430 units and the floor rises to both sides. Positions and limits are in the unrolled grid; only the picture is bent, around the camera's own x. With that the curved floor line of the end wall and the pictures at the side limit match.

## Values

The exe registers its tuning values by name. Those the camera uses:

| Name | Value | Meaning |
| --- | --- | --- |
| `CAMERA_LENS` | 554 | focal length in pixels at 640 wide, 60 degrees across |
| `CAMERA_FPS` | 24 | camera ticks per second |
| `CAMERA_KEY_MOVE_SCALE` | 25 | added to the speed per tick while a movement key is held |
| `CAMERA_SCROLL_DAMPING`, `CAMERA_ROT_DAMPING` | 0.23 | share of the speed lost per tick |
| `CAMERA_PIVOT_DX`, `_DY` | -0.2, 0.2 | turn speed added per pixel of mouse travel |
| `CAMERA_GLIDE_SPEED` | 80 | units per tick of a scripted move |
| `CAMERA_GLIDE_DANGLE`, `_DTILT` | 10 | angle units per tick of a scripted move |
| `CAMERA_MAX_NON_BIO_ALT` | -2350 | highest height on the lower decks (the bio deck has 3800) |

Holding a key therefore reaches 25 / 0.23 = 109 units per tick, and every tick of holding moves 109 units in total.

## Start and limits

A mission starts at x = 2056 (read from the floor vertices the original hands to Direct3D), y = 7972, 2000 above the floor, yaw 0, pitch 107. Height stays between 100 and 2350, y between 220 and 7972. With the first segment alone x stays between 512 and 3740: two cells in from its first cell and 100 short of its last, as the exe computes it from the cells the player owns; both ends match the original's pictures.

On the bio deck the height ends at 3800 (`CAMERA_MAX_BIO_ALT`) and y at 7972 + 100000 = 107972: `PivotCamera::LockToSegments` (`0x494580`) widens the limits of the lower decks by `CAMERA_BIODECK_ZRANGE` (default 100000) to both sides. At 109 units per tick that takes about 38 seconds of holding "back"; after 12 seconds a trace had the camera at y = 38851, still on its way. After 48 and after 56 seconds of holding "back" and "up", two traces of the original both have it at x = 2056, 3800 high, y = 107971.5, and the engine's picture from there matches the original's (`station_exterior`). The view matrix of such a trace is in a frame bent around grid x = 0, not around the camera: with a = x / 10430 and r = 10430 - height, the eye reads (r sin a, r cos a - 10430, -y). The engine does not build the other end (y = 220 - 100000 = -99780) or the collision with the tube.

## Controls

| Input | Effect |
| --- | --- |
| cursor keys | move ahead, back, left, right, level with the floor |
| Insert, Delete | up, down |
| mouse wheel | one notch away from the player is up: 150 added to the speed once, 652 units in all |
| middle button or right Ctrl held, mouse moved | look around; the pointer stays in place |
| mouse at the edge of the screen | moves like the cursor keys; only the outermost pixels of the 640x480 picture do it (x of 1 does, 3 does not; 639 does, 638 does not) |

Cursor keys, Insert, Delete, wheel and edge were checked in the running game; looking around with the mouse comes from the exe alone. The original lets the player choose what the wheel does; only the default is built.

## Pictures between ticks

The camera moves 24 times a second, but the program draws as fast as the screen takes pictures (Present waits for it; 145 a second on a 144 Hz monitor, about 1.5 ms of CPU each for the 5000 triangles of the segment). Each picture blends the camera of the last two ticks (`Camera::between`, position and angles, yaw the short way round), so the view runs one tick, about 42 ms, behind the keys. Drawing only on a tick gave 24 pictures a second, which looked clunky. The log says every 120 pictures how fast the station runs (`station: ... pictures a second`). Not measured: whether the original blends its camera the same way (assumed it draws on every frame).

## `cam_pos`

`cam_pos x height y yaw pitch`: x and y in tenths of a cell, height in percent of the highest. The camera glides there, position at most 80 units a tick, each angle at most 10 a tick, the short way round. Mission 1 says `cam_pos 70 90 210 1536 256` once the adviser has spoken three times: looking down along the ring from 2115 high.

The script VM is not there yet: the engine starts that glide 30 seconds into the mission unless the player has moved the camera. User input does not stop a glide yet.

## Open

- Limits with more than one segment, bulkhead collisions.
- Turning with keys, the zoom actions along the view direction, the mouse sensitivity setting.
