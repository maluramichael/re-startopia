"""Release: puts the tag v<version> on the pushed master and pushes it to all push addresses.

    uv run --no-project python -I tools/release.py 0.3.0 [--dry-run]

.github/workflows/build.yml does the rest: it builds setup and portable zip from exactly that commit and makes the
GitHub release with the text of tools/release-notes.md.
"""
from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from machine import git, run


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("version")
    p.add_argument("--dry-run", action="store_true")
    o = p.parse_args(argv)
    tag = f"v{o.version}"
    if not re.fullmatch(r"\d+\.\d+\.\d+", o.version):
        sys.exit("give a version like 0.1.0")
    run("git", "diff", "--quiet", "HEAD", failure="work tree not clean: commit first")
    run("git", "fetch", "-q", "origin")
    head = git("rev-parse", "HEAD")
    if not head or head != git("rev-parse", "origin/master"):
        sys.exit("HEAD is not origin/master: push or pull first")
    if git("tag", "-l", tag):
        sys.exit(f"tag {tag} exists")
    if o.dry_run:
        print(f"dry run: would put {tag} on {head[:7]} and push it to origin")
        return
    run("git", "tag", "-a", tag, "-m", f"re-startopia {o.version}")
    run("git", "push", "origin", tag, failure=f"tag {tag} not pushed")
    print(f"tag {tag} pushed, GitHub builds the release now:")
    print("  gh run list -R maluramichael/re-startopia --workflow build.yml --limit 1")


if __name__ == "__main__":
    main()
