"""uv run --no-project python -I tools/test_oracle_compare.py"""

import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent


def bmp(path, width, height, pixels):
    head = struct.pack("<2sIHHI", b"BM", 54 + len(pixels), 0, 0, 54)
    info = struct.pack("<IiiHHIIiiII", 40, width, -height, 1, 32, 0, 0, 0, 0, 0, 0)
    path.write_bytes(head + info + pixels)


def run(a, b, *extra):
    return subprocess.run([sys.executable, "-I", str(HERE / "oracle_compare.py"), str(a), str(b), *extra],
                          capture_output=True, text=True)


def main():
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        a, b = root / "a", root / "b"
        a.mkdir()
        b.mkdir()
        black = bytearray(100 * 100 * 4)
        changed = bytearray(black)
        for y in range(10):
            for x in range(20):  # 200 of 10000 pixels, 2 %
                changed[(y * 100 + x) * 4] = 200
        bmp(a / "menu.bmp", 100, 100, bytes(black))

        bmp(b / "menu.bmp", 100, 100, bytes(black))
        assert run(a, b).returncode == 0

        bmp(b / "menu.bmp", 100, 100, bytes(changed))
        result = run(a, b)
        assert result.returncode == 1 and "2.00% differ" in result.stdout and "cells: 0,0" in result.stdout

        masks = root / "masks.txt"
        masks.write_text("# animated corner\nmenu 0 0 20 10\n", encoding="utf-8")
        assert run(a, b, "--masks", str(masks)).returncode == 0
        masks.write_text("other 0 0 20 10\n", encoding="utf-8")
        assert run(a, b, "--masks", str(masks)).returncode == 1

        (b / "menu.bmp").unlink()
        assert run(a, b).returncode == 1
    print("ok")


if __name__ == "__main__":
    main()
