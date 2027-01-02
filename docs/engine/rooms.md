# Special rooms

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

`world/gallery.cpp`: the shutters (`Room::shutter`) and a visit (`World::gaze`). Shutters and stars lie beyond the hull, so the station cuts a window into the wall behind a gallery (`cut_window` in `world/station_mesh.cpp`). The statue of Father Zeodorus is a piece of furniture like the bench: a room of one cell. Tests: `tests/gallery_test.cpp`.

## Bars

`world/bar.cpp`: seats and the round of a guest (`World::drink`). `Peep::place` is the counter or table, `charge` the seat, `act` what it does there and `spot` where its walk inside the bar started, so saved games need no field of their own. The rules are in `docs/mechanik.md`, "Bars". What only shows is not saved: the pianist droid (`Room::playing`, `played`) is a `Figure`, the steam over a counter is `Effects::steam`, the sparks of a faulty one `Effects::sparks`, the loops are started by `app/station_sound`. Tests: `tests/bar_test.cpp`; with `STARTOPIA_SHOTS` set they write pictures. The Slugpartment is a fourth bar: its pieces are `slug_bar_bar` and `slug_bar_table`, a pod with one seat (`bar_pod`).

## Disco

`world/disco.cpp`: the record, the DJ and the lights (`World::play_disco`, state in `Room::disco`) and a guest's round (`World::dance`). The station draws a `DiscoPose` per disco. `world/station_disco.cpp` lights it: what stands still of a finished disco lies in `Parts::halls` instead of with the other triangles, because its light is worked out anew for every picture from the normals `emit()` leaves in the corners (`light_by_disco`), then the dots are added (`sparkle`); the same happens to doors, DJ and guests. The lamps are `Effects::lamp`. The loop plays at the record's pitch (`StationPlay::room_loop`). Rules in `docs/mechanik.md`, "Disco". Tests: `tests/disco_test.cpp`.

## Room doors

`world/room_doors.cpp`: the doors of the rooms of free size (`RoomDoor`, in `Room::doors` one for each fitting, those of the doors are used). `World::run_doors` moves them once a round, `World::passage` says whether somebody in a room is about to go through one, `World::stopped_by_door` has it ask and wait: `World::run` comes to the round of the room only when the way is free. Guests of a berth, a love nest or a laboratory walk out with `Peep::busy` below 0 (`go_out`). `refit` shuts all doors of a room.

`world/station_doors.cpp` draws the leaves of a finished room, a `DoorPose` for each door that is not shut; `build_leaves` in `world/station_rooms.cpp` knows how the leaves of a room move, and puts them shut into plans and building sites. A figure goes through the cell of the door (`on_way` in `world/station_poses.cpp`) and stands while `World::waits_at_door`. `StationPlay::hear_doors` plays `door_sound`. The doors of motel, hotels, HoloSuite, recycler and the cells of the brig are others and stay where they are. Rules in `docs/mechanik.md`, "Room doors". Tests: `tests/room_doors_test.cpp`; with `STARTOPIA_SHOTS` set they write pictures.

## HoloSuite

`world/holosuite.cpp`: door and show (`World::run_holosuite`, state in `Room::holo`) and a guest's round (`World::watch_show`, only `Peep::busy` counts it). `world/station_holo.cpp` draws it: a `HoloPose` per room, the light in the dome (`Effects::holosuite`) and the guest as a hologram (`Figure::hologram`). The outer side of the windows is drawn after the light, so that it lies over it. `StationPlay` hears the door and the show (`hear_holosuites`) and names the film (`film`). Rules in `docs/mechanik.md`, "HoloSuite". Tests: `tests/holosuite_test.cpp`; with `STARTOPIA_SHOTS` set they write pictures.

## Orophux

`world/orophux.cpp`: the creature (`World::run_orophux`, state in `Room::orophux`) and a guest's round (`World::ride_orophux`; `Peep::act` says how far it is, `place` where it stands). The frames of the takes are in a table there, a test compares it with the model. `world/station_orophux.cpp` draws it, an `OrophuxPose` per room; `lean` in `formats/pose.cpp` bends a worn one. `StationPlay` hears the guests go up and down (`hear_orophuxes`) and names the loop (`tossing`). Rules in `docs/mechanik.md`, "Orophux". Tests: `tests/orophux_test.cpp`; with `STARTOPIA_SHOTS` set they write pictures.

## Casino

`world/casino.cpp`: the Roulesse wheel (`World::run_casino`, state in `Room::casino`) and a guest's round (`World::gamble`; `Peep::act` says what it is at, `stride` for how many rounds, `charge` what it has staked on, `place` where it stands). The frames of the races' takes are in a table there, a test compares it with the models. `world/station_casino.cpp` draws it, a `CasinoPose` per room: ball, pockets and the lamps of the desks, which are no part of the hall's mesh; the mesh `casino top` only shows while the room is built. `StationPlay` hears stakes and winners (`hear_casinos`) and names the loop of the wheel with its pitch (`whirring`). Rules in `docs/mechanik.md`, "Casino". Tests: `tests/casino_test.cpp`; with `STARTOPIA_SHOTS` set they write pictures.

## Plaza Fountain

`world/fountain.cpp`: the level of the water (`Fountain::step`, state in `Room::fountain`) and a guest's round (`World::enjoy_fountain`; `Peep::act` says what it is at, `stride` for how many rounds, `place` where it sits). The frames of the races' takes on the bench are in a table there, a test compares it with the models. `world/station_fountain.cpp` draws the water, a `FountainPose` per room; the rest is the model. The original has no sound for it. The way to a place is a line through a few points (`world/room_way.h`), as in the casino. Rules in `docs/mechanik.md`, "Plaza Fountain". Tests: `tests/fountain_test.cpp`; with `STARTOPIA_SHOTS` set they write pictures. What the tests of the rooms on this deck share is in `tests/mid_deck_room.h`.
