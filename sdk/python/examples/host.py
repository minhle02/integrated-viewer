"""An example host: serves the logs of a local zip to viewers over WebSocket.

A ticket here is a zip of logs, each a zip holding one log, as
android-logs.zip is: log01.zip, log02.zip, ... Some tickets have each log's zip
encrypted with AES-GCM instead: log01.zip.enc, ... The host lists the logs from the zip's directory at once,
so that the viewer can put them in order, and unpacks each only when an engine
asks for it, slowed down as a download would be.

    pip install websockets
    python host.py /path/to/android-logs.zip --port 8765

Each WebSocket connection is one viewer, with one engine. Binary messages are
the engine's, both ways. Text messages are this host's own API, as JSON, and
each is answered in the order it was asked:

    -> {"ticket": "android-logs"}      the ticket to open (the zip's name)
    <- {"names": ["android-logs/first-log", ...]}
    -> {"list": "android-logs"}        what is in a folder: only the ticket's
    <- {"entries": [{"name": "android-logs/first-log", "folder": false, "size": 1}]}
    -> {"save": ["android-logs/first-log", ...]}   these logs, as one download
    <- {"url": "/remote/save/<token>"}

Any message may be answered by {"error": "..."} instead. A save is a link that
the page fetches as a download: it answers a GET, over the same port, with the
logs one after another. Only names this host listed are saved, so a name that
is another ticket's, or a path, is refused. The example keeps the joined logs
in memory while it sends them; a host with large logs streams them instead.

An encrypted log is decrypted by Tickets.decrypt, which a real host gives its
own: how the key is had, and where the nonce and tag are, are its business.
This example has none, so such a log fails, and the engine reports it.
"""

import argparse
import asyncio
import http
import io
import json
import logging
import pathlib
import re
import shutil
import secrets
import tempfile
import zipfile

import ivlogcat

LOGGER = logging.getLogger("host")

# The logs a ticket's zip holds: a zip each, or one encrypted.
LOG_SUFFIXES = (".zip.enc", ".zip")

# Where a save is fetched from: the page's /remote, which reaches this host.
SAVE_PATH = "/remote/save/"


class Tickets:
    """The logs of the zips served, by name, and their getting."""

    def __init__(self, zip_path, work_folder, delay):
        self.zip_path = pathlib.Path(zip_path)
        self.work = pathlib.Path(work_folder)
        self.delay = delay
        self.files = ivlogcat.VirtualFileSystem()
        self.files.on_open(self.on_open)
        self.entries = {}  # name: the zip's entry of its log's zip
        self.sizes = {}  # name: that entry's size, which is of the log's zip
        self.saves = {}  # token: the names of a save that was asked for
        self.getting = {}  # name: its task
        self.loop = None

    def open(self, ticket):
        """Adds the ticket's logs, from the zip's directory alone."""
        if ticket != self.zip_path.stem:
            raise KeyError(f"no ticket {ticket}")
        names = []
        with zipfile.ZipFile(self.zip_path) as archive:
            for entry in archive.infolist():
                base = pathlib.PurePosixPath(entry.filename).name
                suffix = next((end for end in LOG_SUFFIXES if base.endswith(end)), None)
                if entry.is_dir() or suffix is None:
                    continue
                stem = base[: -len(suffix)]
                name = f"{ticket}/{stem}"
                if name not in self.entries:
                    self.entries[name] = entry.filename
                    self.sizes[name] = entry.file_size
                    self.files.add(
                        name,
                        str(self.work / ticket / f"{stem}.log"),
                        identity=f"{ticket}:{entry.CRC:08x}:{entry.file_size}",
                    )
                names.append(name)
        return names

    def list(self, folder):
        """What is in a folder. A ticket is one folder of logs, and no more."""
        if folder != self.zip_path.stem:
            raise KeyError(f"no folder {folder}")
        return [
            {"name": name, "folder": False, "size": self.sizes[name]}
            for name in self.open(folder)
        ]

    def save(self, names):
        """The link that a save of these logs, in this order, is fetched from.

        Names that this host did not list are refused: they are the page's, and
        the page may be anyone's.
        """
        if not isinstance(names, list) or not names:
            raise ValueError("nothing to save")
        if not all(isinstance(name, str) and name in self.entries for name in names):
            raise KeyError("a name that is not one of this host's logs")
        token = secrets.token_urlsafe(16)
        self.saves[token] = list(names)
        return SAVE_PATH + token

    async def joined(self, token):
        """The logs of a save, one after another, each got first if it is not
        yet, and a name for the file. The link works once. None if there is no
        such save."""
        names = self.saves.pop(token, None)
        if names is None:
            return None
        parts = []
        for name in names:
            self.start_getting(name)
            await self.getting[name]  # a failed one is gone by then: no file
            target = self.work / f"{name}.log"
            if not target.is_file():
                raise ValueError(f"{name} could not be got")
            parts.append(await asyncio.to_thread(target.read_bytes))
        stem = pathlib.PurePosixPath(names[0]).name if len(names) == 1 else self.zip_path.stem
        # In a header, so only characters that need no quoting there.
        stem = re.sub(r"[^A-Za-z0-9._-]", "_", stem)
        return b"".join(parts), f"{stem}.log"

    def on_open(self, name):
        """From an engine thread: the engine waits for the log."""
        self.loop.call_soon_threadsafe(self.start_getting, name)

    def start_getting(self, name):
        if name not in self.getting:
            self.getting[name] = asyncio.ensure_future(self.get(name))

    async def get(self, name):
        try:
            await asyncio.sleep(self.delay)  # as a download takes time
            await asyncio.to_thread(self.unpack, name)
            self.files.complete(name)
        except ValueError as error:  # this host's own text: it names no path
            self.files.fail(name, str(error))
            del self.getting[name]
        except Exception:  # what a viewer sees names no path of this machine
            LOGGER.exception("%s could not be got", name)
            self.files.fail(name, "the log could not be got")
            del self.getting[name]

    def unpack(self, name):
        """The log inside the log's zip, decrypted first if it is encrypted,
        written to its path on disk.

        Only the first file of the log's zip is read, and it is written where
        this host chooses: names inside the zip are never used as paths.
        """
        entry = self.entries[name]
        with zipfile.ZipFile(self.zip_path) as archive:
            packed = archive.read(entry)  # as a download would give it
        if entry.endswith(".enc"):
            packed = self.decrypt(name, packed)
        target = self.work / f"{name}.log"
        target.parent.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(io.BytesIO(packed)) as logs:
            for member in logs.infolist():
                if not member.is_dir():
                    partial = target.with_suffix(".part")
                    with logs.open(member) as source, open(partial, "wb") as out:
                        shutil.copyfileobj(source, out)
                    partial.replace(target)  # whole, or not there
                    return
        raise ValueError(f"{name} holds no log")

    def decrypt(self, name, data):
        """The log's zip, from its AES-GCM encryption. A host gives its own."""
        raise ValueError(f"{name} is encrypted, and this host has no key")


