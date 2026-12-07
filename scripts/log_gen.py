"""Writes synthetic Android logs in threadtime format, for tests and benchmarks.

    uv run scripts/log_gen.py OUTPUT --size 10G --files 100

Files are named 000.log, 001.log, ... in time order. manifest.json gives their
line and row counts, and totals.txt the totals, which the benchmark compares
with what it loads. Every line is a row, as the viewer shows lines that are not
logcat too, so the two counts are the same.

Every logcat row can be checked on its own, without the files it came from. Its
message
ends with " @FILE:LINE#CRC": the file's position in the list and the line number
in it, both from 0, then the CRC-32 of

    time|pid|tid|level|tag|message-before-the-marker

in eight hex digits. The same arguments always give the same bytes.
"""

import argparse
import json
import os
import random
import sys
import zlib
from concurrent.futures import ProcessPoolExecutor, as_completed
from datetime import datetime, timedelta
from pathlib import Path

from tqdm import tqdm

START_TIME = datetime(2026, 11, 29)
TEMPLATE_COUNT = 4096
LONG_LINE_BYTES = 4096
# One line in this many is of each kind.
UNPARSED_EVERY = 1000
LONG_EVERY = 10000
# No line is shorter, so a file never has more than size / this many lines.
MIN_LINE_BYTES = 60
# Bytes of a line that are not the message before the marker, roughly.
LINE_OVERHEAD_BYTES = 70

LEVELS = ("V", "D", "I", "W", "E", "F")
LEVEL_WEIGHTS = (15, 35, 30, 12, 7, 1)
TAGS = (
    "ActivityManager", "WindowManager", "wpa_supplicant", "MNLD", "chatty",
    "BluetoothAdapter", "InputDispatcher", "SurfaceFlinger", "zygote64",
    "PackageManager", "AudioFlinger", "OkHttp", "System.err", "art",
    "ConnectivityService", "CameraService",
)
WORDS = (
    "start", "stop", "proc", "service", "window", "surface", "buffer", "state",
    "changed", "failed", "to", "for", "connection", "timeout", "request",
    "binder", "uid", "0x7f0a", "com.example.app", "layer", "frame", "took",
    "ms", "retry", "closed", "socket", "error:", "code=-1", "result=OK",
)
UNPARSED_LINES = (
    "--------- beginning of main",
    "--------- beginning of system",
    "",
    "    at com.example.app.MainActivity.onCreate(MainActivity.java:42)",
    "11-29 09:21",
)


