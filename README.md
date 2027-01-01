<div align="center">

<img src="docs/images/banner.jpg" alt="StarTopia, unofficial fan-made engine written in C++. The crew of a space station" width="100%">

# re-startopia

<!-- links:start -->
[![Support me on Ko-fi](https://malura.de/assets/badge/kofi.svg)](https://malura.de/go/kofi?ref=re-startopia) [![Check out my page](https://malura.de/assets/badge/malura.svg)](https://malura.de/go/site?ref=re-startopia) [![Join the Discord](https://malura.de/assets/badge/discord.svg)](https://malura.de/go/discord?ref=re-startopia)
<!-- links:end -->
[![License: Apache-2.0](https://img.shields.io/badge/license-Apache--2.0-blue.svg)](LICENSE)

**An unofficial fan-made engine for StarTopia (2001), open source and written from scratch in C++.**

Built by fans of the game, with no connection to the original developers or publishers.

You run a run-down space station: build the rooms, hire the aliens, keep them happy, throw out the neighbours.<br>
Bring your own copy of the game, the engine does the rest.

**[Download](https://github.com/maluramichael/re-startopia/releases/latest)** · [Manual](docs/manual.md) · [Help test](docs/testing.md) · [Build it](docs/building.md) · [Progress](docs/progress.md) · [Roadmap](https://github.com/maluramichael/re-games) · [All our games](https://games.devnetik.de)

</div>

> [!NOTE]
> **This is an unofficial fan project.** It is not affiliated with or endorsed by the original developers or publishers. All game names and trademarks belong to their owners.
>
> The engine is new C++ code, written from scratch. This repository contains no game files: the engine reads your own copy of the game.

> [!WARNING]
> **Brand new and barely tested.** We are pushing hard to get this playable, so expect bugs, crashes and things that feel wrong.
>
> **How far can you play?** Probably all ten missions, the five tutorials and the sandbox. Most sound effects are missing, and there is no multiplayer yet.
>
> **Testers and helpers wanted.** Do you remember how StarTopia felt? Play a mission next to the original and tell us what is off: how fast the scuzzers build, what things cost, how the aliens behave, or the texts and speech in your language. You need your copy of the game, no code. [How to help with testing](docs/testing.md), or come and say hi on [Discord](https://malura.de/go/discord?ref=re-startopia).

## What you get

- **All ten missions**, from the miners' rest stop to the battle for the whole station, plus the five tutorials and the sandbox.
- **The station**: build rooms of any size, trade, produce, research, shape the bio deck, run a prison and a hospital.
- **Opponents**: computer administrators who build, expand, make peace and fight you for segments.
- **Modern screens**: any resolution, widescreen, windowed, borderless or full screen, scaled interface.
- **Saves**: named saved games and player profiles.
- **A launcher** with a control for every setting. No admin rights needed.

## Status

<!-- status:start -->
**156 of 172 known features tested.** As of 2 Jan 2027, details in [docs/progress.md](docs/progress.md).

<p align="center">
<picture>
<source media="(prefers-color-scheme: dark)" srcset="docs/progress-dark.svg">
<img src="docs/progress.svg" alt="156 of 172 known features tested" width="100%">
</picture>
</p>
<!-- status:end -->

Take these numbers with a grain of salt. "Known" is our own list of what the game can do, and we have surely missed things. "Tested" means an automated test passes, not that it feels like the original. Found something that is not on the list? Tell us.

Still missing: auction bids, particle effects and lights, and most shops of the entertainment deck.

## Your ideas wanted

This is our own engine, so we can build whatever we want. Tell us what you would love to see, on [Discord](https://malura.de/go/discord?ref=re-startopia) or as an [issue](https://github.com/maluramichael/re-startopia/issues/new/choose). No idea is too weird.

The goal: as close to the original as we can get, with cool extras you can switch on if you like, and everything open to extend. What we are aiming for:

- **Mods**: change and extend the game without touching the engine.
- **Modern systems**: today's screens, controls and hardware.
- **Quality of life**: the small things you always missed back then.
- **Runs everywhere**: from Windows XP up to current Windows, plus Linux and macOS.

## Screenshots

<!-- gallery:start -->
<table>
<tr>
<td width="50%"><img src="docs/images/station.jpg" alt="A running station"><br>A running station</td>
<td width="50%"><img src="docs/images/sick-bay.jpg" alt="A patient in the sick bay"><br>A patient in the sick bay</td>
</tr>
<tr>
<td width="50%"><img src="docs/images/hire.jpg" alt="Hire the aliens who arrive"><br>Hire the aliens who arrive</td>
<td width="50%"><img src="docs/images/berth.jpg" alt="Draw a berth, then furnish it"><br>Draw a berth, then furnish it</td>
</tr>
<tr>
<td width="50%"><img src="docs/images/temple.jpg" alt="The Zedem temple of mission 8"><br>The Zedem temple of mission 8</td>
<td width="50%"><img src="docs/images/outside.jpg" alt="The station from outside"><br>The station from outside</td>
</tr>
</table>
<!-- gallery:end -->

The pictures are from the engine itself and show data of the original game.

## What you need

- **Windows.** 64 bit Windows 10 and 11 work. It is made for XP and later; XP is only checked statically, it has not been run on XP hardware.
- **Linux and macOS:** no download yet, you build it yourself: [Linux](docs/linux.md), [macOS](docs/macos.md).
- **Your own copy of StarTopia**, installed. The English GOG release is the one tested. The setup and the launcher look for a Steam copy too, but nobody has tried one, and other releases are not tested either. A film, a language or a sound your copy lacks is left out and named in the log; a file the game cannot do without gives a message with its name.
- **The log** is `startopia.log` beside the program.
- **A problem?** [Open an issue](https://github.com/maluramichael/re-startopia/issues/new/choose) and attach the log.

## Get started

1. Download `re-startopia-setup.exe` or the portable zip from the [latest release](https://github.com/maluramichael/re-startopia/releases/latest).
2. Point it to your game: an installed copy (it looks for a GOG or Steam one by itself).
3. Start the launcher and press Play.

Windows SmartScreen may warn about the unsigned file: "More info", then "Run anyway". Everything else is in the [manual](docs/manual.md).

## Documentation

The full documentation map is in the [documentation index](docs/README.md).

| Document | What is in it |
|---|---|
| [Manual](docs/manual.md) | setup, launcher, controls, command line |
| [Building](docs/building.md) | tools, tests, checks, folders |
| [Testing](docs/testing.md) | how to help: missions, videos of the original, what to look at |
| [Architecture](docs/architecture.md), [Autopilot](docs/durchspielen.md) | how the engine is built (partly German) |
| [Installer](docs/installer.md), [macOS](docs/macos.md), [Linux](docs/linux.md) | setup and release, building on a Mac and on Linux |
| [Missions](docs/levels.md), [Mechanics](docs/mechanik.md), [Solutions](docs/loesungsweg.md) | notes on the original game (partly German) |

## Contributors

Playing a mission and writing down what is off counts as much as code. Everyone who helps gets a place here.

AI tools are welcome, for code, texts and research. The same rules hold as without them: you have run it, you can explain it, and the code is written for this engine, not pasted from a decompiler. How to send a change: [CONTRIBUTING.md](CONTRIBUTING.md).

<!-- contributors: one <td> per person, GitHub login and what they did (code, testing, translation, research). Ask first. -->
<table>
<tr>
<td align="center"><a href="https://github.com/maluramichael"><img src="https://github.com/maluramichael.png?size=96" width="72" height="72" alt="maluramichael"><br><sub><b>maluramichael</b></sub></a><br><sub>code</sub></td>
<td align="center"><a href="docs/testing.md"><b>You?</b></a><br><sub>testing, code,<br>translation</sub></td>
</tr>
</table>

- [StartopiaPlus](https://github.com/dbrown1986/StartopiaPlus) by dbrown1986: its notes helped us find and fix a few bugs

## More games

StarTopia is one of the classics we write fan engines for. You can find all of them on [games.devnetik.de](https://games.devnetik.de). The [roadmap](https://github.com/maluramichael/re-games) shows what works in which game and what is planned.

## Legal

This repository contains no code from the original programs and no game files; the banner and the screenshots show artwork of the original game. StarTopia and its trademarks belong to their respective rights holders. This project is not affiliated with or endorsed by them.

Licensed under Apache-2.0, see [LICENSE](LICENSE) and [NOTICE](NOTICE). Built on [anvil](https://github.com/maluramichael/anvil).
