# For coding agents

re-startopia is an unofficial fan-made engine for StarTopia (2001), written from scratch in C++. It reads the data files of the player's own copy and runs the game mechanics with its own code: no code from the original programs, no original DLLs. All ten missions of the campaign are playable from the menu to the credits; what is missing is in `progress/features.txt`. Setup and releases are on GitHub. People read [CONTRIBUTING.md](CONTRIBUTING.md); this file is the short version for you, plus what you would otherwise search for.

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
| Build and test on Windows | `uv run --no-project python -I tools/build.py` (`--no-test` builds only). In a worktree the game data come from the main work tree |
| Tests affected by a change | `uv run --no-project python -I tools/test_select.py` (`--tier fast`, `--tier full`, `--mission <n>`, `--print`); `--jobs 4` runs four cases at once, each in a process of its own, and with `--tier full` also writes `test-results.json` for `tools/progress.py --record` |
| Cases a change can break, by what each case ran | `uv run --no-project python -I tools/affected.py` lists them with a reason each, `--run` builds and runs them (`--explain <case>`, `--full`; how it chooses: the head of [tools/affected.py](tools/affected.py)); the pre-push hook runs the cheapest 90 s of them |
| One test | `.local\bin\startopia_test.exe .local\game <part of the name>` |
| Build and test on the Mac | `sh tools/build-mac.sh -t [filter]`, [docs/macos.md](docs/macos.md) |
| Build and test on Linux | `sh tools/build-linux.sh -t [filter]`, [docs/linux.md](docs/linux.md) |
| Format, lint, ASan, leak check | `uv run --no-project python -I tools/check.py [--full] [--all] [--fix]`, also runs in the pre-push hook |
| No game files or decompiled code | `uv run --no-project python -I tools/check_files.py` |
| Prove that a pure move changed no picture | `tools/same_shots.py record <A>` before, `record <B>` after, `compare <A> <B>` |
| Tests of the tools | `uv run --no-project python -I tools/test_tools.py`, likewise every other `tools/test_*.py` (CI runs them all) |
| XP imports | `uv run --no-project python -I tools/xp_check.py .local/bin/startopia.exe` (also `re-startopia-launcher.exe`) |

Requirements: [docs/building.md](docs/building.md). Game data lie below `.local/game/` of the main work tree. Tests that need them are skipped without them, so report the number of skipped cases.

Use the test selector by default and report which tests you ran, with `--tier full` before a release or after changes to `engine/world/world.*`, `engine/world/peeps.cpp`, `engine/world/save.cpp` or the script interpreter.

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
| Structure, formats, invariants | [docs/architecture.md](docs/architecture.md), [docs/engine/](docs/engine/) |
| Setup, portable zip, release | [docs/installer.md](docs/installer.md), `tools/release.py`, text in `tools/release-notes.md` |
| Progress | keep `progress/features.txt`, `tools/progress.py --record` after a full test run |
| README gallery | `uv run --no-project --with pillow python -I tools/shots.py`, list in `docs/images/shots.txt` |
| Icon | `uv run --no-project --with pillow python -I tools/make_icon.py` |

## Code quality

Write simple, direct code that reads from top to bottom, and leave every place you work in a little cleaner than you found it. Read these two before larger work, they hold for all our game engines: [50 C++ mistakes and how to avoid them](https://github.com/maluramichael/anvil/blob/master/docs/cpp-rules.md) and [clean code](https://github.com/maluramichael/anvil/blob/master/docs/clean-code.md) (structure, managers, ECS, call chains, comments). What this file says about this project goes first.

- Search before you write: use or extend the helper that exists. The same logic or value in two places becomes one, when both change for the same reason.
- Do not let huge files and functions grow. Put new code into a file of its own and move out the part you work on, by topic.
- Every resource has one owner that frees it. No `new`, `delete` or `malloc`, a raw pointer never owns, every member has a value where it is declared.
- Game files, saves and network data are untrusted: check sizes, counts, offsets and nesting before you allocate, index or loop. Broken data throws an exception that names the file, it never crashes.
- No chains like `a->b()->c()->d()`: pass in what is needed. Name a class after what it does, not `Manager`, `Helper` or `Util`.
- A variable earns its line when it names something new, is used more than once or is expensive. No leftovers in the diff.
- A comment says only what the code cannot: a trap, a reason, the source of a fact, an oddity of the original. Never what the next line does. Comments get old, so read the code itself, and change or delete the comment together with the code.
- A clean-up changes no behaviour and gets its own commit. Anything larger or elsewhere: tell your user and suggest a pull request of its own.
- Changed a lot? Run the tests of the modules you changed and of those that use them, and compare with the state before. A test that passed before and fails now is yours to fix, not to adapt or skip.
- Everything others see is in English: code, names, comments, commits, branches, issues, pull requests, reviews, messages to other developers and their agents. What you talk about with your own user is up to you.

## Conventions the compiler does not tell you

- A new switch (`app/options.cpp`) or ini key gets its control in `launcher/startopia.cpp` in the same commit. Window, look and widgets of the launcher live in [anvil](https://github.com/maluramichael/anvil) and are changed there.
- Code, comments, commit messages and new documentation in English. Older documents in `docs/` are German, with real umlauts, until they are rewritten. No em-dashes.
- Python only as `uv run --no-project python -I`.
- Long search, analysis, build and parallel runs only in a Windows job with a hard limit: `uv run tools/limited.py <process GB> <total GB> <seconds> <command>`, in Python `from guard import limit`.
- End processes only by their own PID, never by a name pattern.
- `docs/progress.*`, the status block and the gallery in the README are generated, do not edit them.
- One topic per pull request. Clean-up of the code you touch belongs to it as its own commit, other clean-up does not ([Code quality](#code-quality)). Fill in the template, with screenshots when something can be seen.
