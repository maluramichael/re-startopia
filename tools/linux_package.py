"""The Linux download: builds re-<game>-linux-<machine>.tar.gz and starts it on another distribution. Needs Docker.

    uv run --no-project python -I tools/linux_package.py build [--version 0.3.0]
    uv run --no-project python -I tools/linux_package.py try [--image debian:12] [--data <game folder>]

build compiles in the container of tools/linux/Dockerfile (old glibc, SDL2 built in), runs the test program of the block
there without game data and packs the programs and the further files to .local/bin. Without --version the version is
the one of project() in CMakeLists.txt. try unpacks the archive in a fresh container of another distribution and starts
launcher and game on SDL’s offscreen driver: without game data the game has to get as far as naming what is missing, with
--data it draws a picture of the game. Pictures and logs end up in .local/linux-try. The same steps run in the job
"linux" of .github/workflows/build.yml.

Template: re-playbook/templates/tools/linux_package.py, with tools/linux/Dockerfile, tools/linux/README.txt and
test_linux_package.py (handbook 13).
"""
from __future__ import annotations

import argparse
import gzip
import hashlib
import io
import os
import platform
import re
import shlex
import shutil
import sys
import tarfile
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import machine
from machine import REPO, run

# Project
PROJECT = "re-startopia"
PROGRAMS = {"bin/startopia": "startopia", "bin/re-startopia-launcher": "re-startopia-launcher"}
FILES = ("LICENSE", "NOTICE", "tools/linux/README.txt")
FONT_LICENSE = "_deps/anvil-src/third_party/archivo/OFL.txt"
VERSION_OPTION = "STARTOPIA_VERSION"
CMAKE_OPTIONS = ()
NEWEST_GLIBC = (2, 28)
TEST_PROGRAM = ("bin/startopia_test", "/nonexistent", "launcher_")
BACKGROUND_ENV = "STARTOPIA_BACKGROUND"
LAUNCHER = ("re-startopia-launcher", "-background", "-shot", "/try/launcher.png", "-quit")
GAME = ("startopia", "-background", "-data", "/game", "-shot", "/try/game.bmp")
DATA_ARGS = ()
LOG = "startopia.log"
READY = "start: pictures"
DATA_READY = "renderer software"
MISSING = "backdrop texture.tga.ddt"
MISSING_EXIT = 1

IMAGE = f"{PROJECT}-linux-build"
BUILD = ".local/build-linux-package"
STAGE = REPO / ".local/linux-package"
TRY = REPO / ".local/linux-try"
MACHINE = {"arm64": "aarch64", "aarch64": "aarch64"}.get(platform.machine(), "x86_64")  # Docker builds for its host
SDL_LICENSE = "SDL2-LICENSE.txt"  # copied out of the build container, SDL2 is built into the programs


def archive_path() -> Path:
    return REPO / f".local/bin/{PROJECT}-linux-{MACHINE}.tar.gz"


def project_version(cmake_lists: str) -> str:
    found = re.search(r"\bproject\s*\([^)]*?\bVERSION\s+([0-9][0-9.]*)", cmake_lists)
    if not found:
        sys.exit("no version in project() of CMakeLists.txt, give --version")
    return found[1]


