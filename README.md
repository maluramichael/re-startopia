# re-startopia

<!-- links:start -->
[![Support me on Ko-fi](https://malura.de/assets/badge/kofi.svg)](https://malura.de/go/kofi?ref=re-startopia) [![Check out my page](https://malura.de/assets/badge/malura.svg)](https://malura.de/go/site?ref=re-startopia)
<!-- links:end -->

An own engine for StarTopia (Mucky Foot, 2001), written in C++ for Windows XP and later. It reads the data files of your own copy of the game. It contains no code from the original executables and no game data.

## Status

The engine starts into the menus of the game: profiles, main menu and mission choice, with music and button sounds. There is nothing to play yet. Choosing mission 1 leads from the loading screen into the first segment of its station, textured and lit like the original, where the camera moves (`-station 1` starts there, mission 1 only so far). There a click beams a crate into the pattern buffer, and a plan crate unpacks into a blueprint that places the port, lavotron, dine-o-mat or recharger (`r` turns it, the right button cancels). The berth's floor plan is drawn with two clicks on opposite corners, then furnished with bunks and a door. Scuzzers out of their crates build the rooms, carry, repair and clean; salt hogs arrive through the port, use the rooms and can be hired and fired with a click. It reads all textures, models, texts and sounds of an installation.

<!-- status:start -->
**Features: 32 of 92 (35 %).** Data 7/9, Graphics 4/9, Interface 7/15, Station 11/21, Aliens 3/10, Economy 0/5, Conflict 0/4, Missions 0/11, Modes 0/3, Game 0/2, Extras 0/3. As of 2026-12-21 07:42, details in [docs/progress.md](docs/progress.md).

![Progress](docs/progress.svg)
<!-- status:end -->

## Build

Visual Studio 2022 with the components "MSVC v141 x86/x64" and "C++ Windows XP Support", CMake 3.20 or newer.

```
pwsh -File tools/build.ps1
```

The programs end up in `.local/bin`. The tests use an installation under `.local/game/app`; without it the cases that need game data are skipped.

```
.local\bin\startopia.exe -game "C:\path\to\StarTopia"
```

`-language German` picks another language of your installation, `-renderer gdi` the software renderer, `-shot picture.bmp` draws one frame without showing a window. Esc closes the menus and opens the pause menu in a mission (`-pause` starts with it open). `-station 1` shows the first station segment of mission 1 (`-station 1 -outside` the station from outside, with the same camera keys), and a texture path as argument shows that texture, instead of the menus.

## Layout

| Folder | Content |
| --- | --- |
| `engine/` | file readers, renderer, menus, window and sound |
| `app/` | `startopia.exe` |
| `tests/` | `startopia_test.exe` |
| `docs/` | [architecture](docs/architecture.md), [progress](docs/progress.md), notes on the original game and the plan (German) |
| `tools/` | build, checks, survey scripts |

## License

Apache-2.0, see [LICENSE](LICENSE) and [NOTICE](NOTICE). Game data and trademarks belong to their respective owners.
