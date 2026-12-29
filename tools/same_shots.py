"""Proves that a change moved no pixel: records the pictures of the tests into a folder and compares two such folders.

    uv run --no-project python -I tools/same_shots.py record <folder>          needs the built tests and the game data
    uv run --no-project python -I tools/same_shots.py compare <before> <after>

record runs the test program once per entry of FILTERS (a part of the case names). The folder must be empty or missing.
compare looks at every file by relative path and bytes: exit code 0 same, 1 different, 2 a folder is missing or empty.
"""
import argparse
import filecmp
import fnmatch
import os
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import guard
import machine
from machine import REPO

# Parts of case names. Every test file that leaves pictures has at least one case among them; cases that play a mission
# stay out, so "gallery" is spelled out (mission_8_counts_gallery_and_statues).
FILTERS = ["station_", "bar", "disco", "security_", "research_", "temple", "gallery_and_statue_are",
           "out_of_the_viewing_gallery", "art_is_bought", "statue_or_art", "combat_", "land_", "plants_", "roster_",
           "mission_panel", "display_", "front_end_", "credits_", "internal_menu_teleports", "options_language",
           "launcher_", "setup_installs", "tutorial_", "sandbox_rules", "war_the_switch"]
# Globs on the relative path: files that differ between two runs of the same build, each with the reason.
SKIP = [
    "game-*",                 # the running game with the performance display: frame rate and clock
    "performance-*",          # the same display over a test window
    "station-[0-9]*x*.bmp",   # a station that ran on the real clock: the port and the energy bar are mid-animation
]
SEED = "7"
LIMIT_S = 900  # per filter
EXE = REPO / ".local/bin" / ("startopia_test.exe" if machine.WINDOWS else "startopia_test")


def record(folder: Path, run=subprocess.run) -> int:
    folder = folder.resolve()
    if folder.exists() and any(folder.iterdir()):
        sys.exit(f"not empty: {folder}")
    folder.mkdir(parents=True, exist_ok=True)
    game = REPO / ".local/game"
    if not game.exists():
        game = machine.main_worktree() / ".local/game"
    env = {**os.environ, "STARTOPIA_SEED": SEED, "STARTOPIA_BACKGROUND": "1", "STARTOPIA_SHOTS": str(folder)}
    start, failed = time.monotonic(), []
    for name in FILTERS:
        print(f"== {name}", flush=True)
        try:
            code = run([str(EXE), str(game), name], cwd=EXE.parent, env=env, timeout=LIMIT_S,
                       stdin=subprocess.DEVNULL).returncode
        except subprocess.TimeoutExpired:
            code = f"stopped after {LIMIT_S} s"
        if code:
            failed.append(f"{name} ({code})")
    files = sum(path.is_file() for path in folder.rglob("*"))
    print(f"recorded {files} files in {time.monotonic() - start:.0f} s")
    if failed:
        print(f"failed: {', '.join(failed)}")
    return 1 if failed else 0


def listing(folder: Path) -> set[str]:
    return {path.relative_to(folder).as_posix() for path in folder.rglob("*") if path.is_file()}


def compare(before: Path, after: Path) -> int:
    old, new = listing(before), listing(after)
    for folder, files in ((before, old), (after, new)):
        if not files:
            print(f"missing or empty: {folder}")
            return 2
    every = sorted(old | new)
    names = [name for name in every if not any(fnmatch.fnmatch(name, glob) for glob in SKIP)]
    bad = 0
    for name in names:
        if name not in new:
            print(f"only before: {name}")
        elif name not in old:
            print(f"only after: {name}")
        elif not filecmp.cmp(before / name, after / name, shallow=False):
            print(f"differs: {name}")
        else:
            continue
        bad += 1
    skipped = f", skipped {len(every) - len(names)}" if len(every) > len(names) else ""
    if bad:
        print(f"different: {bad} of {len(names)} files{skipped}")
        return 1
    print(f"same: {len(names)} files{skipped}")
    return 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("record").add_argument("folder", type=Path)
    both = commands.add_parser("compare")
    both.add_argument("before", type=Path)
    both.add_argument("after", type=Path)
    o = parser.parse_args(argv)
    if o.command == "compare":
        return compare(o.before, o.after)
    if not EXE.is_file():
        sys.exit(f"not there: {EXE}, build first (tools/build.py --no-test)")
    if machine.WINDOWS:
        guard.limit(4, 16)  # the tests start the engine, a leak must not take the machine down
    return record(o.folder)


if __name__ == "__main__":
    sys.exit(main())
