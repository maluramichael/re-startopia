# Manual

re-startopia is an unofficial fan-made engine for StarTopia. It brings no game files, you play with your own copy of the game.

## Install

You need your own installed copy of StarTopia and Windows XP or newer. No compiler needed. On Linux there is no download yet, you build it yourself: [linux.md](linux.md).

1. Download `re-startopia-setup.exe` from the [latest release](https://github.com/maluramichael/re-startopia/releases/latest) and run it. Windows may warn about the unsigned file: "More info", then "Run anyway".
2. The setup looks for a GOG or Steam installation of the game. Otherwise choose the folder that holds `data`, `missions` and `text` with "Browse...".
3. Click "Install". It installs for your user only, without admin rights, and only reads your copy of the game.
4. Start "RE Startopia" from the Start menu and press **Play**.

Uninstall through "Installed apps" of Windows. Settings, profiles and saved games stay. Instead of the setup you can unpack the portable zip from the same page into a folder you can write to, not into the StarTopia folder, and start `re-startopia-launcher.exe`. Details of the setup (German): [installer.md](installer.md).

## Launcher

![The launcher with the title picture and Play](images/launcher.png)

`re-startopia-launcher.exe` has a control for every setting and start switch of the engine, on the pages Game, Picture, Sound, Controls, Autopilot and Workshop (the switches for one start). It finds a GOG or Steam copy of the game, otherwise choose the game folder. **Play** writes `startopia.ini` next to the programs and starts the game. Without the launcher: `startopia.exe -data "C:\path\to\StarTopia"`.

Intro films are skipped by default, both from the launcher and when starting the game directly. Turn off **Skip intro films** in the launcher or F10 menu, or set `skip_intro=0` in `startopia.ini`, to play them.

**Sound** has four volumes from 0 to 100 in steps of 5: Master, Music (with the intro films), Effects and Voices. Master counts for all of them, and 100 sounds as the game does without them. The keys in `startopia.ini` are `master_volume`, `music_volume`, `sfx_volume` and `voice_volume`.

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
| F10 | settings menu, see below; another F key can be chosen there or in the launcher |
| Alt+Enter | window or full screen |
| Ctrl+F11 | frame rate in a corner: small, detailed, off; also in the settings menu and the launcher |

## Settings menu and teleporter

F10 opens a small menu in the main menu and in a level, which stands still meanwhile. It holds the settings of the launcher (tabs Picture, Sound, Controls, Game); a volume is heard as soon as it changes. Arrows, Enter or the mouse change a value, Page Up and Page Down the tab, Esc or F10 closes it. The original has no such menu.

With "Teleporter for testers" on (launcher, page Game) there is one more tab, Teleporter: choose any mission, tutorial or the sandbox of your copy and "Go there". "At the start" either starts it as a new game does, or with every room known and the energy store full. A mission reached this way does not count for the campaign and writes no saved game by itself.

## Command line

| Switch | Effect |
| --- | --- |
| `-autopilot` | plays mission 1 by itself, with `-station` another mission of the campaign; with `-background` hidden and silent in about half a minute, exit code 0 on a win |
| `-showcase` | the autopilot to watch: a caption with its step, `+` and `-` change the speed, Esc ends it, ten seconds after the win the window closes |
| `-showcase-window 0,0,960,570`, `-showcase-speed max`, `-showcase-sound`, `-showcase-hold` | its place on the screen, its speed (1 to 128 or `max`), sound (at 1x), keep the window open |
| `-showcase-record run.mp4` | film the run unseen: 1920x1080 with sound, needs `ffmpeg` in PATH and a graphics card |
| `-showcase-nomusic` | no music in menus, missions and credits, and no films; effects and speech stay |
| `-mode window\|borderless\|fullscreen`, `-res 2560x1440` | window |
| `-uiscale 2`, `-integer 0`, `-borders black` | interface scale, fractional scale, borders of the loading screen |
| `-language German` | another language of your installation, as under Options |
| `-renderer gdi` | software renderer; `d3d9` (Windows) and `gl` (macOS, Linux) insist on the graphics card, `auto` takes it where it works |
| `-station 1`, `-outside`, `-pause` | start in the station of a mission (folder number: 1, 2, 3, 11, 12, 5, 6, 7, 8, 9), see it from outside, start paused |
| `-credits 0` | start with the credits, from this second on |
| `-shot picture.bmp` | draw one frame without showing a window (with `-autopilot` the last one) |

A texture path as argument shows that texture instead of the menus. How the autopilot works: [durchspielen.md](durchspielen.md) (German).

