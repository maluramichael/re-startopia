# Building

How to build re-startopia, an unofficial fan-made engine for StarTopia, from source.

## Requirements

Visual Studio 2022 with the components "MSVC v141 x86/x64" and "C++ Windows XP Support", CMake 3.20 or newer, git, [uv](https://docs.astral.sh/uv/). The tests with game data need your own installation of StarTopia under `.local/game/app`.

## Build

```
uv run --no-project python -I tools/build.py --no-test
.local\bin\re-startopia-launcher.exe
```

`uv run --no-project python -I tools/build.py` without `--no-test` also runs the tests; the programs, the setup and the portable zip end up in `.local/bin`. Without game data the cases that need it are skipped. One test alone: `.local\bin\startopia_test.exe .local\game <part of its name>`.

On macOS `sh tools/build-mac.sh -t` makes a native build for development (clang and SDL2, with the launcher): [macos.md](macos.md). On Linux `sh tools/build-linux.sh -t` does the same: [linux.md](linux.md).

## Checks

`uv run --no-project python -I tools/check.py` checks format and lint of what you changed, `--full` also runs the tests under AddressSanitizer with a leak check. `uv run --no-project python -I tools/check_files.py` refuses game files, programs and decompiled code; GitHub runs it on every pull request, the pre-push hook on the commits you push.

## Screenshots of the README

```
uv run --no-project --with pillow python -I tools/shots.py
```

The pictures and their captions are listed in `docs/images/shots.txt`.

## Layout

| Folder | What is in it |
|---|---|
| `engine/` | file readers, renderer, game world, menus, window and sound |
| `app/` | `startopia.exe`, its command line and the autopilot |
| `launcher/` | `re-startopia-launcher.exe`: what re-startopia adds to the launcher of [anvil](https://github.com/maluramichael/anvil) |
| `setup/` | `re-startopia-setup.exe` and the portable zip |
| `tests/` | `startopia_test.exe`, some cases need the game data |
| `tools/` | build, checks, survey scripts |
| `docs/` | notes on the original game and on the engine |
