"""Checks how zstd_bench cuts blocks and that it measures what it reads."""

import zstd_bench


def test_blocks_end_at_line_ends():
    data = b"aaaa\nbbbb\ncccc\n"
    blocks = zstd_bench.split_blocks(data, 12)
    assert blocks == [b"aaaa\nbbbb\n", b"cccc\n"]


def test_a_line_longer_than_a_block_is_cut():
    data = b"x" * 10 + b"\n"
    blocks = zstd_bench.split_blocks(data, 4)
    assert b"".join(blocks) == data
    assert all(len(block) <= 4 for block in blocks)


def test_measure_counts_every_byte():
    data = b"12-06 00:03:18.043  4349  4349 V Tag: message\n" * 1000
    result = zstd_bench.measure(data, level=3, block_size=4096, repeat=2)
    assert result["raw_bytes"] == len(data)
    assert result["blocks"] == len(zstd_bench.split_blocks(data, 4096))
    assert 0 < result["packed_bytes"] < len(data)
    assert len(result["compress_ns"]) == 2