def build_steps() -> str:
    options = [*CMAKE_OPTIONS]
    version = f' -D{VERSION_OPTION}="$VERSION"' if VERSION_OPTION else ""
    lines = [
        "set -eu",
        f"cmake -S . -B {BUILD} -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/opt/sdl2{version} {shlex.join(options)} \\",
        '  -DCMAKE_EXE_LINKER_FLAGS="-static-libstdc++ -static-libgcc -Wl,--as-needed"',
        f'cmake --build {BUILD} --parallel 4',
    ]
    if TEST_PROGRAM:
        program, *arguments = TEST_PROGRAM
        lines.append(f"{BACKGROUND_ENV}=1 SDL_AUDIODRIVER=dummy LIBGL_ALWAYS_SOFTWARE=1 "
                     f"timeout 90 xvfb-run -a {shlex.join([f'{BUILD}/{program}', *arguments])}")
    stage = STAGE.relative_to(REPO).as_posix()
    for path, name in PROGRAMS.items():
        lines.append(f"strip -o {shlex.quote(f'{stage}/{name}')} {shlex.quote(f'{BUILD}/{path}')}")
        lines.append(f"objdump -p {shlex.quote(f'{BUILD}/{path}')} > {shlex.quote(f'{stage}/{name}.needs')}")
    lines.append(f"cp /opt/sdl2/LICENSE.txt {stage}/{SDL_LICENSE}")
    lines.append(f"cp {BUILD}/{FONT_LICENSE} {stage}/OFL.txt")
    return "\n".join(lines) + "\n"


def try_steps() -> str:
    programs = shlex.join(PROGRAMS.values())
    launcher = ""
    if LAUNCHER:
        launcher = f"""status=0
timeout 60 {shlex.join([f"{PROJECT}/{LAUNCHER[0]}", *LAUNCHER[1:]])} || status=$?
echo "$status" > launcher.exit
"""
    game = shlex.join([f"{PROJECT}/{GAME[0]}", *GAME[1:]])
    return f"""set -eu
. /etc/os-release && echo "$PRETTY_NAME, $(ldd --version | head -n 1)"
cd /try && tar xzf /archive.tar.gz
for program in {programs}; do
  ldd "{PROJECT}/$program" > "$program.ldd"
  cat "$program.ldd"
  if grep -F 'not found' "$program.ldd"; then exit 1; fi
done
export SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy {BACKGROUND_ENV}=1
export STARTOPIA_LOG="/try/{PROJECT}/{LOG}"
{launcher}status=0
timeout 90 {game} "$@" || status=$?
echo "$status" > game.exit
chown -R "$OWNER" /try
"""


def owner() -> str:
    return "0:0" if machine.WINDOWS else f"{os.getuid()}:{os.getgid()}"


def clean_folder(folder: Path) -> None:
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)


def needs(dump: str) -> tuple[list[str], tuple[int, ...]]:
    """Libraries and the newest glibc that a program asks for, from "objdump -p"."""
    words = dump.split()
    libraries = [after for word, after in zip(words, words[1:]) if word == "NEEDED"]
    versions = [tuple(map(int, word[6:].split("."))) for word in words
                if word.startswith("GLIBC_") and word[6:].replace(".", "").isdigit()]
    return libraries, max(versions, default=(0,))


def pack(stage: Path, repo: Path, archive: Path) -> None:
    """The archive: the programs and their licences from stage, FILES from repo, all in one folder PROJECT.
    The same input gives the same bytes."""
    sources = {name: stage / name for name in (*PROGRAMS.values(), SDL_LICENSE, "OFL.txt")}
    sources |= {Path(file).name: repo / file for file in FILES}
    missing = [str(path) for path in sources.values() if not path.is_file()]
    if missing:
        sys.exit("missing for the archive: " + ", ".join(missing))

    def entry(name: str, mode: int) -> tarfile.TarInfo:
        info = tarfile.TarInfo(name)  # owner 0 and time 0 are the defaults
        info.mode = mode
        return info

    archive.parent.mkdir(parents=True, exist_ok=True)
    with archive.open("wb") as raw, gzip.GzipFile(filename="", mode="wb", fileobj=raw, mtime=0) as packed, \
            tarfile.open(fileobj=packed, mode="w") as tar:
        folder = entry(PROJECT, 0o755)
        folder.type = tarfile.DIRTYPE
        tar.addfile(folder)
        for name, path in sorted(sources.items()):
            data = path.read_bytes()
            info = entry(f"{PROJECT}/{name}", 0o755 if name in PROGRAMS.values() else 0o644)
            info.size = len(data)
            tar.addfile(info, io.BytesIO(data))


