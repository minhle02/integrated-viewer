"""Tests of pack.py: python3 -m unittest discover -s FOLDER_OF_THIS_FILE"""

import tempfile
import unittest
import zipfile
from pathlib import Path

import pack


class PackTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.plugin = self.root / "lab"
        (self.plugin / "bin").mkdir(parents=True)
        self.write("plugin.toml", 'name = "lab"\nentry_point = "main.lua"\n'
                   'files = ["main.lua"]\nassets = ["bin/run"]\n')
        self.write("main.lua", "print('hi')\n")
        self.write("bin/run", "#!/bin/sh\n")
        self.write("notes.txt", "not listed")

    def write(self, path, text):
        (self.plugin / path).write_text(text, encoding="utf-8", newline="")

    def test_the_pack_has_the_listed_files_and_the_run_bit(self):
        target = pack.pack(self.plugin, self.root / "dist")
        self.assertEqual(target.name, "lab.ivplugin")
        with zipfile.ZipFile(target) as archive:
            modes = {entry.filename: entry.external_attr >> 16
                     for entry in archive.infolist()}
        self.assertEqual(sorted(modes), ["bin/run", "main.lua", "plugin.toml"])
        self.assertEqual(modes["bin/run"], 0o100755)
        self.assertEqual(modes["main.lua"], 0o100644)

    def test_a_listed_file_that_is_not_there_stops_the_pack(self):
        (self.plugin / "main.lua").unlink()
        with self.assertRaisesRegex(pack.PackError, "main.lua"):
            pack.pack(self.plugin, self.root / "dist")


if __name__ == "__main__":
    unittest.main()