def answer(tickets, message):
    """The answer to one text message, the host's own API."""
    try:
        asked = json.loads(message)
        if "ticket" in asked:
            return {"names": tickets.open(asked["ticket"])}
        if "list" in asked:
            return {"entries": tickets.list(asked["list"])}
        if "save" in asked:
            return {"url": tickets.save(asked["save"])}
        return {"error": "not a question of this host"}
    except (KeyError, ValueError, TypeError, zipfile.BadZipFile) as error:
        # A KeyError's text has quotes around it.
        return {"error": error.args[0] if isinstance(error, KeyError) and error.args
                else str(error)}


async def fetch(tickets, connection, request):
    """The GET of a save. Anything else is a viewer's WebSocket handshake."""
    if not request.path.startswith(SAVE_PATH):
        return None
    try:
        save = await tickets.joined(request.path[len(SAVE_PATH):])
    except ValueError as error:
        return connection.respond(http.HTTPStatus.INTERNAL_SERVER_ERROR, f"{error}\n")
    if save is None:
        return connection.respond(http.HTTPStatus.NOT_FOUND, "no such save\n")
    data, name = save
    response = connection.respond(http.HTTPStatus.OK, "")
    # Headers add to a name rather than replace it, so the ones made for the
    # empty body go first: two Content-Lengths are refused by a proxy.
    del response.headers["Content-Length"]
    del response.headers["Content-Type"]
    response.headers["Content-Length"] = str(len(data))
    response.headers["Content-Type"] = "application/octet-stream"
    response.headers["Content-Disposition"] = f'attachment; filename="{name}"'
    response.body = data
    return response


async def viewer(socket, tickets, cache_folder):
    """One connected viewer: an engine, fed and drained."""
    loop = asyncio.get_running_loop()
    woke = asyncio.Event()
    engine = ivlogcat.Engine(
        tickets.files,
        on_wake=lambda: loop.call_soon_threadsafe(woke.set),
        cache_folder=cache_folder,
    )

    async def pump():
        try:
            while True:
                await woke.wait()
                woke.clear()
                while (batch := engine.drain()) is not None:
                    await socket.send(batch)
        except ivlogcat.EngineError as error:
            # The engine's process ended: this viewer is done, the others are not.
            LOGGER.error("the engine of a viewer ended: %s", error)
            await socket.close(1011, "the engine ended")

    pumping = asyncio.create_task(pump())
    try:
        async for message in socket:
            if isinstance(message, bytes):
                engine.post(message)  # a refusal comes back through drain
            else:
                await socket.send(json.dumps(answer(tickets, message)))
    except ivlogcat.EngineError:
        pass  # the pump closes the socket, and says why
    finally:
        pumping.cancel()
        await asyncio.to_thread(engine.close)


async def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("zip", help="a zip of logs, each a zip")
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--delay", type=float, default=1.0,
                        help="seconds each log takes to come")
    parser.add_argument("--work", help="where logs and caches are kept")
    options = parser.parse_args()

    work = pathlib.Path(options.work or tempfile.mkdtemp(prefix="ivlogcat-host-"))
    tickets = Tickets(options.zip, work / "logs", options.delay)
    tickets.loop = asyncio.get_running_loop()
    caches = str(work / "caches")
    print(f"serving {options.zip} on ws://localhost:{options.port}, in {work}")
    import websockets  # here, so that the rest is used without it

    async with websockets.serve(lambda socket: viewer(socket, tickets, caches),
                                "localhost", options.port, max_size=None,
                                process_request=lambda connection, request:
                                    fetch(tickets, connection, request)):
        await asyncio.get_running_loop().create_future()


if __name__ == "__main__":
    asyncio.run(main())
