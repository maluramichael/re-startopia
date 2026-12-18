"""Split the Ghidra function list into game code and linked library code.

uv run tools/function_stats.py <functions.tsv> <startopia.exe>
"""

import bisect
import collections
import csv
import re
import struct
import sys

from exe_survey import survey


MARKERS = rb"[A-Za-z]:\\[\w\\]*?\\(\w+\.cpp)\0|(D3DX)\w+ - |(direct3d|d3dframe|d3dutil|d3denum)"


def marked(exe, rows):
    """{marker: (functions, first, last)} for every function whose code holds the address of a marker string."""
    info = survey(exe)
    base = info["base"]
    sections = {s[0]: s for s in info["sections"]}
    wanted = {}
    for name in (".rdata", ".data"):
        _, va, _, rsize, raw = sections[name]
        block = exe[raw:raw + rsize]
        for match in re.finditer(MARKERS, block, re.I):
            start = block.rfind(b"\0", 0, match.start()) + 1
            label = (match.group(1) or match.group(2) or match.group(3)).decode().lower()
            wanted[base + va + start] = label
    _, va, vsize, _, raw = sections[".text"]
    text = exe[raw:raw + vsize]
    starts = [r["address"] for r in rows]
    hits = collections.defaultdict(set)
    for address, label in wanted.items():
        for match in re.finditer(re.escape(struct.pack("<I", address)), text):
            where = base + va + match.start()
            index = bisect.bisect_right(starts, where) - 1
            if index >= 0:
                hits[label].add(starts[index])
    return {label: (len(f), min(f), max(f)) for label, f in hits.items()}


def main():
    rows = list(csv.DictReader(open(sys.argv[1], encoding="utf-8"), delimiter="\t", quoting=csv.QUOTE_NONE))
    for row in rows:
        row["size"] = int(row["size"])
        row["address"] = int(row["address"], 16)

    def total(selection):
        return "%5d functions %9d bytes" % (len(selection), sum(r["size"] for r in selection))

    library = [r for r in rows if r["source"] in ("ANALYSIS", "IMPORTED") and not r["name"].startswith("thunk_")]
    print("all                       ", total(rows))
    print("named by Ghidra (library) ", total(library))
    print("unnamed                   ", total([r for r in rows if r["name"].startswith("FUN_")]))

    buckets = collections.Counter()
    for r in rows:
        size = r["size"]
        buckets[next(label for limit, label in ((16, "<=16"), (64, "<=64"), (256, "<=256"), (1024, "<=1 KB"),
                                                (4096, "<=4 KB"), (1 << 30, ">4 KB")) if size <= limit)] += 1
    print("\nby size", dict(buckets))

    rows.sort(key=lambda r: r["address"])
    print("\nfunctions that push a marker string (source path from assert, library message)")
    exe = open(sys.argv[2], "rb").read()
    for name, (count, first, last) in sorted(marked(exe, rows).items(), key=lambda m: m[1][1]):
        print("  %-20s %3d  %#x - %#x" % (name, count, first, last))

    print("\nbytes per 256 KB of address space: library share shows where the linked libraries sit")
    for start in range(0x401000, 0x73C000, 0x40000):
        inside = [r for r in rows if start <= r["address"] < start + 0x40000]
        print("  %#x  %4d functions, %3d named" % (start, len(inside), len([r for r in library if start <= r["address"] < start + 0x40000])))

    print("\nlargest")
    for r in sorted(rows, key=lambda r: -r["size"])[:10]:
        print("  %#x %6d %s %s" % (r["address"], r["size"], r["name"][:60], r["files"] or ""))


if __name__ == "__main__":
    main()
