"""An engine, in a process of its own, behind bytes.

The program iv_logcat_host holds the engine. This talks to it over its stdin and
stdout, in frames (see _frames.py), and is what a host calls. See "The Python
SDK on the program" in docs/features/remote-engine/DESIGN.md.
"""

from __future__ import annotations

import collections
import io
import logging
import math
import os
import pathlib
import subprocess
import sys
import threading
from typing import Callable, Optional, Sequence, Union

from . import _file_wire as file_wire
from . import _log as log_wire
from ._frames import Frame, FrameError, FrameKind, FrameParser, encode_frame
from ._virtual_files import VirtualFileSystem

_LOGGER = logging.getLogger("ivlogcat.engine")
_STDERR_LOGGER = logging.getLogger("ivlogcat.engine.stderr")

READ_BYTES = 1024 * 1024
STDERR_TAIL_LINES = 20
# How long the program has to stop after its stdin is closed.
CLOSE_WAIT_SECONDS = 10.0

_PROGRAM_NAME = "iv_logcat_host.exe" if os.name == "nt" else "iv_logcat_host"

# The severities of log.fbs, as levels of Python's logging.
_LEVELS = {
    1: logging.CRITICAL,
    2: logging.ERROR,
    3: logging.WARNING,
    4: logging.INFO,
    5: logging.DEBUG,
    6: logging.DEBUG,
}
LOG_LEVELS = ("fatal", "error", "warning", "info", "debug", "verbose")


class EngineError(Exception):
    """The program could not start, or has ended, or sent what it must not."""


def find_program(program: Union[None, str, "os.PathLike[str]", Sequence[str]]) -> list[str]:
    """The words that start the program: the argument, else the variable
    IV_ENGINE_PROGRAM, else the program in the package."""
    if program is not None:
        if isinstance(program, (str, os.PathLike)):
            return [os.fspath(program)]
        return [os.fspath(word) for word in program]
    named = os.environ.get("IV_ENGINE_PROGRAM")
    if named:
        return [named]
    packaged = pathlib.Path(__file__).resolve().parent / "bin" / _PROGRAM_NAME
    if packaged.is_file():
        return [str(packaged)]
    raise EngineError(
        f"the program {_PROGRAM_NAME} is not in the package: give `program`, or set "
        "IV_ENGINE_PROGRAM"
    )


def _program_level(logger: logging.Logger) -> str:
    """What the program must send, for the logger as it is set now."""
    level = logger.getEffectiveLevel()
    if level >= logging.CRITICAL:
        return "fatal"
    if level >= logging.ERROR:
        return "error"
    if level >= logging.WARNING:
        return "warning"
    if level >= logging.INFO:
        return "info"
    return "debug"


