"""The files a host serves, by name, and the programs that hold its engines.

The table is here, in Python. Each change is written to every Engine that is
attached, as a message about files, and an Engine that attaches later is told
of what is in the table. An engine asks for a file that is not complete with
FileWanted, which reaches on_open.
"""

from __future__ import annotations

import logging
import os
import threading
from typing import Callable, Optional, Union

from . import _file_wire as wire

_LOGGER = logging.getLogger("ivlogcat")

_PENDING = "pending"
_COMPLETE = "complete"
_FAILED = "failed"


class _Entry:
    def __init__(self, disk_path: str, identity: str) -> None:
        self.disk_path = disk_path
        self.identity = identity
        self.state = _PENDING
        self.why = ""


class VirtualFileSystem:
    """The logs a host serves, by name.

    The host adds each log with an identity, before it has the log, and says
    when the log is whole on disk. An engine opens a log only when its cache
    does not hold all of it: opening waits until the host completes the log,
    and on_open tells the host that one is wanted.

    A name is a relative path with '/' between its parts, and names one log for
    all the engines of the host: caches are kept by name. A host that serves
    several tickets puts the ticket in the name, as "T123/first.log".

    Any thread may call it. `timeout` is how long, in seconds, an open of a
    log waits for it, in whole seconds, and None waits for ever: a slow
    download is normal.
    """

    def __init__(self, timeout: Optional[float] = None) -> None:
        self.timeout = timeout
        self._lock = threading.Lock()
        self._entries: dict[str, _Entry] = {}
        self._engines: list = []  # of Engine: they have send_files
        self._on_open: Optional[Callable[[str], None]] = None

    def add(
        self,
        name: str,
        disk_path: Union[str, "os.PathLike[str]"],
        identity: str,
    ) -> None:
        """Serves a log, not complete yet. Adding a name again starts it over."""
        message = wire.FileAdded(name, os.fspath(disk_path), identity)
        with self._lock:
            self._entries[name] = _Entry(message.disk_path, identity)
            self._send(message)

    def complete(self, name: str) -> bool:
        """The log is whole at its path on disk, and will not change. False if
        the name is not served."""
        with self._lock:
            entry = self._entries.get(name)
            if entry is None:
                return False
            entry.state = _COMPLETE
            self._send(wire.FileCompleted(name))
            return True

    def fail(self, name: str, why: str) -> bool:
        """The log cannot be had. An open of it, waiting or later, fails with
        `why`, which a viewer sees: it must name no path of the host's disk."""
        with self._lock:
            entry = self._entries.get(name)
            if entry is None:
                return False
            entry.state = _FAILED
            entry.why = why
            self._send(wire.FileFailed(name, why))
            return True

    def remove(self, name: str) -> bool:
        """No longer served. An open of it that waits fails."""
        with self._lock:
            if self._entries.pop(name, None) is None:
                return False
            self._send(wire.FileRemoved(name))
            return True

    def on_open(self, callback: Callable[[str], None]) -> None:
        """Called with the name of a log that an engine opens while it is not
        complete. It is called on the thread that reads that engine's output,
        and must not block for long: hand the work to the host's own loop. Two
        engines may both ask for one log."""
        self._on_open = callback

    def identity(self, name: str) -> str:
        """The identity the host gave. Raises KeyError for a name not served."""
        with self._lock:
            entry = self._entries.get(name)
        if entry is None:
            raise KeyError(f"no file {name}")
        return entry.identity

    # What an Engine calls.

    def _attach(self, engine) -> None:
        """Tells the engine of each file, and sends it each change after."""
        with self._lock:
            for name, entry in self._entries.items():
                engine.send_files(wire.FileAdded(name, entry.disk_path, entry.identity))
                if entry.state == _COMPLETE:
                    engine.send_files(wire.FileCompleted(name))
                elif entry.state == _FAILED:
                    engine.send_files(wire.FileFailed(name, entry.why))
            self._engines.append(engine)

    def _detach(self, engine) -> None:
        with self._lock:
            if engine in self._engines:
                self._engines.remove(engine)

    def _wanted(self, name: str) -> None:
        """An engine waits for this file. A file that is complete, failed or not
        served is ignored: its message is on the way."""
        with self._lock:
            entry = self._entries.get(name)
            callback = self._on_open
            asked = entry is not None and entry.state == _PENDING
        if asked and callback is not None:
            try:
                callback(name)
            except Exception:
                _LOGGER.exception("on_open raised for %s", name)

    def _send(self, message: wire.FileMessage) -> None:
        """To each engine, with the lock held, so that the order is the order of
        the changes. The program always reads, so a write does not wait long."""
        for engine in self._engines:
            engine.send_files(message)
