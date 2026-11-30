"""Drops files from the file cache, so the next read comes from the disk (macOS).

    uv run scripts/evict_cache.py FILE_OR_FOLDER...

Writing or reading a file leaves it cached in RAM, which would make a later
timing measure memory instead of the disk. This needs no special rights. It
reports how much of the files was cached before and after, and fails if more
than a little is left.
"""

import argparse
import ctypes
import os
import sys
from pathlib import Path

PROT_READ = 0x1
MAP_SHARED = 0x1
MS_INVALIDATE = 0x2  # from <sys/mman.h> of macOS
MINCORE_INCORE = 0x1
MAP_FAILED = ctypes.c_void_p(-1).value
# More than this fraction still cached counts as a failure.
LEFT_ALLOWED = 0.01


def _libc():
    libc = ctypes.CDLL(None, use_errno=True)
    libc.mmap.restype = ctypes.c_void_p
    libc.mmap.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_int,
                          ctypes.c_int, ctypes.c_int, ctypes.c_longlong]
    libc.munmap.argtypes = [ctypes.c_void_p, ctypes.c_size_t]
    libc.msync.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_int]
    libc.mincore.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_char_p]
    return libc


def _check(failed):
    if failed:
        error = ctypes.get_errno()
        raise OSError(error, os.strerror(error))


def _cached_bytes(libc, address, size):
    page = os.sysconf("SC_PAGE_SIZE")
    pages = (size + page - 1) // page
    states = ctypes.create_string_buffer(pages)
    _check(libc.mincore(address, size, states) != 0)
    resident = sum(1 for state in states.raw if state & MINCORE_INCORE)
    return min(size, resident * page)


def evict(path):
    """Drops one file from the cache. Returns its size and how many bytes of it
    were cached before and after."""
    libc = _libc()
    size = os.path.getsize(path)
    if size == 0:
        return 0, 0, 0
    descriptor = os.open(path, os.O_RDONLY)
    try:
        os.fsync(descriptor)  # only pages already on the disk can be dropped
        address = libc.mmap(None, size, PROT_READ, MAP_SHARED, descriptor, 0)
        _check(address == MAP_FAILED)
        try:
            before = _cached_bytes(libc, address, size)
            _check(libc.msync(address, size, MS_INVALIDATE) != 0)
            after = _cached_bytes(libc, address, size)
        finally:
            _check(libc.munmap(address, size) != 0)
    finally:
        os.close(descriptor)
    return size, before, after


def main(arguments=None):
    parser = argparse.ArgumentParser(
        description="Drop files from the file cache (macOS).")
    parser.add_argument("paths", nargs="+", type=Path)
    options = parser.parse_args(arguments)
    if sys.platform != "darwin":
        parser.exit(1, "evict_cache: only written for macOS\n")

    files = []
    for path in options.paths:
        files += sorted(path.rglob("*")) if path.is_dir() else [path]
    totals = [0, 0, 0]
    for file in files:
        if file.is_file():
            totals = [sum(pair) for pair in zip(totals, evict(file))]
    size, before, after = totals
    if size == 0:
        parser.exit(1, "evict_cache: nothing to drop\n")

    print(f"{size / 1e9:.2f} GB, cached before {before / size:.0%}, "
          f"after {after / size:.0%}")
    if after > size * LEFT_ALLOWED:
        parser.exit(1, "evict_cache: the files are still cached\n")


if __name__ == "__main__":
    main()
