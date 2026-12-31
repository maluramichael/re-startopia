"""Builds startopia.exe, launcher, setup and test (Release, Win32, v141_xp) to .local/bin, packs the portable zip and
runs the tests.

    uv run --no-project python -I tools/build.py [--no-test] [--game <folder>] [--version x.y.z]

Without --version the number of the CMake cache stays (or the one of CMakeLists.txt). Needs Visual Studio 2022 with
"MSVC v141 x86/x64 (14.16)" and "C++ Windows XP Support for VS 2017 (v141)". The game folder holds the installation in
app/; without --game it is .local/game, in a work tree the one of the main work tree. Without game data the cases that
need it are skipped. On macOS it hands over to tools/build-mac.sh.
"""
from __future__ import annotations

import argparse
import os
import re
import shutil
import sys
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_names
import machine
from machine import REPO, run

PROGRAMS = ("startopia.exe", "re-startopia-launcher.exe", "re-startopia-setup.exe", "startopia_test.exe")


def pack_portable(build: Path, bin_: Path, repo: Path = REPO) -> Path:
    """The programs of the setup as a zip to unpack, without registry and start menu."""
    cache = (build / "CMakeCache.txt").read_text(encoding="utf-8", errors="replace")
    number = re.search(r"^STARTOPIA_VERSION:\w+=(.*)$", cache, re.M)[1].strip()
    files = {
        "startopia.exe": bin_ / "startopia.exe",
        "re-startopia-launcher.exe": bin_ / "re-startopia-launcher.exe",
        "LICENSE.txt": repo / "LICENSE",
        "NOTICE.txt": repo / "NOTICE",
        "OFL.txt": build / "_deps/anvil-src/third_party/archivo/OFL.txt",  # of the fonts the launcher embeds
        "README.txt": repo / "setup/portable-readme.txt",
    }
    zip_file = bin_ / f"re-startopia-{number}-portable.zip"
    with zipfile.ZipFile(zip_file, "w", zipfile.ZIP_DEFLATED) as archive:
        for name, source in files.items():
            archive.write(source, f"re-startopia/{name}")
        archive.writestr("re-startopia/user/", "")  # saves stay beside the program (user_folder)
    return zip_file


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--no-test", action="store_true")
    p.add_argument("--game", type=Path, metavar="FOLDER")
    p.add_argument("--version", help="for launcher, setup and apps entry")
    o = p.parse_args(argv)
    if not machine.WINDOWS:
        if sys.platform != "darwin":
            sys.exit("tools/build.py builds on Windows and macOS only, Linux: sh tools/build-linux.sh (docs/linux.md)")
        if o.version:
            sys.exit("--version is for the Windows build only")
        if o.game:
            os.environ["STARTOPIA_GAME_DIR"] = str(o.game.resolve())
        run("sh", "tools/build-mac.sh", *([] if o.no_test else ["-t"]))
        return
    # The machine is in use: below normal priority, the compilers inherit it.
    import ctypes
    kernel = ctypes.windll.kernel32
    kernel.GetCurrentProcess.restype = ctypes.c_void_p
    kernel.SetPriorityClass(ctypes.c_void_p(kernel.GetCurrentProcess()), 0x4000)

    check_names.main()  # the same type name in two modules breaks the One Definition Rule without a word
    game = o.game.resolve() if o.game else REPO / ".local/game"
    if not o.game and not game.exists():
        game = machine.main_worktree() / ".local/game"
    build, bin_ = REPO / ".local/build", REPO / ".local/bin"
    with machine.build_slot():
        if o.version or not (build / "CMakeCache.txt").is_file():
            define = [f"-DSTARTOPIA_VERSION={o.version}"] if o.version else []
            run("cmake", "-S", REPO, "-B", build, "-G", "Visual Studio 17 2022", "-A", "Win32", "-T", "v141_xp", *define,
                failure="CMake configuration failed")
        run("cmake", "--build", build, "--config", "Release", "--", "/m:4", "/nologo", "/v:minimal",
            "/p:XPDeprecationWarning=false", failure="build failed")
    bin_.mkdir(parents=True, exist_ok=True)
    for program in PROGRAMS:
        shutil.copy2(build / "bin/Release" / program, bin_)
    print(f"built to {bin_}: {', '.join(PROGRAMS)}")
    print(f"portable: {pack_portable(build, bin_)}")
    if not o.no_test:
        os.environ["STARTOPIA_BACKGROUND"] = "1"
        run(bin_ / "startopia_test.exe", game, failure="startopia_test failed")


if __name__ == "__main__":
    main()
