"""ivlogcat as a host uses it: logs served by name, an engine behind bytes.

The engine here is the real program, iv_logcat_host, which the package holds.
"""

import pathlib
import tempfile
import threading
import unittest

import support
from support import Waker, fetch_rows, log_lines, open_files, wire

import ivlogcat


class Viewer:
    """Drains an engine as it wakes, and reads what it gives."""

    def __init__(self, files, **options):
        self.waker = Waker()
        self.events = []  # (type, table)
        self.refusals = []  # RequestErrorBody, as ErrorCode
        self.engine = ivlogcat.Engine(files, on_wake=self.waker, **options)

    def drain(self):
        while (batch := self.engine.drain()) is not None:
            parsed = wire.Message.GetRootAs(batch)
            if parsed.BodyType() == wire.Body.RequestErrorBody:
                error = wire.RequestErrorBody()
                error.Init(parsed.Body().Bytes, parsed.Body().Pos)
                self.refusals.append(error.Error().Code())
                continue
            assert parsed.BodyType() == wire.Body.EventBatch
            events = wire.EventBatch()
            events.Init(parsed.Body().Bytes, parsed.Body().Pos)
            for index in range(events.EventsLength()):
                item = events.Events(index)
                self.events.append((item.EventType(), item.Event()))

    def wait_for(self, done, timeout=20.0):
        """Drains at each wake until done() is true."""
        wakes = -1
        while True:
            self.drain()
            if done():
                return True
            if not self.waker.wait_for(lambda: self.waker.wakes != wakes, timeout):
                return False
            wakes = self.waker.wakes

    def has(self, event_type):
        return any(kind == event_type for kind, _ in self.events)

    def row_count(self):
        """Waits for the load to finish, then fetches the log's rows."""
        assert self.wait_for(lambda: self.has(wire.Event.LoadFinished))
        self.engine.post(fetch_rows(10000))
        assert self.wait_for(lambda: self.has(wire.Event.RowsReady))
        table = [table for kind, table in self.events if kind == wire.Event.RowsReady][-1]
        rows = wire.RowsReady()
        rows.Init(table.Bytes, table.Pos)
        return rows.RowCount(), rows.Rows(0).Line().decode()


class EngineTest(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self.folder.name)
        self.viewers = []

    def tearDown(self):
        for viewer in self.viewers:
            viewer.engine.close()
        self.folder.cleanup()

    def viewer(self, files, **options):
        viewer = Viewer(files, **options)
        self.viewers.append(viewer)
        return viewer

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

        viewer = self.viewer(files, cache_folder=str(self.root / "caches"))
        viewer.engine.post(open_files(["T1/a.log", "T1/b.log"]))
        count, first = viewer.row_count()
        viewer.engine.close()

        self.assertEqual(count, 500)
        self.assertIn("a 0", first)
        self.assertEqual(asked, ["T1/b.log"])
        self.assertGreater(viewer.waker.wakes, 0)
        self.assertFalse(viewer.has(wire.Event.EngineError))

        # Opened again: the caches are read, and no log is asked for.
        again = ivlogcat.VirtualFileSystem()
        again.on_open(lambda name: self.fail(f"{name} was asked for"))
        again.add("T1/a.log", str(self.root / "gone-a.log"), "T1:a")
        again.add("T1/b.log", str(self.root / "gone-b.log"), "T1:b")
        reopened = self.viewer(again, cache_folder=str(self.root / "caches"))
        reopened.engine.post(open_files(["T1/a.log", "T1/b.log"]))
        self.assertEqual(reopened.row_count()[0], 500)

    def test_a_file_added_after_the_engine_started_is_served(self):
        files = ivlogcat.VirtualFileSystem()
        viewer = self.viewer(files)
        (self.root / "late.log").write_text(log_lines("late", 50))
        files.add("T2/late.log", str(self.root / "late.log"), "T2:late")
        files.complete("T2/late.log")
        viewer.engine.post(open_files(["T2/late.log"]))
        self.assertEqual(viewer.row_count()[0], 50)

    def test_two_engines_serve_one_table(self):
        (self.root / "a.log").write_text(log_lines("a", 120))
        files = ivlogcat.VirtualFileSystem()
        files.add("T1/a.log", str(self.root / "a.log"), "T1:a")
        files.complete("T1/a.log")
        first = self.viewer(files)
        second = self.viewer(files)
        for viewer in (first, second):
            viewer.engine.post(open_files(["T1/a.log"]))
        self.assertEqual(first.row_count()[0], 120)
        self.assertEqual(second.row_count()[0], 120)

    def test_a_file_that_failed_is_reported_without_a_path(self):
        files = ivlogcat.VirtualFileSystem()
        files.add("T1/a.log", str(self.root / "never.log"), "T1:a")
        files.fail("T1/a.log", "the log could not be got")
        viewer = self.viewer(files)
        viewer.engine.post(open_files(["T1/a.log"]))
        self.assertTrue(viewer.wait_for(lambda: viewer.has(wire.Event.EngineError)))
        errors = [table for kind, table in viewer.events if kind == wire.Event.EngineError]
        error = wire.EngineError()
        error.Init(errors[0].Bytes, errors[0].Pos)
        text = error.Error().Message().decode()
        self.assertIn("the log could not be got", text)
        self.assertNotIn(str(self.root), text)

    def test_a_refused_request_comes_back_through_drain(self):
        viewer = self.viewer(ivlogcat.VirtualFileSystem())
        viewer.engine.post(fetch_rows(0))
        viewer.engine.post(b"not a message")
        self.assertTrue(viewer.wait_for(lambda: len(viewer.refusals) == 2))
        self.assertEqual(viewer.refusals[0], wire.ErrorCode.InvalidArgument)

    def test_closing_while_a_log_is_waited_for(self):
        files = ivlogcat.VirtualFileSystem()
        asked = threading.Event()
        files.on_open(lambda name: asked.set())
        files.add("T1/a.log", str(self.root / "never.log"), "T1:a")
        viewer = self.viewer(files)
        viewer.engine.post(open_files(["T1/a.log"]))
        self.assertTrue(asked.wait(20))
        viewer.engine.close()  # gives up the wait, and does not hang
        with self.assertRaises(ValueError):
            viewer.engine.drain()
        with self.assertRaises(ValueError):
            viewer.engine.post(fetch_rows(1))
        viewer.engine.close()  # twice is no harm

    def test_the_timeout_of_the_files_ends_a_wait(self):
        files = ivlogcat.VirtualFileSystem(timeout=1)
        files.add("T1/a.log", str(self.root / "never.log"), "T1:a")
        viewer = self.viewer(files)
        viewer.engine.post(open_files(["T1/a.log"]))
        self.assertTrue(viewer.wait_for(lambda: viewer.has(wire.Event.EngineError)))

    def test_a_context_closes_the_engine(self):
        with ivlogcat.Engine(ivlogcat.VirtualFileSystem(), on_wake=lambda: None) as engine:
            process = engine._process
        self.assertIsNotNone(process.poll())
        self.assertEqual(process.returncode, 0)  # stdin ended: the program ends well


if __name__ == "__main__":
    unittest.main()
