# re-startopia

<!-- links:start -->
[![Support me on Ko-fi](https://malura.de/assets/badge/kofi.svg)](https://malura.de/go/kofi?ref=re-startopia) [![Check out my page](https://malura.de/assets/badge/malura.svg)](https://malura.de/go/site?ref=re-startopia)
<!-- links:end -->

An own engine for StarTopia (Mucky Foot, 2001), written in C++ for Windows XP and later. It reads the data files of your own copy of the game. It contains no code from the original executables and no game data.

## Status

The engine starts into the menus of the game: profiles, main menu and mission choice, with music and button sounds. Only the first mission can be played, and it can be won. Choosing mission 1 leads from the loading screen into the first segment of its station, textured and lit like the original, where the camera moves (`-station 1` starts there, mission 1 only so far). There a click beams a crate into the pattern buffer, and a plan crate unpacks into a blueprint that places the port, lavotron, dine-o-mat or recharger (`r` turns it, the right button cancels). The berth's floor plan is drawn with two clicks on opposite corners, can be resized by its edges and corners or moved, and is then furnished with bunks and a door. Scuzzers out of their crates build the rooms, carry, repair and clean; salt hogs arrive through the port, use the rooms and can be hired and fired with a click. It reads all textures, models, texts and sounds of an installation.

<!-- status:start -->
**Features: 45 of 95 (47 %).** Data 7/9, Graphics 6/9, Interface 11/16, Station 12/21, Aliens 5/12, Economy 1/5, Conflict 0/4, Missions 2/11, Modes 0/3, Game 0/2, Extras 1/3. As of 2026-12-22 20:11, details in [docs/progress.md](docs/progress.md).

![Progress](docs/progress.svg)
<!-- status:end -->

## Build

Visual Studio 2022 with the components "MSVC v141 x86/x64" and "C++ Windows XP Support", CMake 3.20 or newer.

```
pwsh -File tools/build.ps1
```

The programs end up in `.local/bin`.

`re-startopia-launcher.exe` is the way to play: a small window with the game folder, the language, the display settings and every start switch of the engine, then **Play**. It writes `startopia.ini` beside the programs.

```
.local\bin\re-startopia-launcher.exe
``` The tests use an installation under `.local/game/app`; without it the cases that need game data are skipped.

```
.local\bin\startopia.exe -game "C:\path\to\StarTopia"
```

`-language German` picks another language of your installation, `-renderer gdi` the software renderer, `-shot picture.bmp` draws one frame without showing a window. Esc closes the menus and opens the pause menu in a mission (`-pause` starts with it open). `-station 1` shows the first station segment of mission 1 (`-station 1 -outside` the station from outside, with the same camera keys), and a texture path as argument shows that texture, instead of the menus.

The game runs in any window size up to 4K and beyond. The 3D view fills the window and shows more to the sides on wide screens; menus, panels, pointer and text are scaled by a factor chosen from the window size. Alt+Enter switches between window and borderless full screen. Options in the main menu chooses window, borderless or full screen, the size and the interface scale, and writes them to `startopia.ini` beside the exe. The same on the command line: `-mode window|borderless|fullscreen`, `-res 2560x1440`, `-uiscale 2`, `-integer 0` (fractional interface scale), `-borders black` (beside the loading screen, blurred by default).

## Autopilot

```
.local\bin\startopia.exe -autopilot -game "C:\path\to\StarTopia"
```

The program plays itself from the first menu to the win screen of mission 1: it chooses a profile and the mission, reads the messages, beams crates, builds, trades and hires. It does so with the pointer, the mouse buttons, typed keys and the camera keys only, which go to the same handlers as the input of a player; the game is read-only to it. **Helps: none.** It runs at the speed of the game (Esc ends it). With `-background` it runs hidden and silent in about half a minute, `-shot win.bmp` writes the win screen, and the exit code is 0 if the mission was won. It does not play further than mission 1.

## Layout

| Folder | Content |
| --- | --- |
| `engine/` | file readers, renderer, menus, window and sound |
| `app/` | `startopia.exe` |
| `launcher/` | `re-startopia-launcher.exe` |
| `tests/` | `startopia_test.exe` |
| `docs/` | [architecture](docs/architecture.md), [progress](docs/progress.md), notes on the original game and the plan (German) |
| `tools/` | build, checks, survey scripts |

## License

Apache-2.0, see [LICENSE](LICENSE) and [NOTICE](NOTICE). Game data and trademarks belong to their respective owners.
