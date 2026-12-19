"""Compare the images of two runs, checkpoint by checkpoint, leaving out masked areas.

uv run --no-project python -I tools/oracle_compare.py <run A> <run B> [--masks tools/oracle/masks.txt]

A checkpoint is a <name>.bmp present in run A. It differs when more than 1 % of its unmasked pixels are off by more
than 24 in one channel. For a differing image the 32 px cells with such pixels are listed, to write masks from.
Masks: one rectangle per line, "<name or *> <x> <y> <width> <height>", "#" starts a comment. With "blocks" as a
sixth word the rectangle is not left out: both images are compared there by the averages of 16 px blocks, for
surfaces whose fine pattern changes from run to run while their light must still match. Exit code 1 on any
difference or missing image.
"""

import argparse
import struct
import sys
from pathlib import Path

LIMIT, SHARE, CELL, BLOCK = 24, 0.01, 32, 16


def read_bmp(path):
    """32 bit top-down BMP as the runner writes it: width, height, BGRX bytes."""
    data = Path(path).read_bytes()
    offset = struct.unpack_from("<I", data, 10)[0]
    width, height = struct.unpack_from("<ii", data, 18)
    if data[:2] != b"BM" or height >= 0 or struct.unpack_from("<H", data, 28)[0] != 32:
        raise ValueError(f"{path}: not a 32 bit top-down BMP")
    return width, -height, data[offset:offset - width * height * 4]


def read_masks(path):
    masks = []
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        parts = line.split("#")[0].split()
        if parts:
            if parts[5:] not in ([], ["blocks"]):
                raise ValueError(f"{path}: unknown words in {line!r}")
            masks.append((parts[0], *map(int, parts[1:5]), *parts[5:]))
    return masks


def average(images, width, pixels):
    """Gives the pixels of every image their common average, channel by channel."""
    for image in images:
        for k in range(3):
            mean = sum(image[i * 4 + k] for i in pixels) // len(pixels)
            for i in pixels:
                image[i * 4 + k] = mean


def compare(a, b, width, height, rects):
    """Share of differing pixels, mean deviation per channel and the cells that differ, all without the masks."""
    skip = bytearray(width * height)
    soft = [r[:4] for r in rects if len(r) == 5]
    for x, y, w, h in (r for r in rects if len(r) == 4):
        for row in range(max(y, 0), min(y + h, height)):
            left, right = max(x, 0), min(x + w, width)
            skip[row * width + left:row * width + right] = b"\1" * max(right - left, 0)
    a, b = bytearray(a), bytearray(b)
    for x, y, w, h in soft:
        right, bottom = min(x + w, width), min(y + h, height)
        for top in range(max(y, 0), bottom, BLOCK):
            for left in range(max(x, 0), right, BLOCK):
                pixels = [row * width + col for row in range(top, min(top + BLOCK, bottom))
                          for col in range(left, min(left + BLOCK, right)) if not skip[row * width + col]]
                if pixels:
                    average((a, b), width, pixels)
    counted = differing = total = 0
    cells = set()
    for i in range(width * height):
        if skip[i]:
            continue
        o = i * 4
        d = (abs(a[o] - b[o]), abs(a[o + 1] - b[o + 1]), abs(a[o + 2] - b[o + 2]))
        counted += 1
        total += sum(d)
        if max(d) > LIMIT:
            differing += 1
            cells.add((i % width // CELL * CELL, i // width // CELL * CELL))
    if not counted:
        raise ValueError("the masks cover the whole image")
    return differing / counted, total / counted / 3, sorted(cells, key=lambda c: (c[1], c[0]))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("a")
    p.add_argument("b")
    p.add_argument("--masks")
    args = p.parse_args()
    masks = read_masks(args.masks) if args.masks else []
    images = sorted(Path(args.a).glob("*.bmp"))
    bad = not images
    for path in images:
        other = Path(args.b) / path.name
        if not other.exists():
            print(f"{path.stem}: missing in {args.b}")
            bad = True
            continue
        wa, ha, a = read_bmp(path)
        wb, hb, b = read_bmp(other)
        if (wa, ha) != (wb, hb):
            print(f"{path.stem}: size {wa}x{ha} against {wb}x{hb}")
            bad = True
            continue
        rects = [m[1:] for m in masks if m[0] in ("*", path.stem)]
        share, mean, cells = compare(a, b, wa, ha, rects)
        print(f"{path.stem}: {share:.2%} differ, mean {mean:.2f}" + ("" if share <= SHARE else "  DIFFERENT"))
        if share > SHARE:
            bad = True
            print("  cells:", " ".join(f"{x},{y}" for x, y in cells))
    if not images:
        print(f"no images in {args.a}")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
