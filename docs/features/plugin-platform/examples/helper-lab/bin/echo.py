"""The helper of helper-lab: it gives back each frame of its input.

A frame is [u32 length, little-endian] [u8 kind] [payload]. The answer has the
kind + 1, and the payload in capitals. The end of the input ends it.
"""

import struct
import sys


def read_exactly(stream, count):
    data = b""
    while len(data) < count:
        piece = stream.read(count - len(data))
        if not piece:
            return None
        data += piece
    return data


def main():
    source = sys.stdin.buffer
    sink = sys.stdout.buffer
    print("echo.py: ready", file=sys.stderr, flush=True)
    frames = 0
    while True:
        head = read_exactly(source, 5)
        if head is None:
            break
        length, kind = struct.unpack("<IB", head)
        payload = read_exactly(source, length)
        if payload is None:
            break
        sink.write(struct.pack("<IB", len(payload), (kind + 1) % 256))
        sink.write(payload.upper())
        sink.flush()
        frames += 1
    print(f"echo.py: {frames} frames", file=sys.stderr, flush=True)


if __name__ == "__main__":
    main()
