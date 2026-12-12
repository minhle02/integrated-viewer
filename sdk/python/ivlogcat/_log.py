"""A record of the program's log, as log.fbs has it."""

from __future__ import annotations

from typing import NamedTuple

import flatbuffers
import flatbuffers.util

from iv.host.fb import LogRecord as _LogRecord

from ._frames import FrameError

_IDENTIFIER = b"IVLG"


class LogRecord(NamedTuple):
    severity: int  # 1 fatal, 2 error, 3 warning, 4 info, 5 debug, 6 verbose
    time_ms: int  # since 1970, UTC
    text: str
    dropped: int  # records lost just before this one


def decode(payload: bytes) -> LogRecord:
    """Raises FrameError for bytes that are not a record."""
    try:
        if not flatbuffers.util.BufferHasIdentifier(payload, 0, _IDENTIFIER):
            raise FrameError("not a record of the log")
        record = _LogRecord.LogRecord.GetRootAs(payload, 0)
        text = record.Text()
        if text is None:
            raise FrameError("a record of the log has no text")
        return LogRecord(
            record.Severity(),
            record.TimeMs(),
            bytes(text).decode("utf-8", errors="replace"),
            record.Dropped(),
        )
    except FrameError:
        raise
    except Exception as error:
        raise FrameError(f"not a record of the log: {error}") from error
