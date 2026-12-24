# Using the remote engine from Python

This guide tells you how to serve logs to viewers from a Python server. The Python SDK `ivlogcat` runs the engine for you. The viewer is the web viewer in a browser. The design is in [the remote engine design](../features/remote-engine/DESIGN.md).

**You write no C++.** You write a Python server that does these things:

- It gets the logs: download, unpack, decrypt.
- It tells the SDK the name of each log.
- It passes bytes between each viewer and its engine.

```mermaid
flowchart LR
    V["web viewer<br/>(browser)"] -- "your link, such as a WebSocket" --> H["your server<br/>(Python)"]
    H -- "Engine.post, Engine.drain" --> E["iv_logcat_host<br/>one for each viewer"]
    H -- "add, complete, fail" --> F["VirtualFileSystem"]
    F --> E
    E --> D[("logs and caches<br/>on disk")]
```

These are the words that this guide uses.

| Word | Meaning |
|---|---|
| **host** | Your server. It owns the logs, the network, sign-in and access. |
| **viewer** | One user's app in the browser. It sends requests and gets events. |
| **engine** | The part that reads, filters and searches the logs. It runs in the program `iv_logcat_host`. |
| **name** | The name of a log, as the viewer knows it, for example `T123/first.log`. |
| **identity** | A string that is unique to one version of a log. The engine uses it to find the cache of the log. |

## 1. Install the SDK

This section tells you how to install the package.

