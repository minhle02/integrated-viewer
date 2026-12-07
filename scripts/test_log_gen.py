"""Checks log_gen with its own reading of the files, not the generator's code."""

import json
import re
import zlib

import pytest

import log_gen

THREADTIME = re.compile(
    r"(?P<time>(\d{4}-)?\d\d-\d\d \d\d:\d\d:\d\d\.\d{3}) +(?P<pid>\d+) +"
    r"(?P<tid>\d+) (?P<level>[VDIWEF]) (?P<tag>.*?) *: (?P<message>.*)")
MARKER = re.compile(r"(?P<body>.*) @(?P<file>\d+):(?P<line>\d+)#(?P<crc>\w{8})")

SIZE = 2 * 1024 * 1024
FILES = 4


@pytest.fixture(scope="module")
def logs(tmp_path_factory):
    folder = tmp_path_factory.mktemp("logs") / "out"
    return folder, log_gen.generate(folder, SIZE, FILES)


def lines_of(path):
    content = path.read_bytes()
    assert content.endswith(b"\n")
    return content.decode("ascii").split("\n")[:-1]


def test_manifest_matches_the_files(logs):
    folder, manifest = logs
    names = sorted(path.name for path in folder.glob("*.log"))

    assert names == [entry["name"] for entry in manifest["files"]]
    for entry in manifest["files"]:
        lines = lines_of(folder / entry["name"])
        assert entry["lines"] == len(lines)
        # Every line is a row, and some of them are not logcat.
        assert entry["rows"] == entry["lines"]
        assert entry["bytes"] == (folder / entry["name"]).stat().st_size
        assert 0 < sum(1 for line in lines
                       if THREADTIME.fullmatch(line)) < entry["lines"]
    for key in ("lines", "rows", "bytes"):
        assert manifest[key] == sum(entry[key] for entry in manifest["files"])
    assert json.loads((folder / "manifest.json").read_text()) == manifest
    totals = dict(line.split() for line in
                  (folder / "totals.txt").read_text().splitlines())
    assert totals == {"files": str(FILES), "lines": str(manifest["lines"]),
                      "rows": str(manifest["rows"]),
                      "bytes": str(manifest["bytes"])}


def test_every_row_says_where_it_is_and_what_it_holds(logs):
    folder, manifest = logs
    for index, entry in enumerate(manifest["files"]):
        for number, line in enumerate(lines_of(folder / entry["name"])):
            row = THREADTIME.fullmatch(line)
            if not row:
                continue
            marker = MARKER.fullmatch(row["message"])
            assert marker, line
            assert (int(marker["file"]), int(marker["line"])) == (index, number)
            checked = "|".join([row["time"], row["pid"], row["tid"],
                                row["level"], row["tag"], marker["body"]])
            assert zlib.crc32(checked.encode()) == int(marker["crc"], 16), line


def test_size_and_line_length_are_about_what_was_asked(logs):
    _, manifest = logs

    assert SIZE <= manifest["bytes"] < SIZE + FILES * 8192
    assert 115 <= manifest["bytes"] / manifest["lines"] <= 155


def test_line_length_can_be_chosen(tmp_path):
    manifest = log_gen.generate(tmp_path / "out", SIZE, 1, line_length=300)

    assert 270 <= manifest["bytes"] / manifest["lines"] <= 330


def test_same_seed_gives_the_same_bytes(tmp_path):
    def content(folder, seed):
        log_gen.generate(tmp_path / folder, 100_000, 2, seed=seed)
        return [path.read_bytes()
                for path in sorted((tmp_path / folder).glob("*.log"))]

    first = content("a", 5)
    assert content("b", 5) == first
    assert content("c", 6) != first


def test_year_can_be_added(tmp_path):
    log_gen.generate(tmp_path / "out", 50_000, 1, with_year=True)

    rows = [THREADTIME.fullmatch(line)
            for line in lines_of(tmp_path / "out" / "000.log")]
    assert all(row["time"].startswith("2026-11-29 ") for row in rows if row)


def test_refuses_a_folder_with_something_in_it(tmp_path):
    (tmp_path / "keep.txt").write_text("mine")

    with pytest.raises(ValueError):
        log_gen.generate(tmp_path, 1000, 1)
    assert (tmp_path / "keep.txt").read_text() == "mine"


@pytest.mark.parametrize("text, size", [("700", 700), ("2K", 2048),
                                        ("3M", 3 << 20), ("10G", 10 << 30)])
def test_sizes_are_read(text, size):
    assert log_gen.parse_size(text) == size
