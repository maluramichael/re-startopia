re-startopia is a new engine for StarTopia (Mucky Foot, 2001). No compiler needed, but you need your own installed copy of StarTopia.

## New since 0.1.0

- **Missions 2, 3 and 4** are playable to the win screen: the hospital, the trading post and the prison. A won mission opens the next one for your profile.
- **Tutorial 1**, "Building and Beaming".
- **Sandbox** with the settings page of the original: difficulty, events and goals.
- **Saved games** per profile, also reachable with "Play Saved Game" in the main menu.
- **Station:** the management window with alien list, map, droids and overview, promotion, the recycler, a cargo hold for goods that spoil, a star dock and a factory, a brig with security scuzzers, beaming scuzzers, furniture and the dead, meteors and starquakes.
- **Menus:** Options in the pause menu, language, manual and credits with the opening scene.
- **Autopilot:** it now wins missions 1 to 4, and you can watch it or record it as a video (recording needs ffmpeg in PATH and Direct3D 9).
- The NOTICE file now names the sources of the Bink film decoder, the MultimediaWiki and FFmpeg.

**Coming from 0.1.0:** install over the old version, your settings and profiles are kept. Saved games from 0.1.0 cannot be loaded, and 0.1.0 did not record which missions you had won, so you start again at mission 1.

## What is missing

This is an early state, not a finished game.

- Missions 5 to 10, tutorials 2 to 5 and multiplayer.
- There are no computer players and no combat. The sandbox has no bio deck and no research.
- Mission 2 lacks the rooms on the entertainment deck, mission 4 the Security Column.
- Saved games have no names or slots: one per mission and profile.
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
