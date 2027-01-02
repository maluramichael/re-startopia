# macOS build (native, SDL2)

The engine builds natively on macOS with clang (checked on Apple Silicon), without Wine. It is there so that gameplay, missions and the automatic runs can be worked on without Windows. Windows (XP and later) stays the platform the game is made for.

## Build, test, run

```
brew install cmake sdl2
sh tools/build-mac.sh        # into .local/bin-mac
sh tools/build-mac.sh -t     # and runs startopia_test
sh tools/build-mac.sh -t mission_1    # only the cases with this in their name
.local/bin-mac/startopia -data ~/Games/startopia/app
```

The first configuration loads anvil (shared code, fixed tag in `CMakeLists.txt`) from GitHub. `ANVIL_DIR=<path>` takes a local checkout.

**Game data:** an installation in a folder named `app`, looked for in `STARTOPIA_GAME_DIR` (the folder that holds `app`), then `.local/game`, then `~/Games/startopia`. Without it the cases that need data are skipped. The original `startopia.exe` must lie in `app` too: the tests recognise an installation by it, it is never run.

**Pictures:** `STARTOPIA_SHOTS=<absolute folder>` with the test program writes them as BMP. `-shot picture.bmp` of the program draws one frame.

## Hidden runs

In background mode (`STARTOPIA_BACKGROUND=1`, `-background`, `-shot`, `-quit`, every test) nothing shows, takes the focus or makes a sound: SDL's audio is not started, and the only window is a hidden one that holds the OpenGL context. Without OpenGL (a login without a screen) and with `-renderer gdi` there is no window at all, the software renderer then draws every picture. Without `-res` such a picture is 1280x960; on Windows its size depends on the desktop.

`-autopilot -background` plays mission 1 from the menus to the win screen ([durchspielen.md](durchspielen.md)), the test case is `autopilot_wins_mission_1`. `mission_1_is_won` plays the simulation alone.

Measured on 2026-12-22 against Windows with the software renderer: the autopilot wins in round 3017 on both, with the same 64 lines of log and the same last picture, byte for byte.

## One implementation per platform

CMake picks the file, the rest of the code knows only the header.

| Part | Windows | macOS |
| --- | --- | --- |
| Window, mouse, keyboard (`platform/window.h`) | `window.cpp` (Win32, GDI) | `window_sdl.cpp` on `re::sdl::Window` of anvil |
| Sound (`platform/audio.h`, `audio.cpp`, a small mixer in `platform/mixer.h`) | one waveOut device, fed by a thread | `re::sdl::AudioOutput` |
| Folders, error message (`platform/files.h`) | `files_win32.cpp` | `files_posix.cpp` |
| Graphics card (`gfx/renderer.h`) | `d3d9_renderer.cpp` | `gl_renderer.cpp`, shaders in `gl_shader.h`: OpenGL 3.3 core with the parts of anvil (`re/gl`) |

`core/clock.h` is the clock of both. The launcher is built on both (`re-startopia-launcher`, on macOS with a window by SDL). Linux takes the macOS column of this table ([linux.md](linux.md)). Setup and the comparison with the original (`tools/oracle`) are Windows only.

## What differs

- Drawing is with OpenGL instead of Direct3D 9, in the pixels of the window too. Where OpenGL does not start, the log says why and the software renderer draws the 3D view at 640x480 design pixels and scales it up. `-renderer gl` ends with an error instead, `-renderer gdi` is the software renderer.
- Sizes are real pixels. On a Retina display the window is half as large in points.
- Full screen is always borderless, there is no change of the display mode.
- Page Up and Page Down also move the camera up and down, and right Option looks around: most Macs have no Insert, Delete or right Ctrl.
- Profiles and saved games lie in `~/Library/Application Support/re-startopia`, `startopia.ini` beside the program.
- clang runs with `-ffp-contract=off`. Without it, it fuses multiplications and additions and rounds differently from MSVC.

## Checks before a push

`.githooks/pre-push` runs `tools/check.sh` on macOS in place of `tools/check.py` (clang-format, clang-tidy over the changed `.cpp`, tests with AddressSanitizer without game data; `--fix` formats), then `tools/build-mac.sh -t`, and still enforces the rules for the history and the progress chart. The leak check, the XP imports and the comparison of Direct3D 9 with software run only on Windows: in its hook and in the CI on GitHub. clang-tidy is 19.1.0.1 here and 19.1.5 there, and a few checks that misfire on macOS are off (`TIDY_OFF` in the script).

Progress is recorded from full test runs on Windows (`.local/bin`), since the features count cases that exist only there.

## Known gaps

- No app bundle, no signature.
- Typing with the real keyboard, sound and the mouse capture were not tried by hand; the tests feed events to SDL's dummy driver.
