"""Frames, the form of everything on the pipes of the program.

    [u32 length, little-endian] [u8 kind] [payload of that length]

The Python twin of host/Frame.h and host/FrameReader.h. See "Frames" in
docs/features/remote-engine/DESIGN.md.
"""

from __future__ import annotations

import enum
import struct
from typing import NamedTuple, Optional

# What a length above this is taken as: garbage.
MAX_FRAME_BYTES = 256 * 1024 * 1024

HEADER_BYTES = 5
_HEADER = struct.Struct("<IB")


class FrameKind(enum.IntEnum):
    """What a payload is. The values are those of FrameKind in C++."""

    ENGINE_MESSAGE = 0  # a Message of logcat.fbs
    VIRTUAL_FILE_MESSAGE = 1  # a Message of virtual_files.fbs
    LOG_MESSAGE = 2  # a LogRecord of log.fbs, only from the program
    # A Message of stream.fbs. A program that streams sends and reads them; the
    # SDK never starts one that does, and has no use for them.
    STREAM_MESSAGE = 3


class FrameError(Exception):
    """Bytes that are not frames, or a payload that is not what its kind says."""


class Frame(NamedTuple):
    # An int, not a FrameKind: a kind that is not known is skipped by the
    # reader of frames, not refused by the parser.
    kind: int
    payload: bytes


def encode_frame(kind: int, payload: bytes) -> bytes:
    if len(payload) > MAX_FRAME_BYTES:
        raise FrameError(f"a payload of {len(payload)} bytes is more than a frame holds")
    return _HEADER.pack(len(payload), int(kind)) + payload


class FrameParser:
    """Finds the frames in a stream that arrives in any pieces."""

    def __init__(self, max_payload: int = MAX_FRAME_BYTES) -> None:
        self._max_payload = max_payload
        self._header = bytearray()  # the bytes of a header that is not whole
        self._length = 0
        self._kind = 0
        self._in_frame = False  # the header is read; the payload is coming
        self._pieces: list[bytes] = []  # of the payload, as they came
        self._have = 0  # their total
        self._input = bytearray()  # fed, not yet looked at
        self._ready: list[Frame] = []
        self._error: Optional[FrameError] = None

    def feed(self, data: bytes) -> None:
        """Takes the next bytes. Raises FrameError, then raises it again."""
        if self._error is not None:
            raise self._error
        self._input += data
        try:
            self._parse()
        except FrameError as error:
            self._error = error
            raise

    def next(self) -> Optional[Frame]:
        """The next whole frame, or None."""
        if self._ready:
            return self._ready.pop(0)
        return None

    def mid_frame(self) -> bool:
        """True if the stream ended now, it would end in a frame."""
        return self._in_frame or bool(self._header)

    def _parse(self) -> None:
        at = 0
        data = self._input
        while at < len(data):
            if not self._in_frame:
                take = min(HEADER_BYTES - len(self._header), len(data) - at)
                self._header += data[at : at + take]
                at += take
                if len(self._header) < HEADER_BYTES:
                    break
                self._length, self._kind = _HEADER.unpack(self._header)
                self._header.clear()
                if self._length > self._max_payload:
                    raise FrameError(f"a frame of {self._length} bytes is too long")
                self._in_frame = True
                self._pieces = []
                self._have = 0
            take = min(self._length - self._have, len(data) - at)
            if take:
                # Only what has come is kept: an announced length reserves nothing.
                self._pieces.append(bytes(data[at : at + take]))
                self._have += take
                at += take
            if self._have == self._length:
                self._ready.append(Frame(self._kind, b"".join(self._pieces)))
                self._in_frame = False
                self._pieces = []
        del data[:at]
