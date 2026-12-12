"""What the tests of the SDK share: the package of the build, and requests."""

import os
import pathlib
import sys
import threading

# Run isolated, so the package of the build is put on the path by hand.
sys.path.insert(0, os.environ["IV_PY_PACKAGE"])

import flatbuffers  # noqa: E402

import ivlogcat  # noqa: E402
from iv.logcat.wire.fb import (  # noqa: E402
    FetchRows,
    FileRef,
    Message,
    OpenFiles,
    RequestBody,
)

wire = ivlogcat.wire
HERE = pathlib.Path(__file__).resolve().parent
FAKE_PROGRAM = [sys.executable, "-I", str(HERE / "fake_program.py")]


def fake(mode):
    """The words that start the fake program, in one of its modes."""
    return [*FAKE_PROGRAM, mode]


def log_lines(name, count):
    return "".join(
        f"11-29 09:21:{line // 1000 % 60:02}.{line % 1000:03}  1234  5678 "
        f"D Tag: {name} {line}\n"
        for line in range(count)
    )


def message(builder, request_type, request):
    """Ends a request as a whole message."""
    RequestBody.Start(builder)
    RequestBody.AddRequestType(builder, request_type)
    RequestBody.AddRequest(builder, request)
    body = RequestBody.End(builder)
    Message.Start(builder)
    Message.AddBodyType(builder, wire.Body.RequestBody)
    Message.AddBody(builder, body)
    builder.Finish(Message.End(builder), file_identifier=b"IVLE")
    return bytes(builder.Output())


def file_ref(builder, name):
    """One file of the host."""
    path = builder.CreateString(name)
    FileRef.Start(builder)
    FileRef.AddVolume(builder, wire.VolumeId.Host)
    FileRef.AddPath(builder, path)
    return FileRef.End(builder)


def open_files(names):
    builder = flatbuffers.Builder(256)
    files = [file_ref(builder, name) for name in names]
    OpenFiles.StartFilesVector(builder, len(files))
    for each in reversed(files):
        builder.PrependUOffsetTRelative(each)
    vector = builder.EndVector()
    OpenFiles.Start(builder)
    OpenFiles.AddFiles(builder, vector)
    return message(builder, wire.Request.OpenFiles, OpenFiles.End(builder))


def fetch_rows(count):
    builder = flatbuffers.Builder(64)
    FetchRows.Start(builder)
    FetchRows.AddCount(builder, count)
    return message(builder, wire.Request.FetchRows, FetchRows.End(builder))


class Waker:
    """An on_wake that tests can wait on."""

    def __init__(self):
        self.condition = threading.Condition()
        self.wakes = 0

    def __call__(self):
        with self.condition:
            self.wakes += 1
            self.condition.notify_all()

    def wait_for(self, done, timeout=10.0):
        """True once done() is, checked at each wake."""
        with self.condition:
            return self.condition.wait_for(done, timeout)
