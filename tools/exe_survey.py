"""Measure a 32-bit PE: sections, linker, Rich header (compiler), imports, source paths, RTTI.

uv run tools/exe_survey.py <startopia.exe>
"""

import collections
import datetime
import hashlib
import re
import struct
import sys


def survey(data):
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    assert data[pe:pe + 4] == b"PE\0\0", "not a PE file"
    machine, nsec, stamp, _, _, optsize, flags = struct.unpack_from("<HHIIIHH", data, pe + 4)
    opt = pe + 24
    info = {
        "sha1": hashlib.sha1(data).hexdigest(),
        "size": len(data),
        "built": datetime.datetime.fromtimestamp(stamp, datetime.timezone.utc).strftime("%Y-%m-%d %H:%M UTC"),
        "linker": "%d.%d" % (data[opt + 2], data[opt + 3]),
        "base": struct.unpack_from("<I", data, opt + 28)[0],
        "entry": struct.unpack_from("<I", data, opt + 16)[0],
        "relocations_stripped": bool(flags & 1),
    }
    dirs = [struct.unpack_from("<II", data, opt + 96 + 8 * i) for i in range(16)]
    sections = []
    for i in range(nsec):
        off = opt + optsize + 40 * i
        name = data[off:off + 8].rstrip(b"\0").decode("latin-1")
        vsize, va, rsize, raw = struct.unpack_from("<IIII", data, off + 8)
        sections.append((name, va, vsize, rsize, raw))
    info["sections"] = sections

    def at(rva):
        for _, va, vsize, rsize, raw in sections:
            if va <= rva < va + max(vsize, rsize):
                return raw + rva - va
        raise ValueError("rva %#x outside all sections" % rva)

    def cstr(off):
        return data[off:data.index(b"\0", off)].decode("latin-1")

    imports = {}
    desc = at(dirs[1][0]) if dirs[1][0] else None
    while desc is not None:
        lookup, _, _, name, first = struct.unpack_from("<IIIII", data, desc)
        if not name:
            break
        thunk = at(lookup or first)
        funcs = []
        while (value := struct.unpack_from("<I", data, thunk)[0]):
            funcs.append("#%d" % (value & 0xFFFF) if value >> 31 else cstr(at(value) + 2))
            thunk += 4
        imports[cstr(at(name))] = funcs
        desc += 20
    info["imports"] = imports

    rich = []
    end = data.find(b"Rich", 0x80, pe)
    if end > 0:
        key = struct.unpack_from("<I", data, end + 4)[0]
        off = end - 8
        while off > 0x40:
            comp, count = (v ^ key for v in struct.unpack_from("<II", data, off))
            if comp == 0x536E6144 or (struct.unpack_from("<I", data, off)[0] ^ key) == 0x536E6144:  # "DanS"
                break
            rich.append((comp >> 16, comp & 0xFFFF, count))
            off -= 8
    info["rich"] = rich[::-1]

    strings = [m.group().decode("latin-1") for m in re.finditer(rb"[\x20-\x7e]{4,}", data)]
    info["source_paths"] = sorted({s for s in strings if re.search(r"\w\.(cpp|cxx|cc|c|h|hpp|inl|asm)$", s, re.I)})
    info["pdb"] = sorted({s for s in strings if re.search(r"\.(pdb|map|dbg)$", s, re.I)})
    info["rtti"] = sorted({s for s in strings if s.startswith(".?A")})
    info["strings"] = len(strings)
    return info


def main():
    info = survey(open(sys.argv[1], "rb").read())
    for key in ("sha1", "size", "built", "linker", "base", "entry", "relocations_stripped", "strings"):
        value = info[key]
        print("%-22s %s" % (key, "%#x" % value if key in ("base", "entry") else value))
    print("\nsections (name, va, virtual size, raw size)")
    for name, va, vsize, rsize, _ in info["sections"]:
        print("  %-8s %#10x %9d %9d" % (name, va, vsize, rsize))
    print("\nrich header (product id, build, object count)")
    for prod, build, count in info["rich"]:
        print("  %#06x %6d %6d" % (prod, build, count))
    print("\nimports")
    for dll, funcs in info["imports"].items():
        print("  %-16s %3d  %s" % (dll, len(funcs), ", ".join(funcs[:6])))
    for key in ("pdb", "source_paths", "rtti"):
        values = info[key]
        print("\n%s: %d" % (key, len(values)))
        groups = collections.Counter(v.rsplit("\\", 1)[0] for v in values if "\\" in v)
        for folder, count in groups.most_common(20):
            print("  %4d  %s" % (count, folder))
        for value in values[:400 if key != "rtti" else 60]:
            print("  " + value)


if __name__ == "__main__":
    main()
