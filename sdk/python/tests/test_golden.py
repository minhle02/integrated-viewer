"""The golden frames: what the C++ codec wrote, read by this one."""

import os
import pathlib
import unittest

import support
from ivlogcat import _file_wire as files
from ivlogcat import _log as log
from ivlogcat._frames import Frame, FrameKind, FrameParser, encode_frame

wire = support.wire


def golden():
    path = pathlib.Path(os.environ["IV_TEST_DATA"]) / "host" / "frames.hex"
    lines = {}
    for line in path.read_text().splitlines():
        if line.startswith("#") or ": " not in line:
            continue
        label, hex_text = line.split(": ", 1)
        lines[label] = bytes.fromhex(hex_text)
    return lines


def frame_of(label):
    parser = FrameParser()
    parser.feed(golden()[label])
    frame = parser.next()
    assert frame is not None and parser.next() is None and not parser.mid_frame()
    return frame


class GoldenTest(unittest.TestCase):
    def test_the_engine_message_is_a_request(self):
        frame = frame_of("engine close session")
        self.assertEqual(frame.kind, FrameKind.ENGINE_MESSAGE)
        message = wire.Message.GetRootAs(frame.payload)
        self.assertEqual(message.BodyType(), wire.Body.RequestBody)

    def test_each_message_about_files_reads(self):
        expected = {
            "file added": files.FileAdded("T1/first.log", "/work/T1/first.log", "T1:00ff:1234"),
            "file completed": files.FileCompleted("T1/first.log"),
            "file failed": files.FileFailed("T1/first.log", "the zip is bad"),
            "file removed": files.FileRemoved("T1/first.log"),
            "file wanted": files.FileWanted("T1/first.log"),
        }
        for label, message in expected.items():
            frame = frame_of(label)
            self.assertEqual(frame.kind, FrameKind.VIRTUAL_FILE_MESSAGE, label)
            self.assertEqual(files.decode(frame.payload), message, label)

    def test_the_messages_of_streams_are_frames_of_their_own_kind(self):
        # The SDK has no use for them, but a program that streams writes them,
        # and a reader that is given them finds them whole, with their id.
        labels = [label for label in golden() if label.startswith("stream ")]
        self.assertGreaterEqual(len(labels), 7)
        for label in labels:
            frame = frame_of(label)
            self.assertEqual(frame.kind, FrameKind.STREAM_MESSAGE, label)
            self.assertEqual(frame.payload[4:8], b"IVST", label)

    def test_the_log_record_reads(self):
        frame = frame_of("log")
        self.assertEqual(frame.kind, FrameKind.LOG_MESSAGE)
        self.assertEqual(
            log.decode(frame.payload),
            log.LogRecord(3, 1_765_000_000_123, "[Main.cpp:12][main] started", 2),
        )

    def test_what_is_encoded_here_reads_here(self):
        for message in (
            files.FileAdded("로그/한글.log", "C:\\logs\\한글.log", "id"),
            files.FileCompleted("a"),
            files.FileFailed("a", "why"),
            files.FileRemoved("a"),
            files.FileWanted("a"),
        ):
            self.assertEqual(files.decode(files.encode(message)), message)

    def test_bytes_that_are_not_a_message_are_an_error(self):
        from ivlogcat._frames import FrameError

        good = files.encode(files.FileAdded("n", "/p", "i"))
        for bad in (b"", b"junk", good[:6], good[: len(good) // 2], frame_of("log").payload):
            with self.assertRaises(FrameError, msg=bad):
                files.decode(bad)
        with self.assertRaises(FrameError):
            log.decode(good)

    def test_a_changed_byte_never_does_more_than_an_error_or_a_message(self):
        from ivlogcat._frames import FrameError

        good = bytearray(files.encode(files.FileAdded("name", "/path", "identity")))
        for at in range(len(good)):
            for value in (0, 0xFF, good[at] ^ 0x55):
                changed = bytearray(good)
                changed[at] = value
                try:
                    files.decode(bytes(changed))
                except FrameError:
                    pass


if __name__ == "__main__":
    unittest.main()
