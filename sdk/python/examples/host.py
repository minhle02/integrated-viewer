"""An example host: serves the logs of a local zip to viewers over WebSocket.

A ticket here is a zip of logs, each a .tar.gz holding one log, as
android-logs.zip is. The host lists the logs from the zip's directory at once,
so that the viewer can put them in order, and unpacks each only when an engine
asks for it, slowed down as a download would be.

    pip install websockets
    python host.py /path/to/android-logs.zip --port 8765

Each WebSocket connection is one viewer, with one engine. Binary messages are
the engine's, both ways. Text messages are this host's own API, as JSON:

    -> {"ticket": "android-logs"}      the ticket to open (the zip's name)
    <- {"names": ["android-logs/first-log", ...]}

The logs here are not encrypted. A real host decrypts each once it has it,
before it completes it.
"""

import argparse
import asyncio
import json
import pathlib
import shutil
import tarfile
import tempfile
import zipfile

import websockets

import ivlogcat


class Tickets:
    """The logs of the zips served, by name, and their getting."""

    def __init__(self, zip_path, work_folder, delay):
        self.zip_path = pathlib.Path(zip_path)
        self.work = pathlib.Path(work_folder)
        self.delay = delay
        self.files = ivlogcat.VirtualFileSystem()
        self.files.on_open(self.on_open)
        self.entries = {}  # name: the zip's entry of its .tar.gz
        self.getting = {}  # name: its task
        self.loop = None

    def open(self, ticket):
        """Adds the ticket's logs, from the zip's directory alone."""
        if ticket != self.zip_path.stem:
            raise KeyError(f"no ticket {ticket}")
        names = []
        with zipfile.ZipFile(self.zip_path) as archive:
            for entry in archive.infolist():
                if entry.is_dir() or not entry.filename.endswith(".tar.gz"):
                    continue
                stem = pathlib.PurePosixPath(entry.filename).name[: -len(".tar.gz")]
                name = f"{ticket}/{stem}"
                if name not in self.entries:
                    self.entries[name] = entry.filename
                    self.files.add(
                        name,
                        str(self.work / ticket / f"{stem}.log"),
                        identity=f"{ticket}:{entry.CRC:08x}:{entry.file_size}",
                    )
                names.append(name)
        return names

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
        except Exception as error:  # the engine reports the log, and goes on
            self.files.fail(name, str(error))
            del self.getting[name]

    def unpack(self, name):
        """The log inside the log's .tar.gz, written to its path on disk.

        Only the first file of the archive is read, and it is written where
        this host chooses: names inside the archive are never used as paths.
        """
        target = self.work / f"{name}.log"
        target.parent.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(self.zip_path) as archive:
            with archive.open(self.entries[name]) as packed:
                with tarfile.open(fileobj=packed, mode="r|gz") as logs:
                    for member in logs:
                        if member.isfile():
                            source = logs.extractfile(member)
                            partial = target.with_suffix(".part")
                            with open(partial, "wb") as out:
                                shutil.copyfileobj(source, out)
                            partial.replace(target)  # whole, or not there
                            return
        raise ValueError(f"{name} holds no log")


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
        while True:
            await woke.wait()
            woke.clear()
            while (batch := engine.drain()) is not None:
                await socket.send(batch)

    pumping = asyncio.create_task(pump())
    try:
        async for message in socket:
            if isinstance(message, bytes):
                if (refused := engine.post(message)) is not None:
                    await socket.send(refused)
            else:
                try:
                    names = tickets.open(json.loads(message)["ticket"])
                    await socket.send(json.dumps({"names": names}))
                except (KeyError, ValueError, zipfile.BadZipFile) as error:
                    await socket.send(json.dumps({"error": str(error)}))
    finally:
        pumping.cancel()
        await asyncio.to_thread(engine.close)


async def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("zip", help="a zip of .tar.gz logs")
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
    async with websockets.serve(lambda socket: viewer(socket, tickets, caches),
                                "localhost", options.port, max_size=None):
        await asyncio.get_running_loop().create_future()


if __name__ == "__main__":
    asyncio.run(main())
