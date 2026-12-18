"""Count the installed data files per extension with size and the most common first bytes.

uv run tools/data_survey.py <game folder>
"""

import collections
import pathlib
import sys

groups = collections.defaultdict(list)
for path in pathlib.Path(sys.argv[1]).rglob("*"):
    if path.is_file():
        with path.open("rb") as handle:
            groups[path.suffix.lower()].append((path.stat().st_size, handle.read(16), path))

print("ext      files        bytes  common first 4 bytes (count)")
for ext, files in sorted(groups.items(), key=lambda g: -sum(f[0] for f in g[1])):
    magic = collections.Counter(head[:4] for _, head, _ in files).most_common(3)
    print("%-7s %6d %12d  %s" % (ext, len(files), sum(f[0] for f in files),
                                 "  ".join("%s(%d)" % (m.hex(" "), n) for m, n in magic)))

for ext in (".ddt", ".ssm", ".ish", ".tfa", ".tfb", ".ttx", ".nam", ".fff", ".tom", ".pal", ".dat", ".csv"):
    print("\n" + ext)
    for size, head, path in sorted(groups.get(ext, []), key=lambda f: f[0])[:: max(1, len(groups.get(ext, [])) // 4)][:4]:
        print("  %-60s %8d  %s  %r" % (str(path.relative_to(sys.argv[1]))[-60:], size, head.hex(" "), head))
