# re-startopia

<!-- links:start -->
[![Support me on Ko-fi](https://malura.de/assets/badge/kofi.svg)](https://malura.de/go/kofi?ref=re-startopia) [![Check out my page](https://malura.de/assets/badge/malura.svg)](https://malura.de/go/site?ref=re-startopia)
<!-- links:end -->

An own engine for StarTopia (Mucky Foot, 2001), written in C++ for Windows XP and later. It reads the data files of your own copy of the game. It contains no code from the original executables and no game data.

**Where it stands:** work in progress. Missions 1 to 7, "The Groulien Workers Party", "The Grey Council", "The Targ Collective", "The Galactic Rehabilitation Authority", "The Turakken Committee", "The Karmarama Commune" and "The Kasvagorian Kingdom", tutorials 1 to 3 and the sandbox can be played from the main menu. The campaign stops after mission 7.

## Status

<!-- status:start -->
**Features: 112 of 132 (85 %).** Data 8/9, Graphics 6/9, Interface 19/20, Station 30/34, Aliens 14/16, Economy 4/5, Conflict 5/5, Missions 8/11, Modes 5/8, Game 2/3, Extras 11/12. As of 2026-12-25 08:17, details in [docs/progress.md](docs/progress.md).

![Progress](docs/progress.svg)
<!-- status:end -->

## What works

- **Mission 1 from start to finish.** VAL's messages with speech, the mission goals, the second station segment, the trader, the sick bay and the win screen.
- **Mission 2, the hospital.** Waves of patients, doctors at the sick bays, five calls for help, inspectors, and a hundred cures to win.
- **Mission 3, the trading post.** The star dock and the merchants' ships, a factory that makes goods, a cargo hold for what would spoil on the floor, both neighbouring segments, a loan with a bank that wants it back.
- **Mission 4, the prison.** A brig with its cells, security scuzzers and guards, a hundred convicts to rehabilitate, bombs and disguised assassins.
- **Mission 5, the research station.** A laboratory with its analyser, Turakken scientists, a technology tree and twenty discoveries to make.
- **Mission 6, the commune.** A bio deck to shape and farm, hired Karmaramas, a delivery of fifty food crates, then a race for the station against a computer administrator.
- **Mission 7, the war.** Two computer administrators: set them to foe, break their bulkheads open with a security scuzzer and take segments until both have lost their energy collector.
- **Building.** Beam crates into the pattern buffer, place blueprints, draw a berth in any size, resize or move the plan and furnish it. Scuzzers build, carry, repair and clean.
- **Save and load.** The Save and Load screens of the original: named saved games, overwrite and delete with a question, "Play Saved Game" in the main menu. Every profile has its own saved games and its own progress: a won mission opens the next.
- **Aliens.** Visitors arrive through the port, queue for the Dine-o-Mat, the Lavotron and their bunks, and can be hired and fired. Skill, dedication and loyalty set the price.
- **Entertainment deck.** Keys 1 and 2 or the deck buttons switch decks. Scuzzers and aliens take the lift up to a motel, a general shop, a music shop, a Love Nest run by a Siren, and plaza benches and lamps.
- **Watch it play itself.** `-autopilot` goes from the first menu to the win screen of mission 1 (with `-station 2`, `3` or `11` through mission 2, 3 or 4, `-station 12`, `5` or `6` through mission 5, 6 or 7) with pointer, buttons and keys only, without helps. `-showcase` shows that run in a window that leaves your focus alone, `-showcase-record` films it in Full HD with sound.
- **Modern screens.** Any window size up to 4K and beyond, window, borderless or full screen, a wider 3D view on wide screens and a scaled interface. Direct3D 9 with a software fallback.
- **A launcher** with every setting and start switch of the engine. It finds a GOG or Steam copy, and with a game folder its box shows the game's own loading screen.

![The station of mission 1 while it runs](docs/images/station.jpg)

| ![Alien information window](docs/images/hire.jpg) | ![Drawing a berth](docs/images/berth.jpg) | ![The station from outside](docs/images/outside.jpg) |
| --- | --- | --- |
| Hire the Salt Hogs who arrive | Draw a berth, then furnish it | The station from outside |

![The launcher](docs/images/launcher.png)

All pictures are taken by the engine and the launcher themselves (`pwsh -File tools/shots.ps1`).

## Not there yet

- Missions 6 to 10, tutorials 4 and 5 and multiplayer. The sandbox has no computer players and no bio deck.
- Mission 4 without the Security Column.
- The other rooms of the entertainment deck (bars, holosuite, larger hotels and more).
- The bio deck, combat and the rest of the economy.
- Sound effects and music during a mission (there is speech, and music in the menus).
- A few numbers of mission 1 are estimates and not yet measured against the original.

## Install

You need your own installed copy of StarTopia and Windows XP or newer. No compiler needed.

1. Download `re-startopia-setup.exe` from the [latest release](https://github.com/maluramichael/re-startopia/releases/latest) and run it. Windows may warn about the unsigned file: "More info", then "Run anyway".
2. The setup looks for a GOG or Steam installation of the game. Otherwise choose the folder that holds `data`, `missions` and `text` with "Browse...".
3. Click "Install". It installs for your user only, without admin rights, and only reads your copy of the game.
4. Start "RE Startopia" from the Start menu and press **Play**.

Uninstall through "Installed apps" of Windows. A portable zip is on the same release page.

## Build from source

Visual Studio 2022 with the components "MSVC v141 x86/x64" and "C++ Windows XP Support", CMake 3.20 or newer.

```
pwsh -File tools/build.ps1 -NoTest
.local\bin\re-startopia-launcher.exe
```

The launcher finds a GOG or Steam copy of the game by itself, otherwise choose the game folder. Press **Play**. It writes `startopia.ini` beside the programs. Without the launcher: `.local\bin\startopia.exe -game "C:\path\to\StarTopia"`.

A native macOS build for development, with the launcher: `sh tools/build-mac.sh -t`, see [docs/macos.md](docs/macos.md).

## Controls

| Input | Effect |
| --- | --- |
| Cursor keys, or the mouse at a screen edge | move the camera |
| Insert, Delete, mouse wheel | camera height |
| Middle button or right Ctrl, held | look around |
| Left click | beam, place and unpack crates, pick an alien, press buttons |
| `r` | turn the blueprint |
| Right button | drop the blueprint or close what is open; on the empty floor the build menu |
| Esc | pause menu: save, load, options, quit |
| Alt+Enter | window or full screen |

## Command line

| Switch | Effect |
| --- | --- |
| `-autopilot` | plays mission 1 by itself, with `-station 2` or `3` that mission; with `-background` hidden and silent in about half a minute, exit code 0 on a win |
| `-showcase` | the autopilot to watch: a caption with its step, `+` and `-` change the speed, Esc ends it, ten seconds after the win the window closes |
| `-showcase-window 0,0,960,570`, `-showcase-speed max`, `-showcase-sound`, `-showcase-hold` | its place on the screen, its speed (1 to 128 or `max`), sound (at 1x), keep the window open |
| `-showcase-record run.mp4` | film the run unseen: 1920x1080 with sound, needs `ffmpeg` in PATH and Direct3D 9 |
| `-mode window\|borderless\|fullscreen`, `-res 2560x1440` | window |
| `-uiscale 2`, `-integer 0`, `-borders black` | interface scale, fractional scale, borders of the loading screen |
| `-language German` | another language of your installation, as under Options |
| `-renderer gdi` | software renderer |
| `-station 1`, `-outside`, `-pause` | start in the station of mission 1, see it from outside, start paused |
| `-credits 0` | start with the credits, from this second on |
| `-shot picture.bmp` | draw one frame without showing a window (with `-autopilot` the last one) |

A texture path as argument shows that texture instead of the menus. How the autopilot works: [docs/durchspielen.md](docs/durchspielen.md) (German).

## Development

`pwsh -File tools/build.ps1` builds and runs the tests; the programs end up in `.local/bin`. The tests use an installation under `.local/game/app`; without it the cases that need game data are skipped.

## Layout

| Folder | Content |
| --- | --- |
| `engine/` | file readers, renderer, menus, window and sound |
| `app/` | `startopia.exe` |
| `launcher/` | `re-startopia-launcher.exe` |
| `setup/` | `re-startopia-setup.exe` |
| `tests/` | `startopia_test.exe` |
| `docs/` | [architecture](docs/architecture.md), [progress](docs/progress.md), notes on the original game and the plan (German) |
| `tools/` | build, checks, survey scripts |

## License

Apache-2.0, see [LICENSE](LICENSE) and [NOTICE](NOTICE). Game data and trademarks belong to their respective owners.
