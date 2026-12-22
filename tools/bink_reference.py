"""Writes tests/bink_reference.txt: what ffmpeg makes of the game's films, as checksums per second.

  uv run --no-project python -I tools/bink_reference.py <folder with the .bik files>

The program ffmpeg is the yardstick of tests/bink_test.cpp, neither the engine nor the tests need it. No game data goes into
the file. Lines:
  film <name> <width> <height> <pictures>
  v <Adler-32 per second of pictures: brightness, blue, red, without the padding of the blocks>
  sound <channels> <rate> <samples>
  a <per second the sum of the samples, each with a sign that a hash of its number gives>
The sum takes rounding: a sample that is off by one moves it by one, a wrong one by thousands.
"""

from __future__ import annotations

import subprocess
import sys
import zlib
from array import array
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path


def run(*arguments: str) -> bytes:
    done = subprocess.run(arguments, stdin=subprocess.DEVNULL, capture_output=True, timeout=600)
    if done.returncode:
        raise SystemExit(done.stderr.decode(errors="replace"))
    return done.stdout


def probe(film: Path, stream: str, fields: str) -> list[str]:
    out = run("ffprobe", "-v", "error", "-select_streams", stream, "-show_entries", f"stream={fields}", "-of",
              "default=nw=1:nk=1", str(film)).decode()
    return out.split()


def video(film: Path) -> list[str]:
    width, height, rate = probe(film, "v:0", "width,height,r_frame_rate")
    second = int(width) * int(height) * 3 // 2 * int(rate.split("/")[0])
    process = subprocess.Popen(["ffmpeg", "-v", "error", "-i", str(film), "-map", "0:v", "-f", "rawvideo", "-pix_fmt",
                                "yuv420p", "-"], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE)
    sums, size = [], 0
    while data := process.stdout.read(second):
        size += len(data)
        sums.append(f"{zlib.adler32(data):08x}")
    if process.wait():
        raise SystemExit("ffmpeg failed")
    pictures = size // (int(width) * int(height) * 3 // 2)
    return [f"film {film.name} {width} {height} {pictures}", "v " + " ".join(sums)]


def sound(film: Path) -> list[str]:
    found = probe(film, "a:0", "sample_rate,channels")
    if not found:
        return ["sound 0 0 0", "a"]
    rate, channels = int(found[0]), int(found[1])
    samples = array("h", run("ffmpeg", "-v", "error", "-i", str(film), "-map", "0:a", "-c:a", "pcm_s16le", "-f",
                             "s16le", "-"))
    if sys.byteorder == "big":
        samples.byteswap()
    second = rate * channels
    # The sign of sample n of a second is the highest bit of n * 2654435761 in 32 bits.
    minus = [n for n in range(second) if n * 2654435761 >> 31 & 1]
    sums = []
    for start in range(0, len(samples), second):
        part = samples[start:start + second]
        sums.append(sum(part) - 2 * sum(part[n] for n in minus if n < len(part)))
    return [f"sound {channels} {rate} {len(samples)}", "a " + " ".join(map(str, sums))]


def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    films = sorted(Path(sys.argv[1]).glob("*.bik"))
    version = run("ffmpeg", "-version").decode().split()[2]
    lines = [f"# tools/bink_reference.py, ffmpeg {version}"]
    with ThreadPoolExecutor(4) as pool:
        for picture_lines, sound_lines in zip(pool.map(video, films), pool.map(sound, films)):
            lines += picture_lines + sound_lines
    target = Path(__file__).resolve().parent.parent / "tests" / "bink_reference.txt"
    target.write_text("\n".join(lines) + "\n", encoding="ascii", newline="\n")


if __name__ == "__main__":
    main()
