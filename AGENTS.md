# For coding agents

re-startopia is a new engine in C++ for StarTopia (2001). It reads the data files of the player's own copy and rebuilds the game: no code from the original programs, no original DLLs. Missions 1 to 8 are playable from the menu to the win picture, everything after that is missing (`progress/features.txt`). Setup and releases are on GitHub. People read [CONTRIBUTING.md](CONTRIBUTING.md); this file is the short version for you, plus what you would otherwise search for.

## Hard limits

- Everything checked in is public: no credentials, machine names, internal addresses or user paths. Private things go below `.local/` or into `CLAUDE.local.md`.
- Never check in game files, unpacked archives, programs, DLLs, memory images, Ghidra projects or transcribed game texts.
- Never add decompiler output, also not renamed or translated line by line. Your user may decompile their own copy and you may read the result to understand the behaviour. Then write down in words what it does and write new code from that, in the structure of this engine.
- Take over no code of others. Outside sources are read only, the knowledge goes in your own words. Name no other projects or people.
- Never download the game or ask for a download. Without game data, work with the tests that need none.
- Do not invent how the original behaves. Look in `docs/`, measure, or ask your user. What is not proven is marked `assumption:`, and documents keep proven and assumed apart.
- Do not claim a test, a mission or a screenshot you did not run. Say what is untested.
- Do not open issues or pull requests without your user having read them.

## Build and test

| What | How |
|---|---|
| Build and test on Windows | `pwsh -File tools/build.ps1` (`-NoTest` builds only). In a worktree the game data come from the main work tree |
| One test | `.local\bin\startopia_test.exe .local\game <part of the name>` |
| Build and test on the Mac | `sh tools/build-mac.sh -t [filter]`, [docs/macos.md](docs/macos.md) |
| Format, lint, ASan, leak check | `pwsh -File tools/check.ps1 [-Full] [-All] [-Fix]`, also runs in the pre-push hook |
| No game files or decompiled code | `uv run --no-project python -I tools/check_files.py` |
| XP imports | `uv run --no-project python -I tools/xp_check.py .local/bin/startopia.exe` (also `re-startopia-launcher.exe`) |

Requirements: [docs/building.md](docs/building.md). Game data lie below `.local/game/` of the main work tree. Tests that need them are skipped without them, so report the number of skipped cases.

## Where things are

| What | Where |
|---|---|
| The exe of the original, its data, the way through the code | [docs/exploration.md](docs/exploration.md) |
| Missions: what happens where | [docs/levels.md](docs/levels.md) |
| Way through each mission, traps, bugs of the original; sources | [docs/loesungsweg.md](docs/loesungsweg.md), [docs/quellen.md](docs/quellen.md) |
| Game mechanics: decks, races, buildings, trade, combat | [docs/mechanik.md](docs/mechanik.md) |
| Plan, epic and cards | [docs/plan.md](docs/plan.md) |
| The original as oracle, tick of the game logic | [docs/oracle.md](docs/oracle.md), `tools/oracle/`, `tools/oracle_compare.py` |
| Surveys | `tools/exe_survey.py`, `tools/data_survey.py`, `tools/function_stats.py` |
| Structure, formats, invariants | [docs/architecture.md](docs/architecture.md) |
| Setup, portable zip, release | [docs/installer.md](docs/installer.md), `tools/release.ps1`, text in `tools/release-notes.md` |
| Progress | keep `progress/features.txt`, `tools/progress.py --record` after a full test run |
| README gallery | `uv run --no-project --with pillow python -I tools/shots.py`, list in `docs/images/shots.txt` |
| Icon | `pwsh -File tools/make-icon.ps1` |

## Conventions the compiler does not tell you

- A new switch (`app/options.cpp`) or ini key gets its control in `launcher/startopia.cpp` in the same commit. Window, look and widgets of the launcher live in [anvil](https://github.com/maluramichael/anvil) and are changed there.
- Code, comments, commit messages and new documentation in English. Older documents in `docs/` are German, with real umlauts, until they are rewritten. No em-dashes.
- Python only as `uv run --no-project python -I`.
- Long search, analysis, build and parallel runs only in a Windows job with a hard limit: `uv run tools/limited.py <process GB> <total GB> <seconds> <command>`, in Python `from guard import limit`.
- End processes only by their own PID, never by a name pattern.
- `docs/progress.*`, the status block and the gallery in the README are generated, do not edit them.
- One topic per pull request. Fill in the template, with screenshots when something can be seen.
