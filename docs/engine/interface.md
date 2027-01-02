# Interface of the station

## Interface

`world/panel` draws what belongs to the mission (energy, V button, messages, trader, win and lose screen),
`world/hand` what the player does with it (pattern buffer, blueprints, build menu, build window, alien panel). Both
draw the original's art at one design pixel per art pixel, scaled by the interface factor of `gfx/layout`, and take
clicks in the same coordinates. The panel gets a click first, then the hand.

A crate opened by its window is unpacked where it stands: it needs no slot, stays on the floor until its room is laid
out and is only closed again if the plan is put away (exe `0x407D20`). Assumed: the cell under it stays taken until then.
Crates with a room's plans, a piece of furniture, a technology or a scuzzer open with the takes of
`data/Cargo/pod2 ani.SSM` (`crateopening`, `crateopen`, `crateclosing`, `folddown`, see [What moves](station.md#what-moves)).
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

`world/tech_tree` is the research chart behind the button in the window of a laboratory: nine trees one below the other,
each from the goods that start it to what follows from them. What the tech files of the mission close has no box. A box
with its crate is known, the number on it counts its improvements. The first unknown thing after a known one shows a
lamp that lights up as the work on it goes on, and so does the start of a tree no way leads to, unlit. All other boxes
stay empty and have no name under the pointer. The wheel and the slider at the right move the chart; the right button
closes it wherever it is pressed, and another window takes its place. Layout, parts and states are read from the exe
(`0x527050`, `0x527500`, `0x5284C0`, `0x525BF0`) and compared with the original's picture at 640x480 in mission 1
(`tools/oracle/scenarios/chart.txt`). Assumption: the name under the pointer waits as long as every other label. Not
built: in the original a right click on the projector of a laboratory opens the chart as well (`0x523270`).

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
