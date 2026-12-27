# Help us test

You need your own copy of StarTopia and an evening. No code, no tools. The best testers are people who remember how the game felt.

The automated tests know that a mission can be won. They do not know whether the station feels right. That is what we ask you for.

## What you can play today

- **[Release 0.2.0](https://github.com/maluramichael/re-startopia/releases/latest)**, the public download: missions 1 to 5 and tutorial 1. No combat, no computer opponents, and no sound effects or music during a mission.
- **The current source:** missions 1 to 10, all five tutorials, the sandbox with opponents and combat, music and ambient sound. Still no sound effects. [Build it yourself](building.md), or take `re-startopia-setup` from the newest [build run](https://github.com/maluramichael/re-startopia/actions/workflows/build.yml?query=branch%3Amaster+is%3Asuccess) (GitHub login needed).
- Missions 9 and 10 and multiplayer cannot be played yet.

## How it works

1. Install one of the two and point it to your game ([manual](manual.md)).
2. Pick a mission from the table. To get there without winning the ones before, turn on "Teleporter for testers" on the page Game of the launcher, start the game and press F10: the tab Teleporter goes to every level, from the main menu or out of a mission. (Release 0.2.0 does not have it yet: there, choose the mission under Workshop, "Start in mission", or type its folder number; mission 8 is folder `7`.)
3. Play it next to the original: the real game if you can run it, otherwise the video.
4. [Open an issue](https://github.com/maluramichael/re-startopia/issues/new/choose) and tell us what differs. "Everything felt right" is a useful report too.

You do not have to finish a mission. Twenty minutes in one mission, looked at closely, help more than a quick run through all of them.

## Missions

The video times are where the original's briefing starts. The videos are other players' recordings of the original game.

| Mission | Folder | Video |
|---|---|---|
| 1 The Groulien Workers Party | `1` | [1:34](https://www.youtube.com/watch?v=8i2n0Ku1e4I&t=94s) |
| 2 The Grey Council | `2` | [0:56](https://www.youtube.com/watch?v=rzXfIWV1Oek&t=56s) |
| 3 The Targ Collective | `3` | [0:31](https://www.youtube.com/watch?v=x1oKffds9Bw&t=31s), [part 2](https://www.youtube.com/watch?v=uyB9RtZJmkI) |
| 4 The Galactic Rehabilitation Authority | `11` | [0:33](https://www.youtube.com/watch?v=A0jjxHdDDcw&t=33s) |
| 5 The Turakken Committee | `12` | [0:36](https://www.youtube.com/watch?v=wRHy2xc2BMs&t=36s) |
| 6 The Karmarama Commune | `5` | [0:36](https://www.youtube.com/watch?v=h9u9fLWRkSo&t=36s), [part 2](https://www.youtube.com/watch?v=y3-z2strtTA) |
| 7 The Kasvagorian Kingdom | `6` | parts [1](https://www.youtube.com/watch?v=WWFFVhDcLVc), [2](https://www.youtube.com/watch?v=9SnbBQ3CnzM), [3](https://www.youtube.com/watch?v=k4gRp6f4VLE), [4](https://www.youtube.com/watch?v=fqckC61hz3M) |
| 8 The Zedem Conclave | `7` | [0:36](https://www.youtube.com/watch?v=8Ef8bOfH1kA&t=36s) |
| Tutorials | main menu | [one video](https://www.youtube.com/watch?v=93nSluEgLDo) |

## What to look at

**Feel.** Does the camera move, turn and change height the way you remember? Do beaming, placing a blueprint and the panels react the same? Is anything fiddly that was easy before?

**Speed.** How long do the scuzzers take to build a room? How fast do visitors walk, how often do ships arrive, how long do research, production and growing take?

**Money and needs.** Prices, energy coming in, what a trade pays, how quickly visitors get hungry, tired or ill. Read the numbers off the panels, in the original and here.

**Health and damage.** How long does a patient live without a doctor? How many hits does a fighter or a room take?

**Mechanics.** Building, hiring and firing, trading, research, the bio deck, prison, temple. Does anything work that should not, or the other way round?

**Opponents.** Do they build, expand, ally and attack when you expect it? How does a fight for a segment run?

**The mission.** Goals, messages of VAL, winning and losing: at the right moment, in the right order?

**Picture and sound.** Missing or wrong models, textures, lights, speech or music.

**Languages.** The game has English, German, French, Italian and Spanish (your copy may hold only some of them). Play in yours: are texts and speech in the right language? Is anything cut off, missing, left in English, or are letters with accents broken? Do the few texts we translated ourselves read naturally?

## What a good report has

- the mission and roughly where on the station
- what happens here, and what the original does
- how you know: the real game, a video with the time, or your memory. Memory is fine, just say so
- a screenshot or a short clip if something can be seen
- the version of the engine (shown in the launcher), your system, and whether your game is the CD, GOG or Steam version
- the language you played in
- for a crash or a freeze: `startopia.log` from the folder of the program

Numbers beat adjectives, but a feeling is a start. "The scuzzers seem too slow" is enough for us to go and measure it. If you can measure it yourself: "the berth was built in 40 seconds in the original, 70 here".

Please do not attach files of the game. Screenshots and clips are fine.

Whoever sends a report that helps gets a place with their avatar in the [README](../README.md#contributors), if they like. Just say so in the issue.

## Also wanted

- Does it run with the Steam version? Only the English GOG release is tested.
- Does it run on a real Windows XP machine?
