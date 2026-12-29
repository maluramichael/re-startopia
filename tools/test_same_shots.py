"""uv run --no-project python -I tools/test_same_shots.py"""
import contextlib
import importlib.util
import io
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest import mock

spec = importlib.util.spec_from_file_location("same_shots", Path(__file__).with_name("same_shots.py"))
same_shots = importlib.util.module_from_spec(spec)
spec.loader.exec_module(same_shots)


class Folders(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)

    def folder(self, name, files):
        folder = self.root / name
        folder.mkdir()
        for path, content in files.items():
            (folder / path).parent.mkdir(exist_ok=True)
            (folder / path).write_bytes(content)
        return folder

    def compare(self, before, after):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = same_shots.compare(self.folder("a", before), self.folder("b", after))
        return code, out.getvalue().splitlines()


class Compare(Folders):
    def test_same_with_subfolder(self):
        files = {"x.bmp": b"1", "camera/y.bmp": b"2"}
        self.assertEqual(self.compare(files, files), (0, ["same: 2 files"]))

    def test_different(self):
        code, lines = self.compare({"x.bmp": b"1", "camera/y.bmp": b"2"}, {"x.bmp": b"1", "camera/y.bmp": b"3"})
        self.assertEqual((code, lines), (1, ["differs: camera/y.bmp", "different: 1 of 2 files"]))

    def test_missing_on_either_side(self):
        code, lines = self.compare({"x.bmp": b"1", "old.bmp": b"2"}, {"x.bmp": b"1", "new.bmp": b"2"})
        self.assertEqual((code, lines), (1, ["only after: new.bmp", "only before: old.bmp", "different: 2 of 3 files"]))

    def test_skipped_files_are_counted(self):
        with mock.patch.object(same_shots, "SKIP", ["camera/*"]):
            got = self.compare({"x.bmp": b"1", "camera/y.bmp": b"2"}, {"x.bmp": b"1", "camera/y.bmp": b"3"})
        self.assertEqual(got, (0, ["same: 1 files, skipped 1"]))

    def test_empty_or_missing_folder(self):
        self.assertEqual(self.compare({}, {"x.bmp": b"1"})[0], 2)
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(same_shots.compare(self.root / "b", self.root / "nowhere"), 2)


class Record(Folders):
    def record(self, folder, codes=None):
        calls = []

        def run(command, **kwargs):
            calls.append((command, kwargs))
            return subprocess.CompletedProcess(command, (codes or {}).get(command[2], 0))

        with contextlib.redirect_stdout(io.StringIO()):
            return same_shots.record(folder, run), calls

    def test_one_run_per_filter_with_the_environment(self):
        code, calls = self.record(self.root / "new")
        self.assertEqual(code, 0)
        self.assertEqual([command[2] for command, _ in calls], same_shots.FILTERS)
        env = calls[0][1]["env"]
        self.assertEqual((env["STARTOPIA_SEED"], env["STARTOPIA_BACKGROUND"]), ("7", "1"))
        self.assertEqual(Path(env["STARTOPIA_SHOTS"]), (self.root / "new").resolve())

    def test_failed_run_is_exit_1_and_the_rest_still_runs(self):
        code, calls = self.record(self.root / "new", {same_shots.FILTERS[0]: 1})
        self.assertEqual((code, len(calls)), (1, len(same_shots.FILTERS)))

    def test_folder_with_files_is_refused(self):
        self.assertRaises(SystemExit, self.record, self.folder("old", {"x.bmp": b"1"}))


if __name__ == "__main__":
    unittest.main()
