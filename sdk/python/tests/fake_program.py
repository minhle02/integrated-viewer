"""A program that is not iv_logcat_host, for the tests of the SDK.

It speaks frames on its stdin and stdout as iv_logcat_host does, and does what its
mode says. The package of the build is on the path by the variable
IV_PY_PACKAGE.
"""

import os
import struct
import sys
import time

sys.path.insert(0, os.environ["IV_PY_PACKAGE"])

import flatbuffers  # noqa: E402

from iv.host.fb import LogRecord  # noqa: E402
from ivlogcat import _file_wire as files  # noqa: E402
from ivlogcat._frames import FrameKind, FrameParser, encode_frame  # noqa: E402

OUT = sys.stdout.buffer
IN = sys.stdin.buffer


def send(kind, payload):
    OUT.write(encode_frame(kind, payload))
    OUT.flush()


def log_record(severity, time_ms, text, dropped=0):
    builder = flatbuffers.Builder(128)
    made = builder.CreateString(text)
    LogRecord.Start(builder)
    LogRecord.AddSeverity(builder, severity)
    LogRecord.AddTimeMs(builder, time_ms)
    LogRecord.AddText(builder, made)
    LogRecord.AddDropped(builder, dropped)
    builder.Finish(LogRecord.End(builder), file_identifier=b"IVLG")
    return bytes(builder.Output())


def read_until_end(on_frame):
    parser = FrameParser()
    while chunk := os.read(IN.fileno(), 65536):
        parser.feed(chunk)
        while (frame := parser.next()) is not None:
            on_frame(frame)


def echo():
    """Gives back what it is sent, so that a test sees what arrived, in order."""

    def on_frame(frame):
        if frame.kind == FrameKind.ENGINE_MESSAGE:
            send(FrameKind.ENGINE_MESSAGE, b"post:" + frame.payload)
            return
        message = files.decode(frame.payload)
        send(FrameKind.ENGINE_MESSAGE, repr(message).encode())
        if isinstance(message, files.FileAdded) and message.name.startswith("want/"):
            send(FrameKind.VIRTUAL_FILE_MESSAGE, files.encode(files.FileWanted(message.name)))

    read_until_end(on_frame)


def main(mode):
    if mode == "echo":
        echo()
    elif mode == "die":
        send(FrameKind.ENGINE_MESSAGE, b"last words")
        sys.stderr.write("boom\n")
        sys.stderr.flush()
        sys.exit(3)
    elif mode == "garbage":
        OUT.write(struct.pack("<IB", 0xFFFFFFFF, 0))
        OUT.flush()
        read_until_end(lambda frame: None)
    elif mode == "cut":
        OUT.write(struct.pack("<IB", 100, 0) + b"short")
        OUT.flush()
    elif mode == "wrong_files":
        send(FrameKind.VIRTUAL_FILE_MESSAGE, b"junk")
        read_until_end(lambda frame: None)
    elif mode == "host_only_message":
        send(FrameKind.VIRTUAL_FILE_MESSAGE, files.encode(files.FileCompleted("a")))
        read_until_end(lambda frame: None)
    elif mode == "logs":
        send(FrameKind.LOG_MESSAGE, log_record(2, 1_765_000_000_123, "the first", 0))
        send(FrameKind.LOG_MESSAGE, log_record(5, 1_765_000_001_000, "the second", 4))
        send(FrameKind.ENGINE_MESSAGE, b"sent")
        read_until_end(lambda frame: None)
    elif mode == "unknown_kind":
        send(9, b"what is this")
        send(FrameKind.ENGINE_MESSAGE, b"after")
        read_until_end(lambda frame: None)
    elif mode == "stderr_flood":
        sys.stderr.write("x" * 1_000_000 + "\nthe last line\n")
        sys.stderr.flush()
        send(FrameKind.ENGINE_MESSAGE, b"after the flood")
        read_until_end(lambda frame: None)
    elif mode == "hang":
        send(FrameKind.ENGINE_MESSAGE, b"started")
        time.sleep(600)
    elif mode == "args":
        send(FrameKind.ENGINE_MESSAGE, " ".join(sys.argv[2:]).encode())
        read_until_end(lambda frame: None)
    else:
        sys.exit(f"no mode {mode}")


if __name__ == "__main__":
    main(sys.argv[1])
