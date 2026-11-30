import sys

import pytest

import evict_cache

pytestmark = pytest.mark.skipif(sys.platform != "darwin",
                                reason="evict_cache is only written for macOS")


def test_drops_a_file_that_was_just_written(tmp_path):
    path = tmp_path / "data.bin"
    path.write_bytes(b"x" * (8 << 20))

    size, before, after = evict_cache.evict(path)

    assert size == 8 << 20
    assert before > 0
    assert after == 0
    assert path.read_bytes() == b"x" * size  # still all there


def test_does_nothing_for_an_empty_file(tmp_path):
    path = tmp_path / "empty"
    path.touch()

    assert evict_cache.evict(path) == (0, 0, 0)