The package builds `iv_logcat_host` with the CMake build of this repository. So you need the C++ tools of [the development guide](../development.md#tools).

```sh
pip install ./sdk/python
```

To make a wheel for one platform, use `pip wheel ./sdk/python`. The wheel works with Python 3.9 and newer. Its only dependency is `flatbuffers==25.12.19`.

To use a program that you built yourself, set `IV_ENGINE_PROGRAM` to its path. You can also give the path as the `program` argument of `Engine`.

## 2. The smallest host

This section shows the parts that every host has.

```python
import ivlogcat

files = ivlogcat.VirtualFileSystem()
files.on_open(lambda name: start_getting(name))   # the engine wants this log
files.add("T123/first.log", "/data/T123/first.log", identity="T123:9f3c:52114")

with ivlogcat.Engine(files, on_wake=wake, cache_folder="/data/caches") as engine:
    engine.post(request)                  # bytes from the viewer
    while (batch := engine.drain()) is not None:
        send_to_viewer(batch)             # bytes to the viewer
```

- Make **one** `VirtualFileSystem` for the host. All engines share it.
- Make **one** `Engine` for each viewer that connects. Each `Engine` is a process. A crash in it ends one viewer. It does not end the host.
- Do not read or change the bytes. Pass them on as they are. The viewer makes the requests.
- `cache_folder` is optional. Without it, the engine reads each log as text each time.

## 3. Serve the logs

This section tells you how to give the engine its logs.

Add all the names of a ticket first, before you get any log. Then the user can put the logs in order at once.

```python
files.add(name, disk_path, identity=identity)
```

| Argument | Rule |
|---|---|
| `name` | Relative, with `/` between its parts. Put the ticket in the name, for example `T123/first.log`. One name is one log for all viewers. |
| `disk_path` | Where the log will be on disk, when it is whole. The file does not need to exist yet. |
| `identity` | It must change when the content of the log can change. For an archive entry, use `<ticket>:<crc32>:<size>`. The engine never reads the log to get the identity. |

The engine asks for the identity of each log at once. If the cache of a log is complete, the engine does not open the log. So a ticket that opens again needs no download.

When the engine must open a log, it waits for it, and the SDK calls `on_open(name)`. Then get the log, and tell the SDK the result:

| Call | When |
|---|---|
| `files.complete(name)` | The whole log is at `disk_path`. Write to a temporary file first, then rename it. The engine does not read a log that is still coming. |
| `files.fail(name, why)` | You cannot get the log. The engine reports the log to the viewer and continues with the others. `why` goes to the viewer. Do not put a path of your disk in it. |
| `files.remove(name)` | You no longer serve the log. |

`complete`, `fail` and `remove` return `False` for a name that you did not add.

To make the engine stop waiting after some time, give a timeout: `VirtualFileSystem(timeout=60)`. Without it, the engine waits until you call `complete`, `fail` or `remove`.

## 4. Threads and callbacks

This section tells you where the callbacks run.

- `on_wake()` and `on_open(name)` run on a thread of the SDK. They must not block. Give the work to the loop of your server, for example with `loop.call_soon_threadsafe`.
- The SDK calls `on_wake()` when the queue of batches goes from empty to not empty. Each time it wakes you, call `drain()` until it gives `None`. Then you lose no batch.
- Two engines can ask for the same log. Get it once. The example host keeps a task for each name for this reason.

This is the loop of one viewer with asyncio. It is from [the example host](../../sdk/python/examples/host.py):

```python
async def viewer(socket, tickets, cache_folder):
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
        except ivlogcat.EngineError:
            await socket.close(1011, "the engine ended")

    pumping = asyncio.create_task(pump())
    try:
        async for message in socket:
            if isinstance(message, bytes):
                engine.post(message)
    finally:
        pumping.cancel()
        await asyncio.to_thread(engine.close)
```

## 5. Errors and stopping

This section tells you what fails, and how to stop an engine.

- A wrong request from a viewer does not raise. The engine refuses it. The refusal comes back through `drain()`, as a batch for the viewer.
- If the process ends when it must not, `post` and `drain` raise `EngineError`. `drain` first gives the batches that wait. The message of the error has the exit code and the last lines of stderr.
- `close()` closes the input of the program. It waits up to `close_wait` seconds (default 10) for the program to end. Then it kills the program. You can call `close()` two times. It blocks, so call it from a thread in an async server.
- After `close()`, `post` raises `ValueError`.
- Always close the engine of a viewer that leaves. An engine that you do not close keeps its process until your server ends.

## 6. Logs of the program

This section tells you where the logs of the program go.

| Logger | Holds |
|---|---|
| `ivlogcat.engine` | The logs of the program, at the level of their severity |
| `ivlogcat.engine.stderr` | Each line that the program writes to stderr, at error |

Without a `log_level` argument, the engine uses the level of the logger `ivlogcat.engine` when it starts. To keep the logs in a file, add a handler to that logger.

## 7. Connect the web viewer

This section tells you how the web viewer reaches your host.

The web viewer goes into remote mode when `window.ivRemote` is set before it starts. The interface is in [IvRemote.ts](../../apps/web-common/server/src/IvRemote.ts).

Our `host.js` sets `window.ivRemote` when the address of the page has `?ticket=<ticket>`. Then it opens a WebSocket to `/remote` on the origin of the page. [remote.ts](../../apps/web-common/server/src/remote.ts) holds that code. It uses this protocol:

- Binary messages are the engine's bytes, in both directions.
- Text messages are JSON. They are the API of the example host:

```
-> {"ticket": "android-logs"}                 the ticket to open
<- {"names": ["android-logs/log01", ...]}
-> {"list": "android-logs"}                   what is in a folder
<- {"entries": [{"name": "...", "folder": false, "size": 1}]}
-> {"save": ["android-logs/log01", ...]}      these logs, as one download
<- {"url": "/remote/save/<token>"}
```

To open the "put in order" dialog when the viewer starts, set `openFilesAtStart: true` on `window.ivRemote`. The viewer then calls `chooseFiles()` one time and shows the dialog with the names. Any other value shows no dialog.

To show the ticket at the left end of the menu bar and in the title of the tab, set `title` on `window.ivRemote`, such as `title: "AAOS-48213"`. The viewer reads it one time, at the start. The user can select it and copy it, but cannot change it.

You can use this protocol, or write your own `host.js` with your own `window.ivRemote`. To serve the viewer, see [Adding the web viewer to your site](how-to-integrate-web.md).

## 8. What a viewer can reach

This section tells you what a viewer can read. A viewer can belong to anyone, so read it before you put a host on a network.

- A viewer reads only the logs that you added. The SDK never starts the program with `--open-paths` or `--streams`. So a viewer cannot name a file of your machine or stream from its devices.
- You own sign-in and access. The engine checks neither. Check the user before you add the names of a ticket, and before you pass bytes.
- The text of `fail` goes to the viewer. Do not put a disk path or an internal error in it. Log the real error yourself.
- The example host saves only names that it listed. Do the same if you offer saves. Never use a name from a viewer as a path.

## 9. Try the example host

This section tells you how to run the example host with the web viewer.

[sdk/python/examples/host.py](../../sdk/python/examples/host.py) serves the logs of a local zip. Each entry of the zip is a zip that holds one log. It gets each log only when an engine asks for it, with a delay, as a download has.

1. Start the host:

   ```sh
   pip install ./sdk/python websockets
   python sdk/python/examples/host.py /path/to/android-logs.zip --port 8765
   ```

2. In `apps/web-common/server`, build and serve the viewer. The server sends `/remote` to `127.0.0.1:8765`.

   ```sh
   npm run build
   npm run serve
   ```

3. Open `https://localhost:8443/logcat.html?ticket=android-logs`. The ticket is the name of the zip without `.zip`.

## 10. Messages, if you need them

This section is for a host that looks into the messages, or makes its own. Most hosts only pass the bytes on.

The messages are FlatBuffers of [logcat.fbs](../../modules/logcat/wire/schema/logcat.fbs). `ivlogcat.wire` holds their Python classes:

```python
message = ivlogcat.wire.Message.GetRootAs(data)
if message.BodyType() == ivlogcat.wire.Body.RequestBody:
    ...
```

To make a message, use the builder functions of the modules in `iv.logcat.wire.fb`, such as `OpenFiles.Start`, with a `flatbuffers.Builder`. Finish each message with the file identifier `b"IVLE"`. A `FileRef` to a log of the host has the volume `wire.VolumeId.Host`, and its path is the name that you added.

The frames on the pipe of the program are in [the wire format](../features/remote-engine/DESIGN.md#4-the-wire-format). The SDK makes and reads them for you.

## 11. Tests

`ctest` runs the tests of the SDK against the real program. See [the development guide](../development.md#python-sdk).
