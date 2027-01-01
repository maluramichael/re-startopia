> [!WARNING]
> **Brand new and barely tested.** We are pushing hard to get this playable, so expect bugs, crashes and things that feel wrong.
>
> **How far can you play?** Probably all ten missions, the five tutorials and the sandbox. Most sound effects are missing, and there is no multiplayer yet.
>
> **Testers and helpers wanted.** Do you remember how StarTopia felt? Play a mission next to the original and tell us what is off: how fast the scuzzers build, what things cost, how the aliens behave, or the texts and speech in your language. You need your copy of the game, no code. [How to help with testing](https://github.com/maluramichael/re-startopia/blob/master/docs/testing.md), or come and say hi on [Discord](https://malura.de/go/discord?ref=re-startopia).

You can find all of the classics we are rebuilding on [games.devnetik.de](https://games.devnetik.de).

re-startopia is a new engine for StarTopia (Mucky Foot, 2001). No compiler needed, but you need your own installed copy of StarTopia.

## New since 0.2.0

- **The whole campaign:** missions 6 to 10 join 1 to 5, so all ten play from the first briefing to the credits.
- **All five tutorials** can be finished.
- **Opponents:** computer administrators build, hire, expand, make peace and fight you. Call your fighters, break through bulkheads and take segments. The sandbox has computer players and a war switch.
- **The bio deck:** shape the land, set water, humidity and temperature, grow and harvest plants. Visitors spend time there, and meteors can hit it.
- **More on the station:** the Rough, Cocktail and Beer Bar with drunk guests, two and three star hotels, the Viewing Gallery, the Star Temple of the Zedem, statues, art and plans of technology from the traders, the cargo hold, the Security Column, litter bins, and thieves in your shops.
- **Room windows:** switch a room off or demolish it, set what it charges, choose the food of the dine-o-mat.
- **Music and ambient sound** in the missions.
- **F10 menu:** change settings while playing. With "Teleporter for testers" it jumps to any mission or tutorial.

**Coming from 0.2.0:** install over the old version, your settings, profiles and won missions are kept. Saved games from 0.2.0 cannot be loaded.

## What is missing

The campaign is complete, the game is not.

- Multiplayer.
- Most sound effects. You hear speech, music, ambient sound, the panels and a few events, but not the aliens, the scuzzers or the weapons.
- On the entertainment deck: most kinds of shops.
- Auctions: you can offer goods, nobody bids yet.
- Particle effects, lights and the tech tree window of the laboratory.
- What you research in one mission is not remembered in the next.

What exists is listed in [docs/progress.md](https://github.com/maluramichael/re-startopia/blob/master/docs/progress.md). Tell us what differs from the original: [how to help with testing](https://github.com/maluramichael/re-startopia/blob/master/docs/testing.md).

## What you need

- 64 bit Windows 10 and 11 work. XP or newer; XP is checked statically (version and imports of the programs), this build has not been run on XP hardware.
- Linux x86_64 with glibc 2.28 or newer: download `re-startopia-linux-x86_64.tar.gz` below. [Linux instructions](https://github.com/maluramichael/re-startopia/blob/master/docs/linux.md).
- macOS: [build from source](https://github.com/maluramichael/re-startopia/blob/master/docs/macos.md).
- StarTopia installed on your PC. The English GOG release is the one tested. The setup and the launcher look for a Steam copy too, but nobody has tried one, and other releases are not tested either. They should work if they have the same `data` and `missions` folders.
- The log is `startopia.log` beside the program.
- A problem? [Open an issue](https://github.com/maluramichael/re-startopia/issues/new/choose) and attach the log.

## Install with the setup

1. Download `re-startopia-setup.exe` below and run it. Windows may show "Windows protected your PC" because the file is not signed: click "More info", then "Run anyway".
2. The setup looks for a GOG or Steam installation of StarTopia. If it does not find yours, click "Browse..." and choose the folder that holds `data`, `missions` and `text`.
3. Click "Install". The default is `%LOCALAPPDATA%\Programs\re-startopia`, for your user only, no admin rights. Your StarTopia installation is only read, never changed.
4. Start "RE Startopia" from the Start menu or the desktop shortcut and press **Play** in the launcher. The launcher skips the intro films by default, untick "Skip intro films" to watch them.

## Portable

Extract the portable zip to a folder you can write to (not into the StarTopia folder), start `re-startopia-launcher.exe` and press Play. The launcher finds a GOG or Steam installation by itself, otherwise choose your StarTopia folder. Profiles and saved games go into the folder `user` of the zip. If you have saved games from an earlier version, copy the content of `%APPDATA%\re-startopia` into `user`.

## Linux archive

Extract the archive into a writable folder and run `./re-startopia-launcher`. Choose your installed StarTopia folder or put it in `app` beside the programs, then press Play.

## Good to know

- Settings (`startopia.ini`) and the log (`startopia.log`) are in the install folder, player profiles and saved games in `%APPDATA%\re-startopia` (portable: in its folder `user`). Please attach `startopia.log` when you report a problem.
- Uninstall through "Installed apps" of Windows or the "Uninstall" button of the setup. Settings, profiles and saved games are kept.
