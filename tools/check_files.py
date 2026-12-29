"""Refuses files that must never get into this public repository, also when a later commit removes them again.

    uv run --no-project python -I tools/check_files.py                  all files of HEAD
    uv run --no-project python -I tools/check_files.py <base>..<head>   every file version those commits bring
                                                                    (arguments of git rev-list)

Looks at type, size and first bytes, in source files for the names a decompiler gives and in Markdown for a block
something else generated, between a <word>:begin and a <word>:end line. It cannot recognise code that was copied and
renamed: a person has to read the change. Runs in .github/workflows/contribution.yml and .githooks/pre-push.
"""
import re
import subprocess
import sys
from pathlib import PurePosixPath

MAX_BYTES = 1_000_000
BINARY = {".png", ".jpg", ".ico"}  # the only binary files we keep
FORBIDDEN = {".exe", ".dll", ".iso", ".bin", ".cue", ".zip", ".7z", ".rar", ".ssm", ".ddt", ".tga", ".dds", ".tfa", ".tfb", ".bik",
             ".wav", ".mp3", ".mp4", ".avi", ".sav", ".dmp", ".bmp", ".gpr", ".rep", ".gar", ".pdb", ".obj", ".lib"}
SOURCE = {".c", ".h", ".cpp", ".hpp", ".inl"}
# Comments cite addresses of the original (FUN_00614710); only the code itself counts.
COMMENT = re.compile(rb"//[^\n]*|/\*.*?\*/", re.S)
DECOMPILED = re.compile(rb"\b(?:FUN|DAT|LAB|PTR|sub|loc|dword|byte)_[0-9a-fA-F]{6,8}\b|\bundefined[1248]\b|\b__thiscall\b|\bin_(?:EAX|ECX|EDX)\b")
# Our own generated blocks use :start and :end.
MARKER = re.compile(rb"([\w-]+):(begin|end)\b")


def generated_block(data: bytes) -> str | None:
    begun = {}
    for number, line in enumerate(data.split(b"\n"), 1):
        for word, kind in MARKER.findall(line):
            if kind == b"begin":
                begun.setdefault(word, number)
            elif begun.get(word, number) < number:
                return f"line {begun[word]}: generated block '{word.decode()}:begin' to line {number} does not belong here"
    return None


def problem(path: str, data: bytes) -> str | None:
    suffix = PurePosixPath(path).suffix.lower()
    if suffix in FORBIDDEN:
        return f"{suffix} files do not belong here"
    if len(data) > MAX_BYTES:
        return f"{len(data):,} bytes, the limit is {MAX_BYTES:,}"
    if data[:2] == b"MZ" or data[:4] in (b"PK\x03\x04", b"\x7fELF"):
        return "a program or an archive"
    if suffix not in BINARY and b"\0" in data:
        return "a binary file"
    if suffix in SOURCE and (found := DECOMPILED.search(COMMENT.sub(b"", data))):
        return f"'{found[0].decode()}' looks like decompiled code"
    if suffix == ".md":
        return generated_block(data)
    return None


def git(*args: str) -> bytes:
    return subprocess.run(["git", *args], capture_output=True, check=True).stdout


def files(commits: list[str]):
    if commits:
        lines = git("rev-list", "--objects", *commits).decode().splitlines()
        named = [line.split(" ", 1) for line in lines if " " in line]
        kinds = {sha for sha, _ in named if git("cat-file", "-t", sha).strip() == b"blob"}
        yield from ((path, sha) for sha, path in named if sha in kinds)
        return
    for entry in git("ls-tree", "-r", "-z", "HEAD").decode().split("\0"):
        if entry:
            meta, path = entry.split("\t", 1)
            if meta.split()[1] == "blob":
                yield path, meta.split()[2]


def main() -> int:
    bad = count = 0
    for path, sha in files(sys.argv[1:]):
        count += 1
        if reason := problem(path, git("cat-file", "blob", sha)):
            print(f"{path}: {reason}")
            bad += 1
    print(f"{count} files, {bad} refused")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
