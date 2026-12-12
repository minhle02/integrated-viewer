"""The host's table of files, with an engine that only records what it is sent."""

import threading
import unittest

import support  # noqa: F401
import ivlogcat
from ivlogcat import _file_wire as w


class RecordingEngine:
    """What VirtualFileSystem needs of an Engine."""

    def __init__(self):
        self.sent = []

    def send_files(self, message):
        self.sent.append(message)


class VirtualFileSystemTest(unittest.TestCase):
    def test_a_change_goes_to_each_attached_engine_in_order(self):
        files = ivlogcat.VirtualFileSystem()
        first, second = RecordingEngine(), RecordingEngine()
        files._attach(first)
        files.add("T1/a", "/disk/a", "id-a")
        files._attach(second)
        files.complete("T1/a")
        files.add("T1/b", "/disk/b", "id-b")
        files.fail("T1/b", "bad")
        files.remove("T1/a")
        self.assertEqual(
            first.sent,
            [
                w.FileAdded("T1/a", "/disk/a", "id-a"),
                w.FileCompleted("T1/a"),
                w.FileAdded("T1/b", "/disk/b", "id-b"),
                w.FileFailed("T1/b", "bad"),
                w.FileRemoved("T1/a"),
            ],
        )
        # The second was told of what was there, and then of what changed.
        self.assertEqual(
            second.sent,
            [
                w.FileAdded("T1/a", "/disk/a", "id-a"),
                *first.sent[1:],
            ],
        )

    def test_an_engine_that_attaches_late_is_told_of_each_state(self):
        files = ivlogcat.VirtualFileSystem()
        files.add("done", "/d", "i1")
        files.add("failed", "/f", "i2")
        files.add("pending", "/p", "i3")
        files.complete("done")
        files.fail("failed", "why")
        late = RecordingEngine()
        files._attach(late)
        self.assertEqual(
            late.sent,
            [
                w.FileAdded("done", "/d", "i1"),
                w.FileCompleted("done"),
                w.FileAdded("failed", "/f", "i2"),
                w.FileFailed("failed", "why"),
                w.FileAdded("pending", "/p", "i3"),
            ],
        )

    def test_a_detached_engine_is_told_no_more(self):
        files = ivlogcat.VirtualFileSystem()
        engine = RecordingEngine()
        files._attach(engine)
        files._detach(engine)
        files._detach(engine)  # twice is no harm
        files.add("a", "/a", "i")
        self.assertEqual(engine.sent, [])

    def test_a_name_that_is_not_served_gives_false_and_sends_nothing(self):
        files = ivlogcat.VirtualFileSystem()
        engine = RecordingEngine()
        files._attach(engine)
        self.assertFalse(files.complete("none"))
        self.assertFalse(files.fail("none", "x"))
        self.assertFalse(files.remove("none"))
        self.assertEqual(engine.sent, [])
        with self.assertRaises(KeyError):
            files.identity("none")

    def test_the_identity_is_the_one_given_and_adding_again_starts_over(self):
        files = ivlogcat.VirtualFileSystem()
        engine = RecordingEngine()
        files.add("a", "/a", "one")
        files.complete("a")
        files.add("a", "/a", "two")
        self.assertEqual(files.identity("a"), "two")
        files._attach(engine)
        self.assertEqual(engine.sent, [w.FileAdded("a", "/a", "two")])

    def test_wanted_asks_the_host_only_for_a_file_that_is_pending(self):
        files = ivlogcat.VirtualFileSystem()
        asked = []
        files.on_open(asked.append)
        files.add("pending", "/p", "i")
        files.add("done", "/d", "i")
        files.complete("done")
        files.add("failed", "/f", "i")
        files.fail("failed", "x")
        for name in ("pending", "done", "failed", "unknown", "pending"):
            files._wanted(name)
        self.assertEqual(asked, ["pending", "pending"])

    def test_the_host_is_asked_with_no_lock_held(self):
        files = ivlogcat.VirtualFileSystem()
        files.add("a", "/a", "i")
        inside = []

        def on_open(name):
            # A host may complete the file at once, on this thread.
            inside.append(files.complete(name))

        files.on_open(on_open)
        done = threading.Thread(target=files._wanted, args=("a",))
        done.start()
        done.join(5)
        self.assertFalse(done.is_alive(), "on_open could not call the table")
        self.assertEqual(inside, [True])

    def test_an_error_of_the_host_does_not_reach_the_engine(self):
        files = ivlogcat.VirtualFileSystem()
        files.add("a", "/a", "i")
        files.on_open(lambda name: 1 / 0)
        with self.assertLogs("ivlogcat", "ERROR"):
            files._wanted("a")

    def test_a_path_may_be_a_path_object(self):
        import pathlib

        files = ivlogcat.VirtualFileSystem()
        engine = RecordingEngine()
        files._attach(engine)
        files.add("a", pathlib.PurePath("/disk") / "a", "i")
        self.assertEqual(engine.sent[0].disk_path, str(pathlib.PurePath("/disk") / "a"))


if __name__ == "__main__":
    unittest.main()
