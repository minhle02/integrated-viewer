"""The example host's own API: what it lists, and what it lets a page save."""

import asyncio
import io
import json
import os
import pathlib
import sys
import tempfile
import unittest
import zipfile

# Run isolated, so the package of the build, and the example, are put on the
# path by hand.
sys.path.insert(0, os.environ["IV_PY_PACKAGE"])
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "examples"))

import host  # noqa: E402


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
        self.assertEqual(first, b"two\none\n")
        self.assertIsNone(again)
        self.assertIsNone(unknown)

    def test_a_question_that_is_not_one_is_an_error(self):
        self.assertIn("error", host.answer(self.tickets, "not json"))
        self.assertIn("error", self.ask({"what": 1}))
        self.assertIn("error", host.answer(self.tickets, "[1]"))