def make_templates(seed, line_length):
    """Everything of a line but its time and marker, made once and reused."""
    rng = random.Random(f"{seed}:templates")
    body_length = max(8, line_length - LINE_OVERHEAD_BYTES)
    templates = []
    for _ in range(TEMPLATE_COUNT):
        pid = rng.randrange(100, 30000)
        tid = pid + rng.randrange(0, 40)
        level = rng.choices(LEVELS, LEVEL_WEIGHTS)[0]
        tag = rng.choice(TAGS)
        # Lengths vary around the one asked for.
        length = rng.randint(body_length * 3 // 10, body_length * 17 // 10)
        words = [rng.choice(WORDS)]
        while sum(map(len, words)) + len(words) <= length:
            words.append(rng.choice(WORDS))
        body = " ".join(words)[: max(1, length)].rstrip()
        # logcat pads short tags to 8 characters.
        middle = f"  {pid:5d} {tid:5d} {level} {tag:<8}: {body}"
        checked = f"|{pid}|{tid}|{level}|{tag}|{body}"
        templates.append((middle, checked))
    return templates


def make_long_template(rng):
    body = "x" * LONG_LINE_BYTES + f" {rng.randrange(1 << 30)}"
    return (f"   1000  1000 E long    : {body}", f"|1000|1000|E|long|{body}")


def write_file(folder, name, index, target_bytes, seed, line_length, with_year):
    """Writes one file and returns its entry for the manifest."""
    rng = random.Random(f"{seed}:{index}")
    templates = make_templates(seed, line_length)
    time_format = "%Y-%m-%d %H:%M:%S" if with_year else "%m-%d %H:%M:%S"
    # One line per millisecond, in a window no other file reaches.
    milliseconds = index * (target_bytes // MIN_LINE_BYTES + 1)

    line = size = 0
    second, second_text = -1, ""
    chunk = []
    with open(folder / name, "wb") as out:
        while size < target_bytes:
            for pick in rng.choices(templates, k=4096):
                if size >= target_bytes:
                    break
                now, millisecond = divmod(milliseconds + line, 1000)
                if now != second:
                    second = now
                    moment = START_TIME + timedelta(seconds=now)
                    second_text = moment.strftime(time_format)
                if line == 0 or rng.randrange(UNPARSED_EVERY) == 0:
                    text = UNPARSED_LINES[0] if line == 0 else rng.choice(
                        UNPARSED_LINES)
                else:
                    if rng.randrange(LONG_EVERY) == 0:
                        pick = make_long_template(rng)
                    middle, checked = pick
                    time = f"{second_text}.{millisecond:03d}"
                    crc = zlib.crc32((time + checked).encode("ascii"))
                    text = f"{time}{middle} @{index}:{line}#{crc:08x}"
                chunk.append(text)
                size += len(text) + 1
                line += 1
            if chunk:
                out.write(("\n".join(chunk) + "\n").encode("ascii"))
                chunk.clear()
    # Every line is a row, also one that is not logcat.
    return {"name": name, "lines": line, "rows": line, "bytes": size}


def generate(folder, size, files, line_length=135, seed=1, with_year=False,
             jobs=None, progress=False):
    """Writes the logs and the manifest into folder, and returns the manifest.

    The folder must not exist yet, or be empty.
    """
    folder = Path(folder)
    if folder.exists() and any(folder.iterdir()):
        raise ValueError(f"{folder} is not empty")
    folder.mkdir(parents=True, exist_ok=True)

    width = max(3, len(str(files - 1)))
    names = [f"{index:0{width}d}.log" for index in range(files)]
    entries = [None] * files
    with ProcessPoolExecutor(max_workers=jobs) as pool, tqdm(
            total=files, unit="file", disable=not progress) as bar:
        waiting = {
            pool.submit(write_file, folder, name, index, size // files, seed,
                        line_length, with_year): index
            for index, name in enumerate(names)
        }
        for done in as_completed(waiting):
            entries[waiting[done]] = done.result()
            bar.update()

    manifest = {"seed": seed, "lineLength": line_length, "year": with_year,
                "files": entries}
    for key in ("lines", "rows", "bytes"):
        manifest[key] = sum(entry[key] for entry in entries)
    (folder / "manifest.json").write_text(json.dumps(manifest, indent=1) + "\n")
    (folder / "totals.txt").write_text(
        f"files {files}\nlines {manifest['lines']}\nrows {manifest['rows']}\n"
        f"bytes {manifest['bytes']}\n")
    return manifest


def parse_size(text):
    """"512K", "100M", "10G" or a number of bytes. 1K is 1024 bytes."""
    units = {"K": 1 << 10, "M": 1 << 20, "G": 1 << 30}
    unit = units.get(text[-1:].upper(), 1)
    return int(text[:-1] if unit > 1 else text) * unit


def main(arguments=None):
    parser = argparse.ArgumentParser(
        description="Write synthetic threadtime logs.")
    parser.add_argument("output", help="a folder that is new or empty")
    parser.add_argument("--size", type=parse_size, default="100M",
                        help="all files together, such as 10G (default 100M)")
    parser.add_argument("--files", type=int, default=1)
    parser.add_argument("--line-length", type=int, default=135,
                        help="average bytes per line (default 135)")
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--year", action="store_true",
                        help="write dates with the year")
    parser.add_argument("--jobs", type=int, default=os.cpu_count(),
                        help="files written at the same time")
    options = parser.parse_args(arguments)
    if options.files < 1 or options.size < options.files:
        parser.error("need at least one file, and a byte for each")
    if options.line_length < MIN_LINE_BYTES + LINE_OVERHEAD_BYTES // 2:
        parser.error("--line-length is too short for a log line")

    try:
        manifest = generate(options.output, options.size, options.files,
                            options.line_length, options.seed, options.year,
                            options.jobs, progress=sys.stderr.isatty())
    except ValueError as error:
        parser.exit(1, f"log_gen: {error}\n")

    print(f"files: {len(manifest['files'])}")
    print(f"lines: {manifest['lines']}")
    print(f"rows: {manifest['rows']}")
    print(f"bytes: {manifest['bytes']}")


if __name__ == "__main__":
    main()
