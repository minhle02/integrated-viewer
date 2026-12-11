"""ivlogcat as a host uses it: logs served by name, an engine behind bytes."""

import os
import pathlib
import sys
import tempfile
import threading
import unittest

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
    builder.Finish(Message.End(builder), file_identifier=b"IVLD")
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


class Viewer:
    """Drains an engine as it wakes, and reads its events."""

    def __init__(self, files, **options):
        self.woken = threading.Condition()
        self.wakes = 0
        self.events = []  # (type, table)
        self.engine = ivlogcat.Engine(files, on_wake=self.wake, **options)

    def wake(self):
        with self.woken:
            self.wakes += 1
            self.woken.notify_all()

    def wait_for(self, done, timeout=10.0):
        while True:
            while (batch := self.engine.drain()) is not None:
                parsed = wire.Message.GetRootAs(batch)
                assert parsed.BodyType() == wire.Body.EventBatch
                events = wire.EventBatch()
                events.Init(parsed.Body().Bytes, parsed.Body().Pos)
                for index in range(events.EventsLength()):
                    item = events.Events(index)
                    self.events.append((item.EventType(), item.Event()))
            if done():
                return True
            with self.woken:
                seen = self.wakes
                if not self.woken.wait_for(lambda: self.wakes != seen, timeout):
                    return False

    def has(self, event_type):
        return any(kind == event_type for kind, _ in self.events)

    def row_count(self):
        """Waits for the load to finish, then fetches the log's rows."""
        assert self.wait_for(lambda: self.has(wire.Event.LoadFinished))
        assert self.engine.post(fetch_rows(10000)) is None
        assert self.wait_for(lambda: self.has(wire.Event.RowsReady))
        table = [table for kind, table in self.events if kind == wire.Event.RowsReady][-1]
        rows = wire.RowsReady()
        rows.Init(table.Bytes, table.Pos)
        return rows.RowCount(), rows.Rows(0).Line().decode()


class EngineTest(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self.folder.name)

    def tearDown(self):
        self.folder.cleanup()

    def test_loads_logs_through_the_host_files(self):
        (self.root / "a.log").write_text(log_lines("a", 300))
        files = ivlogcat.VirtualFileSystem()
        asked = []

        def on_open(name):
            # As a host would: get it on another thread, then say so.
            asked.append(name)
            (self.root / "b.log").write_text(log_lines("b", 200))
            threading.Thread(target=files.complete, args=(name,)).start()

        files.on_open(on_open)
        files.add("T1/a.log", str(self.root / "a.log"), "T1:a")
        files.add("T1/b.log", str(self.root / "b.log"), "T1:b")
        files.complete("T1/a.log")
        self.assertEqual(files.identity("T1/b.log"), "T1:b")

        viewer = Viewer(files, cache_folder=str(self.root / "caches"))
        self.assertIsNone(viewer.engine.post(open_files(["T1/a.log", "T1/b.log"])))
        count, first = viewer.row_count()
        viewer.engine.close()

        self.assertEqual(count, 500)
        self.assertIn("a 0", first)
        self.assertEqual(asked, ["T1/b.log"])
        self.assertGreater(viewer.wakes, 0)
        self.assertFalse(viewer.has(wire.Event.EngineError))

        # Opened again: the caches are read, and no log is asked for.
        again = ivlogcat.VirtualFileSystem()
        again.on_open(lambda name: self.fail(f"{name} was asked for"))
        again.add("T1/a.log", str(self.root / "gone-a.log"), "T1:a")
        again.add("T1/b.log", str(self.root / "gone-b.log"), "T1:b")
        reopened = Viewer(again, cache_folder=str(self.root / "caches"))
        self.assertIsNone(reopened.engine.post(open_files(["T1/a.log", "T1/b.log"])))
        self.assertEqual(reopened.row_count()[0], 500)
        reopened.engine.close()

    def test_a_refused_request_comes_back_as_bytes(self):
        viewer = Viewer(ivlogcat.VirtualFileSystem())
        refused = viewer.engine.post(fetch_rows(0))
        self.assertIsNotNone(refused)
        parsed = wire.Message.GetRootAs(refused)
        self.assertEqual(parsed.BodyType(), wire.Body.RequestErrorBody)
        error = wire.RequestErrorBody()
        error.Init(parsed.Body().Bytes, parsed.Body().Pos)
        self.assertEqual(error.Error().Code(), wire.ErrorCode.InvalidArgument)
        self.assertIsNotNone(viewer.engine.post(b"not a message"))

    def test_closing_while_a_log_is_waited_for(self):
        files = ivlogcat.VirtualFileSystem()
        asked = threading.Event()
        files.on_open(lambda name: asked.set())
        files.add("T1/a.log", str(self.root / "never.log"), "T1:a")
        viewer = Viewer(files)
        viewer.engine.post(open_files(["T1/a.log"]))
        self.assertTrue(asked.wait(10))
        viewer.engine.close()  # gives up the wait, and does not hang
        with self.assertRaises(ValueError):
            viewer.engine.drain()


if __name__ == "__main__":
    unittest.main()