def build(version: str | None) -> None:
    version = version or project_version((REPO / "CMakeLists.txt").read_text(encoding="utf-8"))
    clean_folder(STAGE)
    run("docker", "build", "-t", IMAGE, REPO / "tools/linux")
    run("docker", "run", "--rm", "--init", "--user", owner(), "-e", "HOME=/tmp", "-e", f"VERSION={version}",
        "-v", f"{REPO}:/src", "-w", "/src", IMAGE, "sh", "-c", build_steps(), failure="build in the container failed")
    for name in PROGRAMS.values():
        libraries, glibc = needs((STAGE / f"{name}.needs").read_text(encoding="utf-8"))
        print(f"{name}: glibc {'.'.join(map(str, glibc))}, {', '.join(libraries)}")
        if glibc > NEWEST_GLIBC or any("SDL" in lib or "stdc++" in lib for lib in libraries):
            sys.exit(f"{name} needs more than an old system has")
    archive = archive_path()
    pack(STAGE, REPO, archive)
    print(f"{archive}, {archive.stat().st_size / 1e6:.1f} MB, version {version}")
    print(f"SHA256 {hashlib.sha256(archive.read_bytes()).hexdigest()}")


def read(path: Path) -> str:
    return path.read_text(encoding="utf-8", errors="replace") if path.is_file() else ""


def picture(args: tuple[str, ...], folder: Path) -> Path | None:
    """The file in folder that a start writes its picture to: the argument below /try."""
    return next((folder / arg.removeprefix("/try/") for arg in args if arg.startswith("/try/")), None)


def try_problems(folder: Path, with_data: bool) -> list[str]:
    """What is wrong with the starts whose files lie in folder."""
    log = read(folder / PROJECT / LOG)
    game_exit = read(folder / "game.exit").strip()
    problems = []
    if LAUNCHER:
        shot = picture(LAUNCHER, folder)
        if read(folder / "launcher.exit").strip() != "0" or (shot and not shot.is_file()):
            problems.append("the launcher did not draw its window")
    ready = DATA_READY if with_data else READY
    if ready not in log:
        problems.append(f"the log of the game lacks {ready!r}")
    if with_data:
        shot = picture(GAME, folder)
        if game_exit != "0" or (shot and not shot.is_file()):
            problems.append("the game drew no picture")
    elif game_exit != str(MISSING_EXIT) or MISSING.upper() not in log.upper():
        problems.append("the game did not name the missing file")
    return problems


def try_archive(image: str, data: Path | None) -> None:
    archive = archive_path()
    if not archive.is_file():
        sys.exit(f"no archive at {archive}, build it first")
    TRY.mkdir(parents=True, exist_ok=True)
    # Keep evidence from earlier tries, including starts that fail after drawing a picture.
    folder = Path(tempfile.mkdtemp(prefix="run-", dir=TRY))
    print(f"logs and pictures: {folder}")
    game = ["-v", f"{data.resolve()}:/game:ro"] if data else []
    run("docker", "run", "--rm", "--init", "-e", f"OWNER={owner()}", "-v", f"{archive}:/archive.tar.gz:ro",
        "-v", f"{folder}:/try", *game, image, "sh", "-c", try_steps(), "try", *(DATA_ARGS if data else ()),
        failure=f"{image}: container failed")
    log = folder / PROJECT / LOG
    print(read(log) or f"no {LOG}")
    problems = try_problems(folder, data is not None)
    if problems:
        sys.exit(f"{image}: " + ", ".join(problems))
    print(f"{image}: the programs start")


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = p.add_subparsers(dest="command", required=True)
    b = commands.add_parser("build")
    b.add_argument("--version", help="without it the version of project() in CMakeLists.txt")
    t = commands.add_parser("try")
    t.add_argument("--image", default="ubuntu:24.04")
    t.add_argument("--data", type=Path)
    o = p.parse_args(argv)
    if o.command == "build":
        build(o.version)
    else:
        try_archive(o.image, o.data)


if __name__ == "__main__":
    main()
