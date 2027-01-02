"""The desktop helper of the example plugin remote-logs, against the example
host. Both need the package websockets: without it, the tests are skipped."""

import importlib.util
import pathlib
import socket
import struct
import subprocess
import sys
import tempfile
import time
import unittest
import urllib.request
import zipfile

import support
from test_host import log_zip

SDK = pathlib.Path(__file__).resolve().parents[2]
HOST = SDK / "python" / "examples" / "host.py"
HELPER = SDK / "lua" / "examples" / "remote-logs" / "bin" / "remote.py"


@unittest.skipUnless(importlib.util.find_spec("websockets"), "needs websockets")
class RemoteLogsTest(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = pathlib.Path(folder.name)
        ticket = self.root / "t1.zip"
        with zipfile.ZipFile(ticket, "w") as archive:
            archive.writestr("t1/a.zip", log_zip(support.log_lines("a", 3)))
            archive.writestr("t1/b.zip", log_zip(support.log_lines("b", 2)))
        with socket.socket() as probe:
            probe.bind(("localhost", 0))
            port = probe.getsockname()[1]
        self.server = f"http://localhost:{port}"
        # The host takes its package from the path that support made.
        self.host = subprocess.Popen(
            [sys.executable, "-u", "-c",
             f"import sys, runpy; sys.path[:0] = {sys.path!r}; "
             f"sys.argv = {[str(HOST), str(ticket), '--port', str(port), '--delay', '0']!r}; "
             f"runpy.run_path({str(HOST)!r}, run_name='__main__')"],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.addCleanup(self.stop)
        self.wait_for(port)

    def stop(self):
        self.host.kill()
        self.host.wait()

    def wait_for(self, port):
        end = time.monotonic() + 20
        while True:
            try:
                socket.create_connection(("localhost", port), 1).close()
                return
            except OSError:
                self.assertIsNone(self.host.poll(), "the host ended")
                self.assertLess(time.monotonic(), end, "the host did not start")
                time.sleep(0.05)

    def helper(self, *args):
        """The lines of a command."""
        done = subprocess.run([sys.executable, str(HELPER), *args],
                              capture_output=True, text=True, timeout=30)
        self.assertEqual(done.returncode, 0, done.stderr)
        return done.stdout.splitlines()

    def test_gives_the_names_or_the_error_of_the_host(self):
        self.assertEqual(self.helper("names", self.server, "t1"),
                         ["name t1/a", "name t1/b"])
        self.assertEqual(self.helper("names", self.server, "no"),
                         ["error no ticket no"])

    def test_gives_a_full_link(self):
        (line,) = self.helper("link", self.server, "t1")
        self.assertTrue(line.startswith(f"link {self.server}/remote/save/"), line)

    def test_downloads_all_logs_to_one_file(self):
        path = self.root / "out.log"
        lines = self.helper("download", self.server, "t1", str(path))
        self.assertEqual(lines[-1], "saved")
        self.assertEqual(path.read_text(),
                         support.log_lines("a", 3) + support.log_lines("b", 2))

    def test_downloads_one_log_with_its_name(self):
        path = self.root / "out.log"
        self.helper("download", self.server, "t1", str(path), "t1/b")
        self.assertEqual(path.read_text(), support.log_lines("b", 2))
        (line,) = self.helper("link", self.server, "t1", "t1/b")
        with urllib.request.urlopen(line.split(" ", 1)[1]) as response:
            self.assertEqual(response.headers.get_filename(), "b.log")

    def start_engine(self):
        engine = subprocess.Popen(
            [sys.executable, str(HELPER), "engine", self.server],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        for pipe in (engine.stdin, engine.stdout, engine.stderr):
            self.addCleanup(pipe.close)
        self.addCleanup(engine.wait)
        self.addCleanup(engine.kill)
        request = support.open_files(["t1/a", "t1/b"])
        engine.stdin.write(struct.pack("<I", len(request)) + request)
        engine.stdin.flush()
        length, = struct.unpack("<I", engine.stdout.read(4))
        self.assertEqual(engine.stdout.read(length)[4:8], b"IVLE")
        return engine

    def test_carries_the_messages_of_the_engine(self):
        engine = self.start_engine()
        engine.stdin.close()
        self.assertEqual(engine.wait(10), 0)

    def test_a_lost_host_ends_the_engine_with_the_reason(self):
        engine = self.start_engine()
        self.host.kill()
        self.assertEqual(engine.wait(10), 1)
        self.assertIn(b"the server closed the connection", engine.stderr.read())
