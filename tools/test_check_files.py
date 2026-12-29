"""uv run --no-project python -I tools/test_check_files.py"""
import importlib.util
import unittest
from pathlib import Path

spec = importlib.util.spec_from_file_location("check_files", Path(__file__).with_name("check_files.py"))
check = importlib.util.module_from_spec(spec)
spec.loader.exec_module(check)


class Problem(unittest.TestCase):
    def test_refused(self):
        for path, data in [("a/MISSION.ZIP", b"x"), ("x.txt", b"MZ\x90"), ("x.md", b"PK\x03\x04"), ("notes", b"a\0b"),
                           ("big.png", b"x" * 1_000_001), ("a.cpp", b"int FUN_00401230();"), ("a.h", b"undefined4 x;"),
                           ("a.ssm", b"x")]:
            self.assertIsNotNone(check.problem(path, data), path)

    def test_generated_block(self):
        text = b"# Title\n<!-- some-tool:begin -->\nrules\n<!-- some-tool:end -->\n"
        self.assertIn("line 2", check.problem("AGENTS.md", text))

    def test_fine(self):
        for path, data in [("a.png", b"\x89PNG\0"), ("a.cpp", b"// startopia.exe 0x00406110\nint x;"),
                           ("docs/a.md", b"FUN_00401230 is the timer"), ("LICENSE", b"Apache"),
                           ("b.cpp", b"int x; // FUN_00401230 is the timer\n/* DAT_00785f89\n undefined4 */")]:
            self.assertIsNone(check.problem(path, data), path)

    def test_fine_markers(self):
        for text in [b"<!-- status:start -->\nx\n<!-- status:end -->", b"a:begin\nb:end", b"a:end\na:begin"]:
            self.assertIsNone(check.problem("README.md", text), text)
        own = Path(__file__).with_name("check_files.py")
        self.assertIsNone(check.problem("tools/check_files.py", own.read_bytes()))


if __name__ == "__main__":
    unittest.main()
