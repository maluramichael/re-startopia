# Architecture

An unofficial fan-made engine that reads the data of the player's StarTopia installation. No code from the original programs.

## Modules

See the [documentation index](README.md) for all project docs.

| Path | Content | Depends on |
| --- | --- | --- |
| `engine/core` | whole-file reading, bounds-checked readers for bytes and bits, and the clock | anvil (`re/ci_path.h`) |
| `engine/formats` | one reader per file format, data only, no drawing | `core`, `gfx/image.h`, `platform/files.h` |
| `engine/gfx` | `Image`, the `Renderer` interface (Direct3D 9, OpenGL, software), what a picture is made of (`frame`), where it goes in the window (`layout`), sprites and bitmap fonts (`canvas`), a triangle rasteriser (`raster`), BMP writer | `platform/window.h`, anvil (`re/viewport.h`, `re/perf.h`) |
| `engine/menu` | the screens from start to mission choice and the display options, as a `Frame` | `core`, `formats`, `gfx`, `platform`, `world`, anvil (`re/menu.h`, `re/log.h`, `re/perf.h`) |
| `engine/world` | the simulation (`world`, `scuzzers`, `class_data`, see [Simulation](engine/simulation.md#simulation)), the start of a mission (`mission`), the station with its segments and decks (`station`) and from outside (`exterior`) as 3D scenes, the game camera (`camera`), the player's actions and panels (`hand`, `panel`, `roster`, `tech_tree`), the mission script (`mission_run`), saved games (`save`) | `core`, `formats`, `gfx`, `platform/files.h`, anvil (`re/ci_path.h`) |
| `engine/platform` | the window with its modes, mouse and keyboard, including background mode; `startopia.ini` (`settings`); sound output (a small mixer on waveOut, on SDL outside Windows); folders (`files`). Win32 and, for macOS and Linux, SDL ([macos.md](macos.md), [linux.md](linux.md)) | `core`, `formats/tfa.h`, `gfx/image.h`, `gfx/layout.h`, anvil (`re/background.h`, `re/ci_path.h`, `re/perf.h`, `re/sdl`) |
| `app` | `startopia.exe`: command line (`options`), wiring, the station while played (`station_play`: camera ticks and game rounds, `station_input`: clicks and keys, `station_overlay`: pointer, tooltip, reticles), the films before the menu (`films`), the autopilot of `-autopilot` (`autopilot`), its caption and video for `-showcase` (`showcase`, see [durchspielen.md](durchspielen.md)) | `engine`, anvil |
| `launcher` | `re-startopia-launcher.exe`: the controls of this game (`startopia.cpp`: one per switch and ini key, the game folder, the title picture from the player's loading screen) on the launcher of anvil (core and window "Big Box") | anvil (`re/launcher`), `engine`, `setup/game_check` |
| `tests` | `startopia_test.exe` on anvil's test frame | `engine`, sources of `app`, `launcher`, `setup`, anvil |

`gfx` and `platform` include each other, and so do `formats` and `platform`.

Shared code of the sibling projects comes from [anvil](https://github.com/maluramichael/anvil), fetched by CMake on a fixed tag.

## Where is what

| File | Sections |
| --- | --- |
| [engine/formats.md](engine/formats.md) | "File formats" |
| [engine/menus.md](engine/menus.md) | "Front end", "Films", "Credits", "Languages", "Performance display", "The menu behind F10", "Pausenmenü", "Spielstände" |
| [engine/sound.md](engine/sound.md) | "Ton im Spiel" |
| [engine/missions.md](engine/missions.md) | "Missions", "Mission script", "Events" |
| [engine/interface.md](engine/interface.md) | "Interface" |
| [engine/simulation.md](engine/simulation.md) | "Simulation", "Building", "Handel und Fabrik", "Cargo hold", "Scuzzers" |
| [engine/people.md](engine/people.md) | "Besucher und Bewohner", "Recycler", "Sick bay and diseases", "Contagion and vermin" |
| [engine/fighting.md](engine/fighting.md) | "Security", "Combat", "War" |
| [engine/rooms.md](engine/rooms.md) | "Research", "Star Temple", "Viewing Gallery", "Bars", "Disco", "HoloSuite", "Orophux", "Casino", "Plaza Fountain" |
| [engine/station.md](engine/station.md) | "Station geometry", "Exterior", "Rendering", "Windows and scaling" |
| [engine/biodeck.md](engine/biodeck.md) | "Land des Biodecks", "Visits to the bio deck", "Pflanzen und Ernte" |

## Invariants

- Every switch of `app/options.cpp` and every key of `startopia.ini` has a control in the launcher. `tests/launcher_test.cpp` fails when a switch of `app/options.cpp` or a setting of `platform/settings.cpp` (`entries`) has none; the other ini keys are not checked by it.
- A reader accepts a file only if it consumes it completely and all indices are in range. Errors are exceptions.
- Everything runs without taking the focus and without sound when `STARTOPIA_BACKGROUND` is set.
- XP SP3 is the minimum: toolset v141_xp, static runtime, `tools/xp_check.py` checks the imports.