class Engine:
    """One engine, behind bytes.

    What a viewer sends goes to `post`, and what `drain` gives goes to the
    viewer. `on_wake` is called when `drain` has something after it had none,
    and once more if the engine's process ends: a host drains until it gets
    None each time it wakes. It is called on the thread that reads the engine,
    and must not block for long.

        files = ivlogcat.VirtualFileSystem()
        engine = ivlogcat.Engine(files, on_wake=wake, cache_folder="/data/caches")

    The engine is a process, which ends when `close` is called, and when the
    host's process ends. `cache_folder` is where the files of `files` are
    cached; `threads` is how many an engine uses. `program` is the path of
    iv_logcat_host, or a list of words that start it; None finds it in the package.
    `log_level` is one of LOG_LEVELS, and None takes the level of the logger
    "ivlogcat.engine" as it is now.
    """

    def __init__(
        self,
        files: VirtualFileSystem,
        on_wake: Callable[[], None],
        cache_folder: Union[None, str, "os.PathLike[str]"] = None,
        threads: int = 4,
        program: Union[None, str, "os.PathLike[str]", Sequence[str]] = None,
        log_level: Optional[str] = None,
        close_wait: float = CLOSE_WAIT_SECONDS,
    ) -> None:
        self._files = files
        self._on_wake = on_wake
        self._close_wait = close_wait
        self._lock = threading.Lock()  # the queue and the state
        self._write_lock = threading.Lock()  # one writer at a time
        self._queue: collections.deque[bytes] = collections.deque()
        self._closing = False
        self._failure: Optional[str] = None
        self._stderr_tail: collections.deque[str] = collections.deque(
            maxlen=STDERR_TAIL_LINES
        )

        level = log_level if log_level is not None else _program_level(_LOGGER)
        if level not in LOG_LEVELS:
            raise ValueError(f"log_level is one of {', '.join(LOG_LEVELS)}")
        words = find_program(program)
        words += ["--threads", str(int(threads)), "--log-level", level]
        if cache_folder is not None:
            words += ["--cache-folder", os.fspath(cache_folder)]
        if files.timeout is not None:
            words += ["--open-timeout", str(max(1, math.ceil(files.timeout)))]
        try:
            self._process = subprocess.Popen(
                words,
                stdin=subprocess.PIPE,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                bufsize=0,
            )
        except OSError as error:
            raise EngineError(f"cannot start the program {words[0]}: {error}") from error
        assert self._process.stdin and self._process.stdout and self._process.stderr
        self._stdin = self._process.stdin
        self._stdout = self._process.stdout
        self._stderr = io.BufferedReader(self._process.stderr)
        self._stdout_thread = threading.Thread(
            target=self._read_stdout, name="ivlogcat-stdout", daemon=True
        )
        self._stderr_thread = threading.Thread(
            target=self._read_stderr, name="ivlogcat-stderr", daemon=True
        )
        self._stdout_thread.start()
        self._stderr_thread.start()
        files._attach(self)

    def __enter__(self) -> "Engine":
        return self

    def __exit__(self, *_exception: object) -> None:
        self.close()

    def post(self, request: bytes) -> None:
        """What a viewer sent. A request that is refused is answered through
        `drain`, in order with the events: it is not answered here.

        Raises ValueError if the engine is closed, and EngineError if its
        process has ended."""
        self._write(FrameKind.ENGINE_MESSAGE, bytes(request))

    def drain(self) -> Optional[bytes]:
        """The next batch of events, or the answer to a refused request, as
        bytes for the viewer. None if there is none.

        Raises ValueError if the engine is closed. If its process ended, it
        gives what was queued first, then raises EngineError."""
        with self._lock:
            if self._closing:
                raise ValueError("the engine is closed")
            if self._queue:
                return self._queue.popleft()
            if self._failure is not None:
                raise EngineError(self._failure)
        return None

    def close(self) -> None:
        """Stops the engine and its process. A log it waits for is given up."""
        with self._lock:
            if self._closing:
                return
            self._closing = True
            self._queue.clear()
        with self._write_lock:
            try:
                self._stdin.close()
            except OSError:
                pass
        try:
            self._process.wait(self._close_wait)
        except subprocess.TimeoutExpired:
            self._process.kill()
            self._process.wait()
        self._join()
        self._files._detach(self)

    # What the files of the host call.

    def send_files(self, message: file_wire.FileMessage) -> None:
        """A change of the files. The engine that has failed is not told."""
        try:
            self._write(FrameKind.VIRTUAL_FILE_MESSAGE, file_wire.encode(message))
        except (EngineError, ValueError):
            pass

    # Writing.

    def _write(self, kind: FrameKind, payload: bytes) -> None:
        frame = memoryview(encode_frame(kind, payload))
        with self._write_lock:
            with self._lock:
                if self._closing:
                    raise ValueError("the engine is closed")
                if self._failure is not None:
                    raise EngineError(self._failure)
            try:
                while frame:
                    frame = frame[self._stdin.write(frame) :]
            except (OSError, ValueError) as error:
                with self._lock:
                    why = self._failure
                raise EngineError(
                    why or f"the pipe to the program broke: {error}"
                ) from error

    # Reading.

    def _read_stdout(self) -> None:
        parser = FrameParser()
        why: Optional[str] = None
        try:
            while True:
                chunk = os.read(self._stdout.fileno(), READ_BYTES)
                if not chunk:
                    if parser.mid_frame():
                        why = "the output of the program ended in the middle of a frame"
                    break
                parser.feed(chunk)
                while (frame := parser.next()) is not None:
                    self._on_frame(frame)
        except FrameError as error:
            why = f"the program sent what it must not: {error}"
        except OSError as error:
            if not self._closing:
                why = f"the output of the program cannot be read: {error}"
        try:
            self._stdout.close()
        except OSError:
            pass
        self._finish(why)

    def _on_frame(self, frame: Frame) -> None:
        if frame.kind == FrameKind.ENGINE_MESSAGE:
            with self._lock:
                if self._closing:
                    return
                was_empty = not self._queue
                self._queue.append(frame.payload)
            if was_empty:
                self._wake()
        elif frame.kind == FrameKind.VIRTUAL_FILE_MESSAGE:
            message = file_wire.decode(frame.payload)
            if not isinstance(message, file_wire.FileWanted):
                raise FrameError("a message about files that only the host may send")
            self._files._wanted(message.name)
        elif frame.kind == FrameKind.LOG_MESSAGE:
            self._log(log_wire.decode(frame.payload))
        else:
            _LOGGER.warning("a frame of kind %d from the program was skipped", frame.kind)

    @staticmethod
    def _log(record: log_wire.LogRecord) -> None:
        if record.dropped:
            _LOGGER.warning(
                "%d records of the program's log were dropped", record.dropped
            )
        level = _LEVELS.get(record.severity, logging.WARNING)
        if not _LOGGER.isEnabledFor(level):
            return
        made = logging.LogRecord(
            _LOGGER.name, level, "", 0, "%s", (record.text,), None
        )
        made.created = record.time_ms / 1000.0
        made.msecs = record.time_ms % 1000
        _LOGGER.handle(made)

    def _read_stderr(self) -> None:
        try:
            for raw in iter(self._stderr.readline, b""):
                line = raw.decode("utf-8", errors="replace").rstrip("\r\n")
                self._stderr_tail.append(line)
                _STDERR_LOGGER.error("%s", line)
        except (OSError, ValueError):
            pass
        finally:
            try:
                self._stderr.close()
            except OSError:
                pass

    def _finish(self, why: Optional[str]) -> None:
        """The output of the program ended, or was wrong."""
        if why is not None:
            self._process.kill()
        try:
            code = self._process.wait(self._close_wait)
        except subprocess.TimeoutExpired:
            self._process.kill()
            code = self._process.wait()
        self._stderr_thread.join(self._close_wait)
        self._files._detach(self)
        with self._lock:
            if self._closing or self._failure is not None:
                return
            if why is None:
                why = f"the program ended with exit code {code}"
            tail = "\n".join(self._stderr_tail)
            self._failure = why + (f"\nits stderr:\n{tail}" if tail else "")
        self._wake()

    def _wake(self) -> None:
        try:
            self._on_wake()
        except Exception:
            _LOGGER.exception("on_wake raised")

    def _join(self) -> None:
        # close called on the reader's own thread, by a callback, cannot wait for it
        for thread in (self._stdout_thread, self._stderr_thread):
            if thread is not threading.current_thread():
                thread.join()
