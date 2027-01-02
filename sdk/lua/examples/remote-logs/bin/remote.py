#!/usr/bin/env python3
"""The helper of remote-logs on desktop. main.lua tells its commands and its
lines. It speaks to sdk/python/examples/host.py.

It needs Python 3.9 or later, and one package:

    pip install websockets
"""

import json
import os
import struct
import sys
import threading
import time
import urllib.error
import urllib.parse
import urllib.request

LENGTH = struct.Struct("<I")  # in front of each message of the engine
PART = 1 << 18
SHARE_SECONDS = 0.1  # between two "share" lines


class Failed(Exception):
    """Why the command failed, for the user."""


def say(line):
    print(line, flush=True)


def connect(server):
    """A WebSocket to the server."""
    try:
        from websockets.sync.client import connect as open_socket
    except ImportError:
        raise Failed("Python has no package websockets: pip install websockets")
    url = urllib.parse.urlsplit(urllib.parse.urljoin(server, "/remote"))
    scheme = "wss" if url.scheme == "https" else "ws"
    try:
        # No limit: a message of the engine can be large.
        return open_socket(url._replace(scheme=scheme).geturl(), max_size=None)
    except Exception as why:
        raise Failed(f"the server cannot be reached: {why}")


def ask(socket, question):
    socket.send(json.dumps(question))
    while True:
        text = socket.recv()
        if isinstance(text, str):
            break
    answer = json.loads(text)
    if "error" in answer:
        raise Failed(answer["error"])
    return answer


def names_of(server, ticket):
    with connect(server) as socket:
        return ask(socket, {"ticket": ticket})["names"]


def link_of(server, ticket, wanted):
    """The URL of these logs of the ticket, one after another. With no names, of
    all. It works once."""
    with connect(server) as socket:
        names = ask(socket, {"ticket": ticket})["names"]
        return urllib.parse.urljoin(server, ask(socket, {"save": wanted or names})["url"])


def download(server, ticket, path, wanted):
    link = link_of(server, ticket, wanted)
    try:
        with urllib.request.urlopen(link) as response, open(path, "wb") as file:
            total = int(response.headers.get("Content-Length") or 0)
            done = 0
            said = 0.0
            while part := response.read(PART):
                file.write(part)
                done += len(part)
                if total and time.monotonic() - said >= SHARE_SECONDS:
                    said = time.monotonic()
                    say(f"share {min(done / total, 1):.3f}")
    except urllib.error.HTTPError as why:
        raise Failed(f"the server answered {why.code}")
    if total and done < total:
        raise Failed("the download stopped early")


def read_all(stream, count):
    """The next count bytes, or None at the end."""
    parts = []
    while count:
        part = stream.read(count)
        if not part:
            return None
        parts.append(part)
        count -= len(part)
    return b"".join(parts)


def carry(server):
    """Carries the messages of the engine until the input ends or the
    connection is lost. One message of the WebSocket is one message of the
    engine. The app has a length in front of each."""
    socket = connect(server)

    def to_app():
        why = "the server closed the connection"
        try:
            for message in socket:
                if isinstance(message, bytes):
                    sys.stdout.buffer.write(LENGTH.pack(len(message)) + message)
                    sys.stdout.buffer.flush()
        except Exception as error:
            why = f"{why}: {error}"
        # The other thread waits for input, so the program ends here.
        print(why, file=sys.stderr, flush=True)
        os._exit(1)

    threading.Thread(target=to_app, daemon=True).start()
    while (length := read_all(sys.stdin.buffer, LENGTH.size)) is not None:
        message = read_all(sys.stdin.buffer, LENGTH.unpack(length)[0])
        if message is None:
            break
        socket.send(message)
    os._exit(0)  # the server sees the end of the connection


def run(command, server, ticket="", *rest):
    if command == "engine":
        carry(server)
    elif command == "names":
        for name in names_of(server, ticket):
            say(f"name {name}")
    elif command == "link":
        say(f"link {link_of(server, ticket, list(rest))}")
    elif command == "download":
        download(server, ticket, rest[0], list(rest[1:]))
        say("saved")
    else:
        raise Failed(f"no command {command}")


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    command = sys.argv[1]
    try:
        run(*sys.argv[1:])
    except Exception as why:
        # The output of "engine" is for the engine only.
        if command == "engine":
            print(why, file=sys.stderr, flush=True)
            sys.exit(1)
        say(f"error {why}")


if __name__ == "__main__":
    main()
