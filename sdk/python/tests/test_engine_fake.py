"""The Engine against a program that is not iv_logcat_host: what a real one rarely does."""

import logging
import os
import sys
import time
import unittest

import support
from support import Waker, fake

import ivlogcat
from ivlogcat import _file_wire as w

TIMEOUT = 20.0


def engine_of(mode, files=None, **options):
    waker = Waker()
    options.setdefault("close_wait", 5.0)
    engine = ivlogcat.Engine(
        files or ivlogcat.VirtualFileSystem(), waker, program=fake(mode), **options
    )
    return engine, waker


class FakeProgramTest(unittest.TestCase):
    def setUp(self):
        self.engines = []

    def tearDown(self):
        for engine in self.engines:
            engine.close()

    def start(self, mode, **options):
        engine, waker = engine_of(mode, **options)
        self.engines.append(engine)
        return engine, waker

    def drain_all(self, engine):
        got = []
        while (batch := engine.drain()) is not None:
            got.append(batch)
        return got

    def test_a_program_that_dies_gives_what_it_sent_then_an_error(self):
        engine, waker = self.start("die")
        self.assertTrue(waker.wait_for(lambda: waker.wakes >= 2, TIMEOUT))
        self.assertEqual(engine.drain(), b"last words")
        with self.assertRaises(ivlogcat.EngineError) as caught:
            engine.drain()
        self.assertIn("exit code 3", str(caught.exception))
        self.assertIn("boom", str(caught.exception))
        with self.assertRaises(ivlogcat.EngineError):
            engine.post(b"anything")
        with self.assertRaises(ivlogcat.EngineError):
            engine.drain()  # and again

    def test_a_length_that_is_garbage_fails_the_engine(self):
        engine, waker = self.start("garbage")
        self.assertTrue(waker.wait_for(lambda: waker.wakes >= 1, TIMEOUT))
        with self.assertRaises(ivlogcat.EngineError) as caught:
            engine.drain()
        self.assertIn("too long", str(caught.exception))

    def test_an_output_that_ends_in_a_frame_fails_the_engine(self):
        engine, waker = self.start("cut")
        self.assertTrue(waker.wait_for(lambda: waker.wakes >= 1, TIMEOUT))
        with self.assertRaises(ivlogcat.EngineError) as caught:
            engine.drain()
        self.assertIn("middle of a frame", str(caught.exception))

    def test_a_message_about_files_that_is_wrong_fails_the_engine(self):
        for mode in ("wrong_files", "host_only_message"):
            engine, waker = self.start(mode)
            self.assertTrue(waker.wait_for(lambda: waker.wakes >= 1, TIMEOUT), mode)
            with self.assertRaises(ivlogcat.EngineError, msg=mode):
                engine.drain()

    def test_a_frame_of_a_kind_not_known_is_skipped_with_a_warning(self):
        with self.assertLogs("ivlogcat.engine", "WARNING") as logs:
            engine, waker = self.start("unknown_kind")
            self.assertTrue(waker.wait_for(lambda: waker.wakes >= 1, TIMEOUT))
        self.assertEqual(engine.drain(), b"after")
        self.assertIn("kind 9", logs.output[0])

    def test_stderr_is_read_so_that_a_full_pipe_does_not_stop_the_program(self):
        with self.assertLogs("ivlogcat.engine.stderr", "ERROR") as logs:
            engine, waker = self.start("stderr_flood")
            self.assertTrue(waker.wait_for(lambda: waker.wakes >= 1, TIMEOUT))
            engine.close()  # joins the reader of stderr: all of it is logged
        self.assertTrue(any(line.endswith("the last line") for line in logs.output))

    def test_logs_reach_the_logger_with_level_time_and_drops(self):
        with self.assertLogs("ivlogcat.engine", "DEBUG") as logs:
            engine, waker = self.start("logs", log_level="debug")
            self.assertTrue(waker.wait_for(lambda: waker.wakes >= 1, TIMEOUT))
            self.assertEqual(engine.drain(), b"sent")  # sent after both records
        records = logs.records
        self.assertEqual(
            [(r.levelno, r.getMessage()) for r in records],
            [
                (logging.ERROR, "the first"),
                (logging.WARNING, "4 records of the program's log were dropped"),
                (logging.DEBUG, "the second"),
            ],
        )
        self.assertAlmostEqual(records[0].created, 1_765_000_000.123, places=3)

    def test_the_level_of_the_logger_is_what_the_program_is_asked_for(self):
        logger = logging.getLogger("ivlogcat.engine")
        before = logger.level
        try:
            for level, word in ((logging.ERROR, "error"), (logging.INFO, "info"),
                                (logging.DEBUG, "debug"), (logging.CRITICAL, "fatal")):
                logger.setLevel(level)
                engine, waker = self.start("args")
                self.assertTrue(waker.wait_for(lambda: waker.wakes >= 1, TIMEOUT))
                self.assertIn(f"--log-level {word}", engine.drain().decode())
        finally:
            logger.setLevel(before)

    def test_the_options_of_the_program_come_from_the_arguments(self):
        files = ivlogcat.VirtualFileSystem(timeout=1.2)
        engine, waker = self.start("args", files=files, threads=6, cache_folder="/c d")
        self.assertTrue(waker.wait_for(lambda: waker.wakes >= 1, TIMEOUT))
        self.assertEqual(
            engine.drain().decode(),
            "--threads 6 --log-level warning --cache-folder /c d --open-timeout 2",
        )

    def test_it_never_asks_the_program_to_open_paths(self):
        engine, waker = self.start("args")
        self.assertTrue(waker.wait_for(lambda: waker.wakes >= 1, TIMEOUT))
        self.assertNotIn("--open-paths", engine.drain().decode())

    def test_a_program_that_does_not_end_is_killed_by_close(self):
        engine, waker = self.start("hang", close_wait=0.5)
        self.assertTrue(waker.wait_for(lambda: waker.wakes >= 1, TIMEOUT))
        started = time.monotonic()
        engine.close()
        self.assertLess(time.monotonic() - started, 10)
        self.assertIsNotNone(engine._process.poll())

    def test_a_program_that_is_not_there_is_an_error_at_once(self):
        with self.assertRaises(ivlogcat.EngineError):
            ivlogcat.Engine(
                ivlogcat.VirtualFileSystem(), lambda: None, program="/no/such/iv_logcat_host"
            )

    def test_the_program_is_looked_for_in_the_variable_then_the_package(self):
        from ivlogcat._engine import find_program

        saved = os.environ.get("IV_ENGINE_PROGRAM")
        try:
            os.environ["IV_ENGINE_PROGRAM"] = "/from/the/variable"
            self.assertEqual(find_program(None), ["/from/the/variable"])
            self.assertEqual(find_program("/given"), ["/given"])
            self.assertEqual(find_program(["a", "b"]), ["a", "b"])
            del os.environ["IV_ENGINE_PROGRAM"]
            self.assertTrue(find_program(None)[0].endswith(("iv_logcat_host", "iv_logcat_host.exe")))
        finally:
            if saved is not None:
                os.environ["IV_ENGINE_PROGRAM"] = saved

    def test_a_wrong_log_level_is_refused_before_a_process_starts(self):
        with self.assertRaises(ValueError):
            ivlogcat.Engine(ivlogcat.VirtualFileSystem(), lambda: None,
                            program=fake("echo"), log_level="loud")

    def test_the_files_and_posts_arrive_in_the_order_they_were_made(self):
        files = ivlogcat.VirtualFileSystem()
        files.add("before", "/b", "i1")
        files.complete("before")
        engine, waker = self.start("echo", files=files)
        files.add("after", "/a", "i2")
        engine.post(b"request")
        files.fail("after", "why")
        self.assertTrue(waker.wait_for(lambda: waker.wakes >= 1, TIMEOUT))
        expected = [
            repr(w.FileAdded("before", "/b", "i1")).encode(),
            repr(w.FileCompleted("before")).encode(),
            repr(w.FileAdded("after", "/a", "i2")).encode(),
            b"post:request",
            repr(w.FileFailed("after", "why")).encode(),
        ]
        got = []
        deadline = time.monotonic() + TIMEOUT
        while len(got) < len(expected) and time.monotonic() < deadline:
            got += self.drain_all(engine)
            time.sleep(0.01)
        self.assertEqual(got, expected)

    def test_a_file_the_program_wants_reaches_on_open_once_pending(self):
        files = ivlogcat.VirtualFileSystem()
        asked = []
        done = Waker()

        def on_open(name):
            asked.append(name)
            done()

        files.on_open(on_open)
        files.add("want/a", "/a", "i")
        files.add("want/b", "/b", "i")
        files.complete("want/b")
        engine, _ = self.start("echo", files=files)
        self.assertTrue(done.wait_for(lambda: done.wakes >= 1, TIMEOUT))
        time.sleep(0.2)
        self.assertEqual(asked, ["want/a"])  # b is complete: not asked for

    def test_many_posts_from_threads_are_never_cut_into_one_another(self):
        import threading

        engine, waker = self.start("echo")
        payloads = [bytes([n]) * 50_000 for n in range(8)]
        threads = [threading.Thread(target=engine.post, args=(p,)) for p in payloads]
        for thread in threads:
            thread.start()
        for thread in threads:
            thread.join()
        got = []
        deadline = time.monotonic() + TIMEOUT
        while len(got) < len(payloads) and time.monotonic() < deadline:
            got += self.drain_all(engine)
            time.sleep(0.01)
        self.assertEqual(sorted(got), sorted(b"post:" + p for p in payloads))

    def test_close_from_a_callback_does_not_wait_for_itself(self):
        holder = []
        waker = Waker()

        def on_wake():
            holder[0].close()
            waker()

        engine = ivlogcat.Engine(ivlogcat.VirtualFileSystem(), on_wake,
                                 program=fake("die"), close_wait=5.0)
        holder.append(engine)
        self.engines.append(engine)
        self.assertTrue(waker.wait_for(lambda: waker.wakes >= 1, TIMEOUT))

    def test_an_error_of_on_wake_does_not_stop_the_reader(self):
        calls = []

        def on_wake():
            calls.append(1)
            raise RuntimeError("the host's bug")

        with self.assertLogs("ivlogcat.engine", "ERROR"):
            engine = ivlogcat.Engine(ivlogcat.VirtualFileSystem(), on_wake,
                                     program=fake("die"), close_wait=5.0)
            self.engines.append(engine)
            deadline = time.monotonic() + TIMEOUT
            while len(calls) < 2 and time.monotonic() < deadline:
                time.sleep(0.01)
        self.assertGreaterEqual(len(calls), 2)  # the batch, then the end


if __name__ == "__main__":
    unittest.main()
