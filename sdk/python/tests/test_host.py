"""The example host's own API: what it lists, and what it lets a page save."""

import asyncio
import io
import json
import pathlib
import sys
import tempfile
import unittest
import zipfile

import support  # noqa: F401  (puts the package of the build on the path)

# The example is put on the path by hand, as the tests run isolated.
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "examples"))

import host  # noqa: E402
from ivlogcat._file_wire import FileFailed  # noqa: E402


def log_zip(text):
    """A log's zip, as a ticket's zip holds: one file in it."""
    inner = io.BytesIO()
    with zipfile.ZipFile(inner, "w") as archive:
        archive.writestr("log.txt", text)
    return inner.getvalue()


class HostTest(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        root = pathlib.Path(self.folder.name)
        self.ticket = root / "android-logs.zip"
        with zipfile.ZipFile(self.ticket, "w") as archive:
            archive.writestr("android-logs/log01.zip", log_zip("one\n"))
            archive.writestr("android-logs/log02.zip", log_zip("two\n"))
            archive.writestr("android-logs/notes.txt", "not a log")
        self.tickets = host.Tickets(self.ticket, root / "work", delay=0)

    def tearDown(self):
        self.folder.cleanup()

    def ask(self, question):
        return host.answer(self.tickets, json.dumps(question))

    def test_lists_the_logs_of_the_ticket_and_no_other_folder(self):
        entries = self.ask({"list": "android-logs"})["entries"]
        self.assertEqual([e["name"] for e in entries],
                         ["android-logs/log01", "android-logs/log02"])
        self.assertTrue(all(not e["folder"] and e["size"] > 0 for e in entries))
        self.assertIn("error", self.ask({"list": "android-logs/.."}))
        self.assertIn("error", self.ask({"list": "other"}))

    def test_a_save_is_refused_for_names_that_were_not_listed(self):
        self.ask({"list": "android-logs"})
        for names in (["other/log01"], ["android-logs/../x"], ["../android-logs/log01"],
                      ["android-logs/log01", "android-logs/nope"], [], "log01", [1]):
            self.assertIn("error", self.ask({"save": names}), names)
        # A name is listed only once the ticket is: a page cannot guess ahead.
        fresh = host.Tickets(self.ticket, self.folder.name, delay=0)
        self.assertIn("error", host.answer(fresh, json.dumps({"save": ["android-logs/log01"]})))

    def test_a_save_gives_the_logs_in_the_order_asked_and_works_once(self):
        self.ask({"list": "android-logs"})
        url = self.ask({"save": ["android-logs/log02", "android-logs/log01"]})["url"]
        self.assertTrue(url.startswith(host.SAVE_PATH))
        token = url[len(host.SAVE_PATH):]

        async def run():
            self.tickets.loop = asyncio.get_running_loop()
            first = await self.tickets.joined(token)
            again = await self.tickets.joined(token)
            unknown = await self.tickets.joined("nope")
            return first, again, unknown

        first, again, unknown = asyncio.run(run())
        self.assertEqual(first, (b"two\none\n", "android-logs.log"))
        self.assertIsNone(again)
        self.assertIsNone(unknown)

    def test_a_save_of_one_log_has_its_name(self):
        self.ask({"list": "android-logs"})
        url = self.ask({"save": ["android-logs/log02"]})["url"]

        async def run():
            self.tickets.loop = asyncio.get_running_loop()
            return await self.tickets.joined(url[len(host.SAVE_PATH):])

        self.assertEqual(asyncio.run(run()), (b"two\n", "log02.log"))

    def test_a_question_that_is_not_one_is_an_error(self):
        self.assertIn("error", host.answer(self.tickets, "not json"))
        self.assertIn("error", self.ask({"what": 1}))
        self.assertIn("error", host.answer(self.tickets, "[1]"))


class Recorder:
    """What a VirtualFileSystem needs of an Engine: it keeps what it is told."""

    def __init__(self):
        self.sent = []

    def send_files(self, message):
        self.sent.append(message)


class FailureTextTest(unittest.TestCase):
    """What a viewer is told of a log that could not be got."""

    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self.folder.name)
        ticket = self.root / "android-logs.zip"
        with zipfile.ZipFile(ticket, "w") as archive:
            archive.writestr("android-logs/log01.zip", log_zip("one\n"))
        self.tickets = host.Tickets(ticket, self.root / "work", delay=0)
        self.tickets.open("android-logs")
        self.recorder = Recorder()
        self.tickets.files._attach(self.recorder)

    def tearDown(self):
        self.folder.cleanup()

    def failure_of(self, error):
        """The text the engines are told, when getting the log raises `error`."""

        def unpack(name):
            raise error

        self.tickets.unpack = unpack
        name = "android-logs/log01"

        async def run():
            self.tickets.loop = asyncio.get_running_loop()
            self.tickets.start_getting(name)
            await self.tickets.getting[name]

        asyncio.run(run())
        failed = [m for m in self.recorder.sent if isinstance(m, FileFailed)]
        return failed[0].why

    def test_an_error_of_the_machine_names_no_path(self):
        with self.assertLogs("host", "ERROR"):  # the real error is logged
            why = self.failure_of(FileNotFoundError(2, "No such file", "/secret/work/log01.log"))
        self.assertNotIn("/secret", why)
        self.assertEqual(why, "the log could not be got")

    def test_a_text_of_the_host_goes_as_it_is(self):
        self.assertEqual(self.failure_of(ValueError("log01 holds no log")), "log01 holds no log")
