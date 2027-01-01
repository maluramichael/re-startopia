"""Release: puts the tag v<version> on the pushed master and pushes it to all push addresses.

    uv run --no-project python -I tools/release.py 0.3.0 [--dry-run]

.github/workflows/build.yml does the rest: it builds the Windows setup, portable zip and Linux archive from exactly that
commit. A successful build with all three artifacts is required before tagging.
"""
from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from machine import git, run


RELEASE_FILES = ("re-startopia-setup", "re-startopia-portable", "re-startopia-linux")


def check_artifacts(head: str) -> None:
    push_urls = git("remote", "get-url", "--all", "--push", "origin").splitlines()
    github = next((match[1].removesuffix(".git") for url in push_urls
                   if (match := re.search(r"github\.com[:/]([^/]+/[^/]+)$", url))), "")
    if not github:
        sys.exit("origin does not push to GitHub")
    try:
        builds = json.loads(subprocess.check_output(
            ["gh", "run", "list", "-R", github, "--commit", head, "--workflow", "build.yml",
             "--status", "success", "--limit", "1", "--json", "databaseId"], text=True))
        if not builds:
            sys.exit(f"no green build of {head[:7]} on GitHub yet")
        run_id = builds[0]["databaseId"]
        response = json.loads(subprocess.check_output(
            ["gh", "api", f"repos/{github}/actions/runs/{run_id}/artifacts?per_page=100"], text=True))
    except (OSError, subprocess.CalledProcessError) as error:
        sys.exit(f"could not check GitHub release artifacts: {error}")
    uploaded = {artifact["name"] for artifact in response["artifacts"] if not artifact["expired"]}
    missing = [name for name in RELEASE_FILES if name not in uploaded]
    if missing:
        sys.exit(f"the green build of {head[:7]} has no {', '.join(missing)}")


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
    check_artifacts(head)
    if o.dry_run:
        print(f"dry run: would put {tag} on {head[:7]} and push it to origin")
        return
    run("git", "tag", "-a", tag, "-m", f"re-startopia {o.version}")
    run("git", "push", "origin", tag, failure=f"tag {tag} not pushed")
    print(f"tag {tag} pushed, GitHub builds the release now:")
    print("  gh run list -R maluramichael/re-startopia --workflow build.yml --limit 1")


if __name__ == "__main__":
    main()
