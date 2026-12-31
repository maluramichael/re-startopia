"""Run the tests affected by a change, or select a tier or a campaign mission."""

import argparse
import os
import re
import shlex
import subprocess
import sys
from fnmatch import fnmatchcase
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from machine import REPO, main_worktree

RULES = (
    (("engine/world/land*", "engine/world/bio_brush.h", "engine/world/biodeck*", "engine/world/plants*"),
     ("land_test.cpp", "plants_test.cpp")),
    (("engine/world/bar*",), ("bar_test.cpp",)),
    (("engine/world/disco*",), ("disco_test.cpp",)),
    (("engine/world/temple*",), ("temple_test.cpp",)),
    (("engine/world/security*",), ("security_test.cpp", "combat_test.cpp")),
    (("engine/world/war*",), ("war_test.cpp",)),
    (("engine/world/research*",), ("research_test.cpp",)),
    (("engine/world/roster*",), ("roster_test.cpp",)),
    (("engine/world/station*", "engine/world/hand*", "engine/world/panel*"),
     ("station_test.cpp", "camera_test.cpp", "gallery_test.cpp")),
    (("engine/formats/*",), ("formats_test.cpp", "tfa_test.cpp", "bink_test.cpp")),
    (("engine/menu/*",), ("front_end_test.cpp", "credits_test.cpp", "internal_menu_test.cpp", "language_test.cpp")),
    (("engine/gfx/*", "engine/platform/*"), ("gfx_test.cpp", "display_test.cpp")),
    (("launcher/*",), ("launcher_test.cpp",)),
    (("setup/*",), ("setup_test.cpp",)),
    (("app/station_*",), ("land_test.cpp", "combat_test.cpp", "tutorial_test.cpp", "roster_test.cpp")),
    (("tools/*",), ()),
)

# Cases over 30 seconds in the full macOS run.
SLOW = frozenset({
    "autopilot_wins_mission_4",
    "autopilot_wins_mission_10",
})

CASE = re.compile(r"^\s*RE_TEST(?:_DATA)?\s*\(\s*([a-zA-Z_]\w*)\s*\)", re.MULTILINE)


def changed_files() -> set[str]:
    queries = (
        ("diff", "--name-only", "--no-renames", "-z", "origin/master...HEAD"),
        ("diff", "--name-only", "--no-renames", "-z", "--cached"),
        ("diff", "--name-only", "--no-renames", "-z"),
        ("ls-files", "--others", "--exclude-standard", "-z"),
    )
    changed = set()
    for query in queries:
        paths = subprocess.check_output(["git", *query], cwd=REPO)
        changed.update(os.fsdecode(path) for path in paths.split(b"\0") if path)
    return changed


def map_changes(changed: set[str], tests: Path) -> tuple[set[str], bool, bool]:
    sources = set()
    fast = False
    tool_tests = False
    for path in changed:
        if fnmatchcase(path, "tests/*.cpp"):
            source = path.removeprefix("tests/")
            if (tests / source).is_file():
                sources.add(source)
                continue
        for globs, files in RULES:
            if any(fnmatchcase(path, glob) for glob in globs):
                sources.update(files)
                tool_tests |= not files
                break
        else:
            fast = True
    return sources, fast, tool_tests


def select_cases(cases: list[str], sources: set[str], fast: bool, mission: int | None) -> list[str]:
    if mission is not None:
        return [name for name in cases if f"mission_{mission}_" in name or name == f"autopilot_wins_mission_{mission}"]
    selected = set()
    for source in sources:
        selected.update(CASE.findall((REPO / "tests" / source).read_text(encoding="utf-8")))
    if fast:
        selected.update(set(cases) - SLOW)
    return [name for name in cases if name in selected]


def executable_path() -> Path:
    if sys.platform == "win32":
        return REPO / ".local/bin/startopia_test.exe"
    folder = "bin-mac" if sys.platform == "darwin" else "bin-linux"
    return REPO / ".local" / folder / "startopia_test"


def game_folder() -> Path:
    override = os.environ.get("STARTOPIA_GAME_DIR")
    if override:
        return Path(override).resolve()
    local = REPO / ".local/game"
    if local.is_dir():
        return local
    shared = main_worktree() / ".local/game"
    if shared.is_dir() or sys.platform == "win32":
        return shared
    return Path.home() / "Games/startopia"


def print_command(command: list[str]) -> None:
    print(subprocess.list2cmdline(command) if os.name == "nt" else shlex.join(command), flush=True)


def run_commands(commands: list[list[str]], print_only: bool) -> int:
    worst = 0
    for command in commands:
        print_command(command)
        if not print_only:
            code = subprocess.run(command, cwd=REPO, stdin=subprocess.DEVNULL).returncode
            worst = max(worst, code if code >= 0 else 128 - code)
    return worst


def default_selection(executable: Path, print_only: bool) -> tuple[set[str], bool]:
    # The CI tool-test loop also finds this script and runs it before building the test program.
    if not print_only and os.environ.get("GITHUB_ACTIONS") == "true" and not executable.is_file():
        return set(), False
    sources, fast, tool_tests = map_changes(changed_files(), REPO / "tests")
    if tool_tests:
        for script in sorted((REPO / "tools").glob("test_*.py")):
            if script.name != Path(__file__).name:
                print_command(["uv", "run", "--no-project", "python", "-I", script.relative_to(REPO).as_posix()])
    return sources, fast


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--tier", choices=("fast", "full"))
    mode.add_argument("--mission", type=int, choices=range(1, 11))
    parser.add_argument("--print", action="store_true", dest="print_only", help="print commands without running tests")
    args = parser.parse_args(argv)

    executable = executable_path()
    program = str(executable)
    if args.tier == "full":
        return run_commands([[program, str(game_folder())]], args.print_only)

    sources, fast = set(), args.tier == "fast"
    if args.tier is None and args.mission is None:
        sources, fast = default_selection(executable, args.print_only)
    if not (sources or fast or args.mission is not None):
        return 0
    cases = subprocess.check_output([program, "--list"], cwd=REPO, stdin=subprocess.DEVNULL, text=True)
    names = select_cases(cases.splitlines(), sources, fast, args.mission)
    if not names:
        print("No selected cases are available in this build.", file=sys.stderr)
        return 1 if fast or args.mission is not None else 0
    base = [program, str(game_folder())]
    return run_commands([base + [f"={name}"] for name in names], args.print_only)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
