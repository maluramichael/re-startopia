"""Tests of the logic in machine, check, check_names, check_recomp, build, release, oracle/run and make_icon:

    uv run --no-project --with pillow python -I tools/test_tools.py
"""
from __future__ import annotations

import contextlib
import importlib.util
import io
import json
import os
import struct
import subprocess
import sys
import tempfile
import time
import unittest
import zipfile
from pathlib import Path
from unittest import mock

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import build
import check
import check_names
import check_recomp
import machine
import release

spec = importlib.util.spec_from_file_location("oracle_run", TOOLS / "oracle/run.py")
oracle = importlib.util.module_from_spec(spec)
spec.loader.exec_module(oracle)

try:
    import make_icon
except ImportError:  # no pillow
    make_icon = None

RECOMP = b'{"game": "g", "system": "s", "type": "port", "status": "playable"%s}'


def git(repo: Path, *args: str) -> None:
    subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@t", *args], cwd=repo, check=True, capture_output=True)


class Machine(unittest.TestCase):
    def test_a_work_tree_finds_the_main_one(self):
        with tempfile.TemporaryDirectory() as folder:
            repo, tree = Path(folder, "repo"), Path(folder, "tree")
            repo.mkdir()
            git(repo, "init", "-q")
            git(repo, "commit", "-q", "--allow-empty", "-m", "start")
            git(repo, "worktree", "add", "-q", str(tree))
            self.assertEqual(machine.main_worktree(tree).resolve(), repo.resolve())

    @unittest.skipUnless(machine.WINDOWS, "named mutexes")
    def test_a_taken_mutex_stops_after_the_limit_and_a_killed_holder_frees_it(self):
        name = f"re-test-slot-{os.getpid()}"
        hold = (f"import sys, time; sys.path.insert(0, {str(TOOLS)!r}); import machine\n"
                f"with machine.mutex(({name!r},), 10, 'busy'): print('held', flush=True); time.sleep(60)")
        with subprocess.Popen([sys.executable, "-c", hold], stdout=subprocess.PIPE, encoding="utf-8") as holder:
            self.assertEqual(holder.stdout.readline().strip(), "held")
            begin = time.monotonic()
            with self.assertRaisesRegex(SystemExit, "busy"), machine.mutex((name,), 1.5, "busy"):
                pass
            self.assertLess(time.monotonic() - begin, 5)
            holder.kill()
            holder.wait()
        with machine.mutex((name,), 5, "busy"):  # abandoned: ours
            pass


class Check(unittest.TestCase):
    def test_steps(self):
        self.assertEqual(check.options([]).steps, ["format", "tidy", "asan", "linux"])
        self.assertEqual(check.options(["--full"]).steps, list(check.STEPS))
        self.assertEqual(check.options(["--only", "format,tidy"]).steps, ["format", "tidy"])
        self.assertEqual(check.options(["--fix"]).steps, ["format"])
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            check.options(["--only", "test"])

    def test_leaks(self):
        self.assertEqual(check.leak_problem("x\nleaks: 0 bytes in 3 measurements\n"), "")
        self.assertIn("5 bytes", check.leak_problem("leaks: 5 bytes in 3 measurements\n"))
        self.assertIn("nothing", check.leak_problem("all tests passed\n"))
        self.assertIn("nothing", check.leak_problem("leaks: 0 bytes in 0 measurements\n"))

    def test_settings_are_lines_that_check_sh_can_read(self):
        text = (TOOLS / "check.py").read_text(encoding="utf-8")
        for name in ("ARCH", "FOLDERS", "EXTENSIONS", "TEST_EXE", "BACKGROUND_ENV", "DATA_ENV", "BUILD_TARGET", "TIDY_SKIP"):
            self.assertRegex(text, rf'(?m)^{name} = "', name)
        self.assertRegex(text, r"(?m)^TEST_ARGS = \[")
        self.assertEqual(check.ASAN_OPTIONS, "quarantine_size_mb=32")


class Names(unittest.TestCase):
    def test_the_same_name_in_two_headers_stops(self):
        with tempfile.TemporaryDirectory() as folder, contextlib.redirect_stdout(io.StringIO()) as out:
            (Path(folder) / "engine").mkdir()
            (Path(folder) / "engine/a.h").write_text("namespace x {\nstruct Vertex {\n};\n}  // namespace x\n",
                                                     encoding="utf-8")
            # The definition of a nested type is no second Vertex.
            (Path(folder) / "engine/c.h").write_text("namespace x {\nstruct Vertex::Part {\n", encoding="utf-8")
            check_names.main(Path(folder))
            (Path(folder) / "engine/b.h").write_text("namespace x {\nclass Vertex : Base {\n", encoding="utf-8")
            with self.assertRaises(SystemExit):
                check_names.main(Path(folder))
        self.assertIn("x::Vertex: engine/a.h, engine/b.h", out.getvalue())


