# Missions

## Missions

`world/mission` reads `missions/NN/mishNN.txt` with its `{missions\00\x.txt}` includes. A block is `:label`, `if`, conditions, `then`, commands, `end`; `;` starts a comment. Without the script VM it takes the commands of the `:autorun` blocks and of the opening block (the first with `cam_pos`):

| Command | Arguments |
| --- | --- |
| `disallow decks` | `sub_deck`, `mid_deck` or `bio_deck` |
| `place_room` | x, y, two numbers (1 1 in mission 1), deck, room type, north, east, south or west |
| `placeportable` | type, x, y, deck, angle (2048 per turn), optional content |
| `exterior_graphics` | a folder; only `torusN`, `hubN` and `space\N` count, anything else is ignored |
| `cam_pos` | x, height, y, yaw, pitch of a camera move, see [camera.md](../camera.md) |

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
What mission 1 needs step by step: [mission1.md](../mission1.md).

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
(`OPT_...`, [mechanik.md](../mechanik.md)). The same options go to `load_mission` (includes, what a collector holds) and
`MissionRun`. `load_builds`, `load_class` and `load_moods` of the autorun blocks are read by `World` over the mission's
numbers. The time limit is checked by `MissionRun`: the best score wins (exe `0x4F4100`, a tie goes to the human,
assumed). What meteors and quakes do is under [Events](#events), computer players and their spies under
[Computer administrators](#computer-administrators). Where a script sets a crate on a crate, it goes to the nearest free
cell. `sandbox_*` checks each rule, `front_end_sandbox` the screen.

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
