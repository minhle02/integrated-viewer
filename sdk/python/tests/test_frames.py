"""The frames of the pipes: found in a stream that comes in any pieces."""

import unittest
from unittest import mock

import support  # noqa: F401  (puts the package on the path)
from ivlogcat import _frames as frames
from ivlogcat._frames import (
    HEADER_BYTES,
    Frame,
    FrameError,
    FrameKind,
    FrameParser,
    encode_frame,
)


def parse_all(parser):
    frames = []
    while (frame := parser.next()) is not None:
        frames.append(frame)
    return frames


class FrameTest(unittest.TestCase):
    def test_a_frame_has_its_length_and_kind_first(self):
        self.assertEqual(encode_frame(FrameKind.ENGINE_MESSAGE, b"abc"), b"\x03\0\0\0\0abc")
        self.assertEqual(encode_frame(FrameKind.LOG_MESSAGE, b""), b"\0\0\0\0\x02")
        self.assertEqual(len(encode_frame(1, b"x")), HEADER_BYTES + 1)

    def test_the_stream_cut_at_any_byte_gives_the_same_frames(self):
        frames = [
            Frame(FrameKind.ENGINE_MESSAGE, b"one"),
            Frame(FrameKind.VIRTUAL_FILE_MESSAGE, b""),
            Frame(FrameKind.LOG_MESSAGE, bytes(range(256)) * 3),
        ]
        stream = b"".join(encode_frame(*frame) for frame in frames)
        for cut in range(len(stream) + 1):
            parser = FrameParser()
            parser.feed(stream[:cut])
            parser.feed(stream[cut:])
            self.assertEqual(parse_all(parser), frames, cut)
            self.assertFalse(parser.mid_frame())

    def test_one_byte_at_a_time(self):
        stream = encode_frame(0, b"abc") + encode_frame(1, b"de")
        parser = FrameParser()
        got = []
        for each in stream:
            parser.feed(bytes([each]))
            got += parse_all(parser)
        self.assertEqual(got, [Frame(0, b"abc"), Frame(1, b"de")])

    def test_many_frames_in_one_chunk(self):
        stream = b"".join(encode_frame(0, bytes([n])) for n in range(100))
        parser = FrameParser()
        parser.feed(stream)
        self.assertEqual([f.payload[0] for f in parse_all(parser)], list(range(100)))

    def test_a_large_payload_in_small_pieces(self):
        payload = bytes(n % 251 for n in range(4 * 1024 * 1024))
        stream = encode_frame(0, payload)
        parser = FrameParser()
        for at in range(0, len(stream), 1024):
            parser.feed(stream[at : at + 1024])
        self.assertEqual(parse_all(parser), [Frame(0, payload)])

    def test_a_kind_that_is_not_known_is_kept_for_the_reader_to_skip(self):
        parser = FrameParser()
        parser.feed(encode_frame(77, b"?"))
        self.assertEqual(parse_all(parser), [Frame(77, b"?")])

    def test_a_length_above_the_limit_is_an_error_that_stays(self):
        parser = FrameParser(max_payload=16)
        with self.assertRaises(FrameError):
            parser.feed(b"\xff\xff\xff\xff\0")
        with self.assertRaises(FrameError):
            parser.feed(b"more")

    def test_an_announced_length_reserves_nothing(self):
        parser = FrameParser()
        parser.feed(b"\xff\xff\xff\x0f\0" + b"x" * 10)  # 256 MiB - 1, 10 bytes came
        self.assertTrue(parser.mid_frame())
        self.assertIsNone(parser.next())

    def test_mid_frame_tells_a_stream_that_ended_in_a_frame(self):
        parser = FrameParser()
        self.assertFalse(parser.mid_frame())
        parser.feed(b"\x05\0")
        self.assertTrue(parser.mid_frame())
        parser.feed(b"\0\0\0abc")
        self.assertTrue(parser.mid_frame())
        parser.feed(b"de")
        self.assertFalse(parser.mid_frame())

    def test_a_payload_over_the_limit_is_not_encoded(self):
        with mock.patch.object(frames, "MAX_FRAME_BYTES", 8):
            self.assertEqual(len(encode_frame(0, b"x" * 8)), HEADER_BYTES + 8)
            with self.assertRaises(FrameError):
                encode_frame(0, b"x" * 9)


if __name__ == "__main__":
    unittest.main()
