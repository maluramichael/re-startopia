"""Takes the gallery pictures of the README and writes the gallery.

    uv run --no-project --with pillow python -I tools/shots.py [--only a,b] [--copy <folder>]   needs the game data
    uv run --no-project python -I tools/shots.py --check        gallery fits docs/images/shots.txt, all pictures there
    uv run --no-project python -I tools/shots.py --readme       writes only the gallery, takes no pictures

Template: re-playbook/templates/tools/shots.py (handbook 21). Unlike the template the pictures come from the test
program: a room window or a half drawn berth needs input, which the engine's command line cannot give. So
docs/images/shots.txt names, per line, a test case and the picture it leaves:
    name | caption (English) | test_case picture_name
The launcher picture (docs/images/launcher.png) is taken along, without --only.
The gallery stands between <!-- gallery:start --> and <!-- gallery:end --> in the README, two columns.
"""
import argparse
import html
import os
import re
import shlex
import subprocess
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent

# Project
EXE = {"win32": ".local/bin/startopia_test.exe", "darwin": ".local/bin-mac/startopia_test"}  # by sys.platform
LAUNCHER = ".local/bin/re-startopia-launcher.exe"
# Every file the launcher asks for, empty: it is ready to play and no path of this computer stands in the picture.
STAND_IN = ("data/Screens/backdrop texture.tga.ddt", "data/Screens/loading screen.tga", "data/JohnTestFont1.tga",
            "data/Avatar/avatar.SSM", "data/sfx/music/menu.TFA", "missions/01/mish01.txt")
LIMIT_S = 600  # per picture, a whole mission is played
WIDTH = 640  # of the JPEG files; the smallest test pictures are this wide
PIXEL = False  # pixel art: nearest neighbour

IMAGES = REPO / "docs/images"
README = REPO / "README.md"
BLOCK = re.compile(r"<!-- gallery:start -->.*?<!-- gallery:end -->", re.S)


def read_list(text: str) -> list[tuple[str, str, list[str]]]:
    shots = []
    for line in text.splitlines():
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        name, caption, args = (part.strip() for part in (line + "||").split("|")[:3])
        if not re.fullmatch(r"[a-z0-9-]+", name):
            raise SystemExit(f"shots.txt: name '{name}' may only have a-z, 0-9 and -")
        shots.append((name, caption, shlex.split(args)))
    return shots


def gallery(shots) -> str:
    """HTML: a Markdown table always has a header row, GitHub shows it as an empty line above the pictures."""
    rows = ["<table>"]
    for i in range(0, len(shots), 2):
        rows.append("<tr>")
        for name, caption, _ in shots[i:i + 2]:
            text = html.escape(caption, quote=True)
            rows.append(f'<td width="50%"><img src="docs/images/{name}.jpg" alt="{text}"><br>{text}</td>')
        rows.append("</tr>")
    return "\n".join([*rows, "</table>"])


def with_gallery(text: str, shots) -> str:
    block = f"<!-- gallery:start -->\n{gallery(shots)}\n<!-- gallery:end -->"
    if BLOCK.search(text):
        return BLOCK.sub(lambda _: block, text)
    return f"{text.rstrip()}\n\n## Screenshots\n\n{block}\n"


def write_readme(shots) -> None:
    README.write_bytes(with_gallery(README.read_text(encoding="utf-8"), shots).encode())


def check(shots) -> int:
    bad = [f"missing: docs/images/{name}.jpg" for name, _, _ in shots if not (IMAGES / f"{name}.jpg").is_file()]
    text = README.read_text(encoding="utf-8")
    if with_gallery(text, shots) != text:
        bad.append("the gallery in README.md does not fit docs/images/shots.txt: tools/shots.py --readme")
    print("\n".join(bad) if bad else f"gallery fits ({len(shots)} pictures)")
    return 1 if bad else 0


def game_folder() -> Path:
    # In a worktree the game data lie in the main work tree.
    git = subprocess.run(["git", "-C", str(REPO), "rev-parse", "--path-format=absolute", "--git-common-dir"],
                         capture_output=True, text=True, check=True)
    return Path(git.stdout.strip()).parent / ".local/game"


def take(shots, copy: Path | None) -> list[str]:
    from PIL import Image
    if sys.platform not in EXE:
        raise SystemExit(f"no engine for {sys.platform} in EXE")
    exe, data = REPO / EXE[sys.platform], Path(os.environ.get("GAME_DIR") or game_folder())
    for path in (exe, data):
        if not path.exists():
            raise SystemExit(f"not there: {path}")
    stamp, failed = time.strftime("%Y%m%d-%H%M%S"), []
    # The raw pictures stay as evidence, nobody deletes them.
    keep = Path.home() / ".claude/screenshots" / REPO.name / "gallery" / stamp
    keep.mkdir(parents=True, exist_ok=True)
    for name, _, (case, picture) in shots:
        raw = keep / name / f"{picture}.bmp"
        raw.parent.mkdir()
        try:
            code = subprocess.run([str(exe), str(data), case], cwd=exe.parent, timeout=LIMIT_S,
                                  env={**os.environ, "STARTOPIA_BACKGROUND": "1", "STARTOPIA_SHOTS": str(raw.parent)},
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode
        except subprocess.TimeoutExpired:
            code = f"stopped after {LIMIT_S} s"
        if not raw.is_file():
            print(f"{name}: no picture ({code})")
            failed.append(name)
            continue
        with Image.open(raw) as source:
            size = (WIDTH, round(source.height * WIDTH / source.width))
            small = source.convert("RGB").resize(size, Image.NEAREST if PIXEL else Image.LANCZOS)
        small.save(IMAGES / f"{name}.jpg", quality=88)
        if copy:
            copy.mkdir(parents=True, exist_ok=True)
            small.save(copy / f"{stamp}-{name}.jpg", quality=88)
        print(f"{name}: docs/images/{name}.jpg")
    return failed


def take_launcher() -> None:
    work = REPO / ".local/shots"
    for name in STAND_IN:
        file = work / "StarTopia" / name
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_bytes(b"x")
    exe = REPO / LAUNCHER
    # The launcher wants the engine beside it, and runs where the stand-in folder has a short relative name.
    subprocess.run([str(exe), "-data", "StarTopia", "-size", "960x640", "-background", "-shot",
                    str(IMAGES / "launcher.png"), "-quit"], cwd=work, timeout=60, check=True)
    print("launcher: docs/images/launcher.png")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--readme", action="store_true")
    parser.add_argument("--only", default="")
    parser.add_argument("--copy", type=Path)
    options = parser.parse_args()
    shots = read_list((IMAGES / "shots.txt").read_text(encoding="utf-8"))
    if options.check:
        return check(shots)
    failed = []
    if not options.readme:
        only = [n for n in options.only.split(",") if n]
        unknown = set(only) - {name for name, _, _ in shots}
        if unknown:
            raise SystemExit(f"not in shots.txt: {', '.join(sorted(unknown))}")
        failed = take([s for s in shots if not only or s[0] in only], options.copy)
        if not only:
            take_launcher()
    write_readme(shots)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
