re-startopia is a new engine for StarTopia (Mucky Foot, 2001). This is the first build for players: no compiler needed, but you need your own installed copy of StarTopia.

## What you can do

- Logos and introduction films (the launcher skips them by default, untick "Skip intro films" to watch), then choose a profile and play **mission 1** from the main menu to the win screen.
- Beam crates, place blueprints, draw a berth in any size and furnish it, hire salt hogs and trade.
- Any window size up to 4K and beyond, window, borderless or full screen, a wider 3D view on wide screens.
- Save and load in a mission (Esc), one saved game per mission.
- A launcher holds every setting: game folder, language, display, start switches.
- Watch the engine play mission 1 by itself: "Autopilot plays mission 1" on the Developer tab of the launcher.

## What is missing

This is an early state, not a finished game. Missions 2 to 10, the tutorials, the sandbox and multiplayer are not there. Saved games have no slots or names and cannot be continued from the main menu, there is no combat, and during a mission you hear speech but no sound effects and no music. What exists is listed in [docs/progress.md](https://github.com/maluramichael/re-startopia/blob/master/docs/progress.md).

## What you need

- Windows XP or newer. XP is checked statically (version and imports of the programs), this build has not been run on XP hardware.
- StarTopia installed on your PC. The English GOG release is the one tested. Other releases should work if they have the same `data` and `missions` folders, they are not tested.

## Install with the setup

1. Download `re-startopia-setup.exe` below and run it. Windows may show "Windows protected your PC" because the file is not signed: click "More info", then "Run anyway".
2. The setup looks for a GOG or Steam installation of StarTopia. If it does not find yours, click "Browse..." and choose the folder that holds `data`, `missions` and `text`.
3. Click "Install". The default is `%LOCALAPPDATA%\Programs\re-startopia`, for your user only, no admin rights. Your StarTopia installation is only read, never changed.
4. Start "RE Startopia" from the Start menu or the desktop shortcut and press **Play** in the launcher.

## Portable

Extract the portable zip to a folder you can write to (not into the StarTopia folder), start `re-startopia-launcher.exe` and press Play. The launcher finds a GOG or Steam installation by itself, otherwise choose your StarTopia folder.

## Good to know

- Settings (`startopia.ini`) and the log (`startopia.log`) are in the install folder, player profiles and saved games in `%APPDATA%\re-startopia`. Please attach `startopia.log` when you report a problem.
- Uninstall through "Installed apps" of Windows or the "Uninstall" button of the setup. Settings, profiles and saved games are kept.
