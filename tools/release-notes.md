re-startopia is a new engine for StarTopia (Mucky Foot, 2001). No compiler needed, but you need your own installed copy of StarTopia.

## New since 0.1.1

- **A new launcher** in the shared design of the re-* projects: a game box with Play on it, pages for game, picture, controls, autopilot and a workshop for test switches, usable with mouse, keyboard or controller. With your game folder the box shows the game's own loading screen. Your `startopia.ini` keeps working.
- **Mission 5** is playable to the win screen: the laboratory, the analyser and the technology tree.
- **Entertainment deck:** keys 1 and 2 switch decks, with motel, shops, Love Nest, plaza and lift.
- **Named saved games** with the Save and Load screens of the original.
- The setup and the zip add `OFL.txt`, the licence of the launcher's fonts.

**Coming from 0.1.1:** install over the old version, your settings, profiles and won missions are kept. Saved games from 0.1.1 cannot be loaded.

## What is missing

This is an early state, not a finished game.

- Missions 6 to 10, tutorials 2 to 5 and multiplayer.
- There are no computer players and no combat. The sandbox has no bio deck, and of its research speeds only "Instant" has an effect.
- The entertainment deck has no bars, holosuite or larger hotels yet.
- Mission 4 lacks the Security Column.
- During a mission you hear speech, but no sound effects and no music.

What exists is listed in [docs/progress.md](https://github.com/maluramichael/re-startopia/blob/master/docs/progress.md).

## What you need

- Windows XP or newer. XP is checked statically (version and imports of the programs), this build has not been run on XP hardware.
- StarTopia installed on your PC. The English GOG release is the one tested. Other releases should work if they have the same `data` and `missions` folders, they are not tested.

## Install with the setup

1. Download `re-startopia-setup.exe` below and run it. Windows may show "Windows protected your PC" because the file is not signed: click "More info", then "Run anyway".
2. The setup looks for a GOG or Steam installation of StarTopia. If it does not find yours, click "Browse..." and choose the folder that holds `data`, `missions` and `text`.
3. Click "Install". The default is `%LOCALAPPDATA%\Programs\re-startopia`, for your user only, no admin rights. Your StarTopia installation is only read, never changed.
4. Start "RE Startopia" from the Start menu or the desktop shortcut and press **Play** in the launcher. The launcher skips the intro films by default, untick "Skip intro films" to watch them.

## Portable

Extract the portable zip to a folder you can write to (not into the StarTopia folder), start `re-startopia-launcher.exe` and press Play. The launcher finds a GOG or Steam installation by itself, otherwise choose your StarTopia folder.

## Good to know

- Settings (`startopia.ini`) and the log (`startopia.log`) are in the install folder, player profiles and saved games in `%APPDATA%\re-startopia`. Please attach `startopia.log` when you report a problem.
- Uninstall through "Installed apps" of Windows or the "Uninstall" button of the setup. Settings, profiles and saved games are kept.
