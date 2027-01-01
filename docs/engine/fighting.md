# Fighting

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
neighbour's part is drawn, not its plants. The ring closes: at the seam opposite the start, where a station's segments
go from 7 to -8, a segment is bought, broken into, taken and walked into as at any other bulkhead, and the sixteenth
segment of a deck opens on both sides.

**Beyond an open bulkhead** (`StationPlay::beyond`, `MissionRun::campaign`, `MissionRun::share`). Rooms, crates, rubbish and walkers of the
neighbour are drawn behind it, and the player calls its fighters onto people, rooms and muster points there as in its own
part (at war only). As many as are called walk up to the bulkhead and go through, and walk back once nothing there is
called any more. There they are intruders: `Peep::side` names the human by the number of the station's owner
(`World::side_for`), since 0 is always the owner. The computer's fighters still turn up behind the bulkhead without
walking to it.