class Recomp(unittest.TestCase):
    def test_good_and_bad(self):
        self.assertEqual(check_recomp.problems(RECOMP % b""), [])
        bad = "\n".join(check_recomp.problems(RECOMP % b', "version": "1", "notes": "bring your ISO"'))
        self.assertIn("unknown field 'version'", bad)
        self.assertIn("never ROM, ISO", bad)
        self.assertIn("not valid JSON", check_recomp.problems(b"{")[0])


class Build(unittest.TestCase):
    def test_portable_zip(self):
        with tempfile.TemporaryDirectory() as folder:
            repo = Path(folder)
            build_dir, bin_ = repo / "build", repo / "bin"
            for file in ("build/_deps/anvil-src/third_party/archivo/OFL.txt", "bin/startopia.exe",
                         "bin/re-startopia-launcher.exe", "LICENSE", "NOTICE", "setup/portable-readme.txt"):
                (repo / file).parent.mkdir(parents=True, exist_ok=True)
                (repo / file).write_text(file, encoding="utf-8")
            (build_dir / "CMakeCache.txt").write_text("A:BOOL=ON\nSTARTOPIA_VERSION:STRING=1.2.3\n", encoding="utf-8")
            zip_file = build.pack_portable(build_dir, bin_, repo)
            self.assertEqual(zip_file.name, "re-startopia-1.2.3-portable.zip")
            with zipfile.ZipFile(zip_file) as archive:
                names = archive.namelist()
                self.assertEqual(sorted(names), sorted(
                    f"re-startopia/{name}" for name in ("startopia.exe", "re-startopia-launcher.exe", "LICENSE.txt",
                                                        "NOTICE.txt", "OFL.txt", "README.txt", "user/")))
                self.assertTrue(archive.getinfo("re-startopia/user/").is_dir())
                self.assertFalse([name for name in names if name.endswith(".reg") or "setup" in name.lower()])


class Release(unittest.TestCase):
    def test_a_version_has_three_numbers(self):
        with mock.patch.object(release, "run") as run:
            with self.assertRaisesRegex(SystemExit, "version like"):
                release.main(["v1.2"])
            run.assert_not_called()

    def test_release_requires_a_current_linux_archive(self):
        builds = '[{"databaseId": 123}]'
        stale = [{"name": name, "expired": name == "re-startopia-linux"} for name in release.RELEASE_FILES]
        current = [{"name": name, "expired": False} for name in release.RELEASE_FILES]
        with mock.patch.object(release, "git", return_value="git@github.com:owner/re-startopia.git"), \
                mock.patch.object(release.subprocess, "check_output",
                                  side_effect=[builds, json.dumps({"artifacts": stale}),
                                               builds, json.dumps({"artifacts": current})]) as gh:
            with self.assertRaisesRegex(SystemExit, "has no re-startopia-linux"):
                release.check_artifacts("0123456789")
            release.check_artifacts("0123456789")
        self.assertIn("0123456789", gh.call_args_list[0].args[0])
        self.assertIn("repos/owner/re-startopia/actions/runs/123/artifacts?per_page=100", gh.call_args_list[1].args[0])


class Oracle(unittest.TestCase):
    def test_rebuilt_when_missing_or_older_than_a_source(self):
        with tempfile.TemporaryDirectory() as folder:
            source, program = Path(folder, "a.cpp"), Path(folder, "a.exe")
            source.touch()
            self.assertTrue(oracle.outdated([source], [program]))
            program.touch()
            os.utime(source, (1000, 1000))
            os.utime(program, (2000, 2000))
            self.assertFalse(oracle.outdated([source], [program]))
            os.utime(source, (3000, 3000))
            self.assertTrue(oracle.outdated([source], [program]))


class Windows(unittest.TestCase):
    def test_elsewhere_the_windows_tools_say_so(self):
        with mock.patch.object(machine, "WINDOWS", False):
            with self.assertRaisesRegex(SystemExit, "Windows"):
                oracle.main(["x.txt"])
            with mock.patch.object(sys, "platform", "linux"), self.assertRaisesRegex(SystemExit, "Windows"):
                build.main([])


@unittest.skipUnless(make_icon, "needs pillow")
class Icon(unittest.TestCase):
    def test_ico_has_all_sizes_as_bmp(self):
        from PIL import Image
        frames = [Image.new("RGBA", (size, size), (1, 2, 3, 255)) for size in make_icon.SIZES]
        data = make_icon.ico(frames)
        self.assertEqual(struct.unpack_from("<HHH", data), (0, 1, 5))
        for i, size in enumerate(make_icon.SIZES):
            width, *_, length, offset = struct.unpack_from("<BBBBHHII", data, 6 + 16 * i)
            self.assertEqual(width, size % 256)
            self.assertEqual(struct.unpack_from("<Iii", data, offset), (40, size, 2 * size))
            self.assertEqual(length, 40 + size * size * 4 + (size + 31) // 32 * 4 * size)


if __name__ == "__main__":
    unittest.main()
