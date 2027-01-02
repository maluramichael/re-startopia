"""Run the tests affected by a change, or select a tier or a campaign mission.

--jobs N runs N cases at once, each in a process of its own, the longest first by the times of the last run
(.local/bin/test-times.json). With --tier full it writes .local/bin/test-results.json for tools/progress.py --record.
"""

import argparse
import collections
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import threading
import time
from dataclasses import dataclass, field
from fnmatch import fnmatchcase
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from machine import REPO, main_worktree

RULES = (
    (("engine/world/land*", "engine/world/bio_brush.h", "engine/world/biodeck*", "engine/world/plants*"),
     ("land_test.cpp", "plants_test.cpp")),
    (("engine/world/choice*", "engine/world/service.h"),
     ("choice_test.cpp", "plants_test.cpp", "world_test.cpp", "mission_test.cpp")),
    (("engine/world/bar*",), ("bar_test.cpp",)),
    (("engine/world/disco*",), ("disco_test.cpp",)),
    (("engine/world/temple*",), ("temple_test.cpp",)),
    (("engine/world/security*",), ("security_test.cpp", "combat_test.cpp")),
    (("engine/world/war*",), ("war_test.cpp",)),
    (("engine/world/research*",), ("research_test.cpp",)),
    (("engine/world/roster*",), ("roster_test.cpp",)),
    (("engine/world/station*", "engine/world/hand*", "engine/world/panel*",
      "engine/world/tech_tree*"),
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
PROGRESS = re.compile(r"^ +Fortschritt (.+): (-?\d+) von (-?\d+)$")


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


@dataclass
class Outcome:
    name: str
    seconds: float
    code: int
    output: str
    failures: int = 0
    skipped: bool = False
    progress: dict[str, list[int]] = field(default_factory=dict)


def read_outcome(name: str, seconds: float, code: int, output: str) -> Outcome:
    """What one case printed, in the words of the test frame (anvil src/test_main.cpp)."""
    outcome = Outcome(name, seconds, code, output)
    for line in output.splitlines():
        if line.startswith("FAIL"):
            outcome.failures += 1
        elif line.startswith(f"== {name} (") and "bersprungen" in line:
            outcome.skipped = True
        elif found := PROGRESS.match(line):
            outcome.progress[found[1]] = [int(found[2]), int(found[3])]
    # A crash or the frame's time limit ends the process without a FAIL line of the case itself.
    if code and not outcome.failures:
        outcome.failures = 1
    return outcome


def results_json(outcomes: list[Outcome]) -> dict:
    """test-results.json as the test program writes it after a run without a filter, outcomes in its order."""
    ran = [o for o in outcomes if not o.skipped]
    progress = {}
    for outcome in ran:  # a key reported twice keeps the later case's value, as in one process
        progress.update(outcome.progress)
    return {"failures": sum(o.failures for o in outcomes), "cases": {o.name: o.failures == 0 for o in ran},
            "skipped": [o.name for o in outcomes if o.skipped], "progress": dict(sorted(progress.items()))}


def longest_first(names: list[str], times: dict[str, float]) -> list[str]:
    """Cases without a time go first: they may be long, and the longest case sets the end of the run."""
    return sorted(names, key=lambda name: -times.get(name, float("inf")))


def worker_programs(program: Path, jobs: int) -> list[Path]:
    """A hard link of the test program per worker: the frame puts test-temp beside the program, and cases empty
    folders with fixed names in it."""
    programs = []
    for number in range(jobs):
        folder = program.parent / "test-workers" / str(number)
        folder.mkdir(parents=True, exist_ok=True)
        copy = folder / program.name
        copy.unlink(missing_ok=True)
        try:
            os.link(program, copy)
        except OSError:
            shutil.copy2(program, copy)
        programs.append(copy)
    return programs


def limit_this_process(jobs: int) -> None:
    """Windows: a job that ends every case still running when this script ends."""
    if sys.platform != "win32":
        return
    import guard
    # 4 GB a process as the test frame's own limit (anvil re/mem_limit.h), which -showcase-record gives the game too:
    # a lower one would fail cases here that pass in one process.
    guard.limit(4, 4 * jobs)
    import ctypes
    kernel = ctypes.windll.kernel32
    kernel.GetCurrentProcess.restype = ctypes.c_void_p
    # Below normal as tools/build.py: guard's idle priority starves the cases' own time limits on a busy machine.
    kernel.SetPriorityClass(ctypes.c_void_p(kernel.GetCurrentProcess()), 0x4000)


def run_case(command: list[str]) -> tuple[int, str]:
    """Exit code and output of one case. On Windows the case runs in a job of its own that ends with it: the frame's
    time limit ends only the test program, and the game it started would run on beside the next cases."""
    if sys.platform != "win32":
        done = subprocess.run(command, cwd=REPO, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, encoding="utf-8", errors="replace")
        return done.returncode, done.stdout
    import ctypes
    from ctypes import wintypes
    import guard
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.CreateJobObjectW.restype = kernel.OpenProcess.restype = wintypes.HANDLE
    kernel.SetInformationJobObject.argtypes = [wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, wintypes.DWORD]
    kernel.AssignProcessToJobObject.argtypes = [wintypes.HANDLE, wintypes.HANDLE]
    kernel.TerminateJobObject.argtypes = [wintypes.HANDLE, wintypes.UINT]
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    ntdll = ctypes.WinDLL("ntdll")
    ntdll.NtResumeProcess.argtypes = [wintypes.HANDLE]
    info = guard.Limits(flags=guard.KILL_ON_CLOSE)
    job = kernel.CreateJobObjectW(None, None)
    if not (job and kernel.SetInformationJobObject(job, 9, ctypes.byref(info), ctypes.sizeof(info))):
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        # Suspended until it is in the job, so that nothing it starts escapes.
        with subprocess.Popen(command, cwd=REPO, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, encoding="utf-8", errors="replace",
                              creationflags=0x4) as case:  # CREATE_SUSPENDED
            process = kernel.OpenProcess(0x0800 | 0x0100 | 0x0001, False, case.pid)  # suspend-resume, quota, terminate
            placed = bool(process) and kernel.AssignProcessToJobObject(job, process)
            error = ctypes.get_last_error()
            if placed:
                ntdll.NtResumeProcess(process)
            if process:
                kernel.CloseHandle(process)
            if not placed:
                case.kill()
                raise ctypes.WinError(error)
            output = []
            reader = threading.Thread(target=lambda: output.append(case.stdout.read()))
            reader.start()
            case.wait()
            # What the case left running, such as the game after the frame's time limit, also holds its output open.
            kernel.TerminateJobObject(job, 124)
            reader.join()
        return case.returncode, output[0]
    finally:
        kernel.CloseHandle(job)


def run_parallel(program: Path, game: Path, names: list[str], jobs: int, record: bool) -> int:
    """Every case in a process of its own, `jobs` at once. record: names are all cases, write test-results.json."""
    limit_this_process(jobs)
    times_file = program.parent / "test-times.json"
    times = json.loads(times_file.read_text(encoding="utf-8")) if times_file.is_file() else {}
    results_file = program.parent / "test-results.json"
    if record:
        results_file.unlink(missing_ok=True)  # no old result may be taken after a run that breaks off
    # The first worker takes the shortest cases first, so that a broken one shows up within seconds; the others take
    # the longest first, which sets the end of the run.
    waiting = collections.deque(longest_first(names, times))
    outcomes = {}
    lock = threading.Lock()
    begin = time.monotonic()

    def work(worker: Path, shortest: bool) -> None:
        while True:
            with lock:
                if not waiting:
                    return
                name = waiting.pop() if shortest else waiting.popleft()
            start = time.monotonic()
            code, output = run_case([str(worker), str(game), f"={name}"])
            outcome = read_outcome(name, time.monotonic() - start, code, output)
            with lock:
                outcomes[name] = outcome
                if outcome.failures:
                    print(outcome.output, end="")
                    print(f"FAILED {name} (exit {outcome.code}) after {time.monotonic() - begin:.0f} s", flush=True)
                else:
                    print(f"{'skip' if outcome.skipped else 'ok  '} {outcome.seconds:7.1f} s  {name}", flush=True)

    workers = [threading.Thread(target=work, args=(worker, number == 0), daemon=True)
               for number, worker in enumerate(worker_programs(program, jobs))]
    for worker in workers:
        worker.start()
    for worker in workers:
        worker.join()
    ordered = [outcomes[name] for name in names]
    times.update({o.name: round(o.seconds, 1) for o in ordered if not o.skipped})
    times_file.write_text(json.dumps(times, indent=1, sort_keys=True) + "\n", encoding="utf-8")
    summary = results_json(ordered)
    if record:
        results_file.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    failed = [o.name for o in ordered if o.failures]
    print(f"{len(ordered) - len(summary['skipped'])} cases ran, {len(summary['skipped'])} skipped, {len(failed)} "
          f"failed{': ' + ', '.join(failed) if failed else ''}; {time.monotonic() - begin:.0f} s with {jobs} workers, "
          f"{sum(o.seconds for o in ordered):.0f} s of cases")
    return 1 if failed else 0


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
    parser.add_argument("--jobs", type=int, default=1, metavar="N",
                        help="cases at once, each in a process of its own; with --tier full it writes test-results.json")
    args = parser.parse_args(argv)

    executable = executable_path()
    program = str(executable)
    parallel = args.jobs > 1 and not args.print_only
    if args.tier == "full" and not parallel:
        return run_commands([[program, str(game_folder())]], args.print_only)
    if args.tier == "full":
        cases = subprocess.check_output([program, "--list"], cwd=REPO, stdin=subprocess.DEVNULL, text=True)
        return run_parallel(executable, game_folder(), cases.splitlines(), args.jobs, record=True)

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
    if parallel:
        return run_parallel(executable, game_folder(), names, args.jobs, record=False)
    base = [program, str(game_folder())]
    return run_commands([base + [f"={name}"] for name in names], args.print_only)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
