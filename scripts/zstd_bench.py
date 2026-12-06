"""Measures zstd compression of log files in blocks, on one core.

    uv run scripts/zstd_bench.py bench/data/aaos-1mb.log --level 3 --repeat 20

Each file is cut into blocks of about --block-size at line ends, and each block
is compressed on its own, as the engine's cache would store it. The timings are
the median and the best of --repeat runs over all blocks, so they show what one
core does; more cores scale roughly linearly, since blocks are independent.
"""

import argparse
import statistics
import sys
import time
from compression import zstd
from pathlib import Path

MIB = 1024 * 1024


def split_blocks(data, block_size):
    """Cuts data into blocks that end at a line end, unless a line is longer."""
    blocks = []
    start = 0
    while start < len(data):
        end = min(start + block_size, len(data))
        if end < len(data):
            line_end = data.rfind(b"\n", start, end)
            if line_end >= start:
                end = line_end + 1
        blocks.append(data[start:end])
        start = end
    return blocks


def time_ns(action, items):
    began = time.perf_counter_ns()
    results = [action(item) for item in items]
    return time.perf_counter_ns() - began, results


def measure(data, level, block_size, repeat):
    blocks = split_blocks(data, block_size)
    options = {zstd.CompressionParameter.compression_level: level}
    compress_ns = []
    decompress_ns = []
    for _ in range(repeat):
        spent, packed = time_ns(
            lambda block: zstd.compress(block, options=options), blocks)
        compress_ns.append(spent)
        spent, unpacked = time_ns(zstd.decompress, packed)
        decompress_ns.append(spent)
        if unpacked != blocks:
            raise RuntimeError("decompressed blocks differ from the input")
    return {
        "blocks": len(blocks),
        "raw_bytes": len(data),
        "packed_bytes": sum(len(block) for block in packed),
        "compress_ns": compress_ns,
        "decompress_ns": decompress_ns,
    }


def describe(name, ns, raw_bytes):
    median = statistics.median(ns)
    best = min(ns)
    mib = raw_bytes / MIB

    def ms_per_mib(spent):
        return spent / 1e6 / mib

    def mib_per_s(spent):
        return mib / (spent / 1e9)

    return (f"{name:<11} median {ms_per_mib(median):7.2f} ms/MiB "
            f"({mib_per_s(median):7.1f} MiB/s)   "
            f"best {ms_per_mib(best):7.2f} ms/MiB "
            f"({mib_per_s(best):7.1f} MiB/s)")


def parse_size(text):
    units = {"K": 1024, "M": MIB}
    if text[-1:].upper() in units:
        return int(float(text[:-1]) * units[text[-1:].upper()])
    return int(text)


def main(arguments=None):
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("files", nargs="+", type=Path)
    parser.add_argument("--level", type=int, default=3)
    parser.add_argument("--block-size", type=parse_size, default="1M",
                        help="bytes per block, such as 1M or 256K")
    parser.add_argument("--repeat", type=int, default=20)
    options = parser.parse_args(arguments)

    data = b"".join(path.read_bytes() for path in options.files)
    if not data:
        sys.exit("the files are empty")
    result = measure(data, options.level, options.block_size, options.repeat)

    raw = result["raw_bytes"]
    packed = result["packed_bytes"]
    print(f"zstd {'.'.join(map(str, zstd.zstd_version_info))}, "
          f"level {options.level}, {result['blocks']} block(s) of up to "
          f"{options.block_size / MIB:g} MiB, {options.repeat} runs")
    print(f"size        {raw:,} -> {packed:,} bytes, "
          f"ratio 1:{raw / packed:.2f}")
    print(describe("compress", result["compress_ns"], raw))
    print(describe("decompress", result["decompress_ns"], raw))


if __name__ == "__main__":
    main()
