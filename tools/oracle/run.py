"""Oracle run: lets the original play invisibly and silently and takes pictures out of the game (docs/oracle.md).

    uv run --no-project python -I tools/oracle/run.py <scenario> [--out <folder>] [--seconds 120] [--size 640x480] [--keep]

Windows only. Needs the game data in .local/game/app and dgVoodoo 2 (DDraw.dll, D3DImm.dll from MS/x86) in
.local/oracle/wrapper, both in the main work tree. The game is played in a copy under .local/oracle/game, set back to
the state of the installation before every run (--keep leaves profiles and saves).
Exit code of the runner: 0 good, 1 violation, 2 setup, 3 first picture wrong (do not use the pictures), 4 a step failed.
"""
from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
from datetime import datetime
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import machine

WRAPPER = ("DDraw.dll", "D3DImm.dll")


def outdated(sources: list[Path], built: list[Path]) -> bool:
    """A program is missing, or a source is newer than the oldest of them."""
    if not all(file.is_file() for file in built):
        return True
    oldest = min(file.stat().st_mtime for file in built)
    return any(source.stat().st_mtime > oldest for source in sources)


def compile_oracle(out: Path) -> None:
    """Runner and hook, x86 because the game is 32 bit."""
    vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    vs = subprocess.run([vswhere, "-latest", "-products", "*", "-property", "installationPath"], capture_output=True,
                        encoding="utf-8").stdout.strip()
    out.mkdir(parents=True, exist_ok=True)
    cl = "cl /nologo /W4 /WX /O2 /MT /EHsc /utf-8"
    script = out / "build.cmd"
    script.write_text(f"""@echo off
call "{vs}\\VC\\Auxiliary\\Build\\vcvars32.bat" >NUL || exit /b 1
cd /d "{out}" || exit /b 1
{cl} /LD "{HERE / 'hook.cpp'}" /Fe:hook.dll /link user32.lib gdi32.lib dxguid.lib || exit /b 1
{cl} "{HERE / 'runner.cpp'}" /Fe:runner.exe /link user32.lib gdi32.lib ole32.lib || exit /b 1
""", encoding="oem")
    if subprocess.run(["cmd", "/c", str(script)]).returncode:
        sys.exit("build of the oracle failed")


def main(argv: list[str] | None = None) -> int:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("scenario", type=Path)
    p.add_argument("--out", type=Path)
    p.add_argument("--seconds", type=int, default=120)
    p.add_argument("--size", default="640x480")
    p.add_argument("--keep", action="store_true")
    o = p.parse_args(argv)
    if not machine.WINDOWS:
        sys.exit("the oracle runs the original game and needs Windows")
    main_tree = machine.main_worktree()
    source = main_tree / ".local/game/app"
    work = main_tree / ".local/oracle"
    game, bin_ = work / "game", work / "bin"
    if not (source / "startopia.exe").is_file():
        sys.exit(f"no installation under {source}")
    for name in WRAPPER:
        if not (work / "wrapper" / name).is_file():
            sys.exit(f"{name} is missing in {work / 'wrapper'} (docs/oracle.md)")
    scenario = o.scenario.resolve()
    if not scenario.is_file():
        sys.exit(f"no scenario {scenario}")

    if outdated([*HERE.glob("*.cpp"), *HERE.glob("*.h")], [bin_ / "runner.exe", bin_ / "hook.dll"]):
        compile_oracle(bin_)

    # Every run starts from the same state. /MIR deletes in the target: it is our own copy under .local/oracle.
    if not o.keep or not (game / "startopia.exe").is_file():
        code = subprocess.run(["robocopy", str(source), str(game), "/MIR", "/NJH", "/NJS", "/NDL", "/NFL", "/NP"],
                              stdout=subprocess.DEVNULL).returncode
        if code >= 8:
            sys.exit(f"copy of the game failed ({code})")
    for name in WRAPPER:
        shutil.copy2(work / "wrapper" / name, game)
    shutil.copy2(HERE / "dgVoodoo.conf", game)
    # Under another name, without admin rights: Windows knows startopia.exe and asks for elevation otherwise.
    shutil.copy2(game / "startopia.exe", game / "st-oracle.exe")
    shutil.copy2(HERE / "game.manifest", game / "st-oracle.exe.manifest")

    out = (o.out or work / "runs" / f"{datetime.now():%m%d-%H%M%S}-{scenario.stem}").resolve()
    out.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, ORACLE_SIZE=o.size, ORACLE_FIRST=str(game / "data/Screens/loading screen.tga"))
    command = [str(bin_ / "runner.exe"), str(game), str(scenario), str(out), str(o.seconds)]
    with (out / "runner.log").open("wb") as log, subprocess.Popen(command, env=env, stdout=subprocess.PIPE) as runner:
        for line in runner.stdout:
            sys.stdout.buffer.write(line)
            sys.stdout.flush()
            log.write(line)
    print(f"output: {out} (exit code {runner.returncode})")
    return runner.returncode


if __name__ == "__main__":
    sys.exit(main())
