# Linux

Engine and launcher build natively on Linux with clang and SDL2. Linux uses the same POSIX and SDL2 platform parts as macOS ([macos.md](macos.md)).

## Download and start

1. Download `re-startopia-linux-x86_64.tar.gz` from the [latest release](https://github.com/maluramichael/re-startopia/releases/latest) and unpack it to a folder you can write to.
2. Run `./re-startopia-launcher` and choose the installed StarTopia folder (the one containing `data`, `missions` and `text`). The launcher also finds it in `app` beside the programs.
3. Press Play, or start the engine directly with `./startopia -data /path/to/StarTopia`.

The archive needs a 64-bit x86 Linux system with glibc 2.28 or newer and an X11 or Wayland desktop. It includes SDL2 and uses the software renderer.

## Build from source

Requirements: cmake 3.20 or newer, clang or gcc with C++17 (CI and checks use clang, gcc only prints its warnings), git, SDL2 with development headers. For Ubuntu 24.04 the list of the CI:

```
sudo apt-get install -y cmake clang git libsdl2-dev libgl1-mesa-dev libfreetype-dev libfontconfig1-dev libpng-dev
```

On Arch Linux: `cmake clang make git sdl2-compat freetype2 fontconfig libpng mesa`.

```
CC=clang CXX=clang++ sh tools/build-linux.sh    # into .local/bin-linux
cp .local/bin-linux/startopia .local/bin-linux/re-startopia-launcher ~/Games/startopia/
~/Games/startopia/re-startopia-launcher         # the launcher, Play starts the game
```

The first configuration loads anvil (shared code, fixed tag in `CMakeLists.txt`) from GitHub. `ANVIL_DIR=<path>` takes a local checkout.

**Game data:** the folder of an installed StarTopia, the one that holds `data`, `missions` and `text`. Put it as `app` beside the two programs, or choose it in the launcher. Upper and lower case of the names do not matter.

## Launcher

The launcher of Windows and macOS with the same pages ([manual.md](manual.md#launcher)). Play writes `startopia.ini` beside the programs and starts `startopia` from the same folder. "Browse" opens the folder dialog of `zenity` or `kdialog`; without either, type the folder. On Linux the game draws in software, the renderer "Direct3D 9" is offered on Windows only.

Profiles and saved games lie in `~/.local/share/re-startopia` (`$XDG_DATA_HOME`). The manual opens with `xdg-open`.

## Tests

```
CC=clang CXX=clang++ sh tools/build-linux.sh -t              # builds and runs startopia_test
CC=clang CXX=clang++ sh tools/build-linux.sh -t launcher_    # only the cases with this in their name
```

The game folder of the tests is the one that holds `app`: `STARTOPIA_GAME_DIR`, then `.local/game`, then `~/Games/startopia`. The original `startopia.exe` must lie in `app`, the tests recognise an installation by it. Without game data the cases that need it are skipped. No test shows a window or makes a sound. The CI (`.github/workflows/platforms.yml`) builds everything with clang on Ubuntu 24.04 and runs the launcher tests without game data.

Tried on 2026-12-29: the launcher tests with game data on Ubuntu 24.04 (WSL) and on Arch Linux (container, clang 23, sdl2-compat over SDL3). In the Arch container, on a virtual X screen with software OpenGL, the launcher found the data beside it and a click on Play started the game in the main menu with the chosen resolution. gcc 16 on Arch builds too, with warnings, and the launcher tests pass.

On real hardware, the same day: an Arch Linux PC (AMD Ryzen 5 5600G with its Radeon graphics, 3840x2160 screen, clang 23, sdl2-compat over SDL3). The build and the launcher tests with game data pass, the launcher finds `app` beside it and Play starts the game. Everything ran hidden on SDL's offscreen driver, without a window or a sound.

Frame rate of a running mission, as the game logs it, at the start of the mission:

| Mission | 1920x1080 | 3840x2160 |
|---|---|---|
| 1 | 19 per second | 12 per second |
| 7 | 20 per second | 12 per second |

Nearly all of the time is drawing in software (about 50 ms and 80 ms a picture), the graphics card does nothing yet. Putting the picture on a real screen is not in these numbers.

Not tried: a window or fullscreen on a real desktop, Wayland, sound output, keyboard and mouse in a mission, the folder dialog, the test cases outside the launcher on this PC.

## Build the release archive

With Docker running, use `uv run --no-project python -I tools/linux_package.py build` and then `uv run --no-project python -I tools/linux_package.py try --image ubuntu:24.04`. The archive is in `.local/bin`. Pass `--data /path/to/StarTopia` to the second command to exercise the installed game and capture a frame.
