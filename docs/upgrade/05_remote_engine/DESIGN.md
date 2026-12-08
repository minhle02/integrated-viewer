# Phase 5: the remote engine — design

**Status:** draft, awaiting review.

Step 5 of [../INTENT.md §9](../INTENT.md#9-order-of-work): the engine of [§7](../INTENT.md#7-remote-engine), for the web app first. The desktop app keeps its local engine; a desktop client is a later phase. The code below is pseudocode: it fixes names and shapes, not every detail.

The UI does not change: files on the server are chosen and put in order in the dialogs there are now.

## 1. Summary

### 1.1 Why

| | As-is | To-be |
|---|---|---|
| Where the engine runs | In the app's process only | Also on a server, inside a host web server that the integrator writes |
| How the app talks to it | Direct calls (`bridge/local`) | The same `Engine` interface over bytes (`bridge/rpc`) |
| Wire format | None | FlatBuffers, one schema shared by C++, Python and the host |
| Network, sign-in, access | — | The host's: the engine and the app only pass bytes |
| Hosting the engine | C++ apps only | A Python SDK (`ivlogcat`), built with nanobind |
| A ticket's logs | — | `android-logs.zip`, one zip per log (`log01.zip`), or in some tickets one zip encrypted with AES-GCM per log (`log01.zip.enc`). The host lists them from the zip's directory, and downloads, decrypts and unpacks each one |
| What is known up front | — | Only the logs' names, for the user to put them in order |
| Opening a log not downloaded yet | — | `open` waits until the host has it whole; the engine reads files in order, so it waits for one at a time |
| What tells a cache is still its file's | `FileSystem::info` (size, time) and the first and last 1,000 bytes | `FileSystem::identity`: a unique string, which each file system makes its own way |
| Reopening a ticket | — | Logs with a sealed cache are never opened, so the host need not download them again |
| Choosing files in the browser | The browser's file picker | Also a list of the server's files, given by the page |
| Scrolling far from the rows held | Fetches only the rows in view | Fetches a screen above and below as well, for the 300 ms budget over a network |

### 1.2 Philosophy

- The engine never touches the network.
- The app never touches the network either: the page gives it a transport.
- One engine per connected viewer.
- Requests and events cross the wire as they are: the same types, the same meaning.
- What a request is checked for in itself is checked in one place, on both sides.
- The host owns downloading, unpacking, decrypting, sign-in and access; the engine only reads files.
- A file system says what identifies its files; the engine only compares the strings.
- Checking a cache never opens its file, and never waits.
- A file, once opened, is whole and does not change.
- Python stays off the hot path: reads and parsing are C++ threads, without the GIL.
- The local engine keeps working as it does, with no serialization.

## 2. High-level design

### 2.1 Parts

```mermaid
flowchart LR
    subgraph Browser
        App["wasm app<br/>RpcBridge : Engine"] <-->|bytes| JT["IvRemote (JS)<br/>given by the page"]
    end
    subgraph Server
        Host["host web server<br/>(Python, the integrator's)"] <-->|bytes| SDK["ivlogcat SDK<br/>HostEngine"]
        SDK --> Eng["C++ engine"]
        Eng -->|"identity, open"| VFS["VirtualFileSystem"]
        Host -->|"add, complete, fail, remove"| VFS
        VFS -.->|"opened: wants this log"| Host
        Host -->|"downloads, unpacks, decrypts"| Disk[("download folder<br/>and .iv_cache/")]
        VFS -->|reads| Disk
    end
    JT <-->|"WebSocket, or what the host chooses"| Host
```

### 2.2 A request and its events

```mermaid
sequenceDiagram
    participant App as App (wasm)
    participant RB as RpcBridge
    participant JS as IvRemote (JS)
    participant Host as Host (Python)
    participant HE as HostEngine
    participant E as Engine

    App->>RB: post(SetLayer)
    RB->>RB: RequestCheck::check, as the local engine does
    RB->>JS: send(RequestMessage bytes)
    JS->>Host: over its transport
    Host->>HE: post(bytes)
    HE->>E: post(Request)
    E-->>HE: wake
    HE-->>Host: on_wake (from an engine thread)
    Host->>HE: drain()
    HE-->>Host: EventBatch bytes
    Host->>JS: over its transport
    JS->>RB: received(bytes)
    RB->>RB: decode, queue, wake the app
    App->>RB: drain()
```

### 2.3 Opening a ticket's logs

```mermaid
sequenceDiagram
    participant User
    participant Page as Page (JS)
    participant App as App (wasm)
    participant Host
    participant VFS as VirtualFileSystem
    participant E as Engine

    User->>Page: a ticket's link
    Page->>Host: list the ticket's logs (the host's own API)
    Host->>Host: the zip's directory: names, CRC-32s, sizes
    Host->>VFS: add(name, disk path, identity) for each
    Host-->>Page: the names
    Page->>App: chooseFiles(): the names, as the files chosen
    App->>User: the "Open files" dialog: put them in order
    User->>App: Open
    App->>E: OpenFiles(names), through the bridge
    E->>VFS: identity(name), for each: at once, nothing read
    Note over E: the cache check: sealed caches need no file
    E->>VFS: open(first log not cached)
    VFS-->>Host: on_open(name): the engine wants it
    Host->>Host: download, unpack, decrypt it, if not done yet
    Host->>VFS: complete(name), or fail(name, why)
    VFS-->>E: the source, a plain file on disk
    Note over E,Host: the engine reads it while the host gets the next log
```

- **Names first.** The zip's central directory gives every log's name, and the CRC-32 and size of its zip, encrypted or not. The host adds them all before any is downloaded, so the user puts them in order at once.
- **Identity without reading.** The host gives each log a unique string, such as `<ticket>:<crc32>:<size>`. The cache check asks only for it, so it answers at once, whatever is downloaded, and the "Opening files" dialog never waits for a download.
- **`open` waits for the whole log.** When it returns, the log is a plain file on disk, of a fixed size, read as any other. The engine opens files one after another, in order, so it waits for one at a time.
- **Downloads on demand.** `on_open` tells the host which log the engine wants. A host may download every log at once, or each when it is opened. A log whose cache is sealed is never opened, so a ticket opened again needs no download at all.
- **Ahead.** While the engine reads one log, the host can already get the next, so after the first log the waiting mostly overlaps the reading.
- `fail` and `remove` end a waiting `open` with an error: the engine reports that file and goes on with the others. `open` has no timeout by default, since a slow download is normal; a host may give one.

## 3. Low-level design

### 3.1 Wire

```mermaid
classDiagram
    class Wire {
        +encode(Request)$ bytes
        +decodeRequest(bytes)$ Request
        +encode(events)$ bytes
        +decodeEvents(bytes)$ events
        +encode(RequestError)$ bytes
    }
    class RequestCheck {
        +check(Request)$ RequestError
    }
    class RpcBridge {
        +post(Request) RequestError
        +drain() events
        +received(bytes)
        +closed(why)
    }
    class ByteLink {
        <<interface>>
        +send(bytes)
    }
    Engine <|.. RpcBridge
    RpcBridge --> ByteLink
    RpcBridge ..> Wire
    RpcBridge ..> RequestCheck
```

| Type | Role |
|---|---|
| `logcat.fbs` (new, `modules/logcat/wire/schema/`) | One table per request and per event, as the C++ structs are, and enums with the C++ values. Unions `Request` and `Event`. One root, `Message { body }` with identifier `IVLC`, whose `Body` union is a `RequestBody { request }`, an `EventBatch { events: [EventItem { event }] }` or a `RequestErrorBody`. Each event is in a table because not every language has vectors of unions. Rows carry their text, and their ranges as one inline struct. |
| `Wire` (new, `iv_logcat_wire`) | Encodes and decodes between the structs and the messages. Decoding checks the buffer with FlatBuffers' verifier first, then the body's kind and every enum value: bytes that are not a message of the kind asked for are an error, never a crash. Bytes cut short only in the padding at the end still hold the whole message, and decode. |
| `RequestCheck` (new, api) | What `InputManager` checks a request for in itself, moved out of the engine: the empty file list, the size of a fetch, the layers. `InputManager` and `RpcBridge` both call it, so the app hears of a wrong request at once, from either. |
| `ports::ByteLink` (new) | What sends a message's bytes: one call per message. The bridge is given received bytes back by whoever owns the link. |
| `RpcBridge` (new, `modules/bridge/rpc`) | An `Engine` over a `ByteLink`. Received batches are decoded and queued for `drain`; each one wakes the app. A link that closes gives an `EngineError` without a file: "the connection to the engine was lost". |

### 3.2 File identity

```mermaid
classDiagram
    class FileSystem {
        <<interface>>
        +open(path) ByteSource
        +identity(path) string
    }
    class StdFileSystem
    class BrowserFileSystem
    class VirtualFileSystem
    FileSystem <|.. StdFileSystem
    FileSystem <|.. BrowserFileSystem
    FileSystem <|.. VirtualFileSystem
```

| Type | Change |
|---|---|
| `ports::FileSystem` | `identity(path)` replaces `info(path)`: a string that changes whenever the file's content may have. It never waits. `FileInfo` goes. |
| `StdFileSystem` | Its identity is what `CacheIdentity::of` makes now: size, time, and the first and last 1,000 bytes. |
| `BrowserFileSystem` | The same, from the picked `File`'s size and `lastModified`, and its first and last 1,000 bytes. |
| `DiskTempFileStore`, `OpfsTempFileStore` | A capture's name, as `CacheIdentity::ofCapture` gives now. |
| `CacheIdentity` | Goes. The cache folder is named by a hash of the identity, as 16 hex digits, so any string is a safe folder name. |
| `CacheCheck` | Asks only for the identity. It no longer knows a file's size, so it never seals a cache at the check. |
| `PlanSource` | A file being cached whose text gives no block at all, as an empty file, or a resumed cache that already held all of it, gives one **end unit**: no bytes, the file's end. A packed unit's file size is the sealed journal's source size, or the last record's end while it is not sealed. |
| `Run` | Seals a file's cache on its end unit, after the file's last write, and adds no block for it. |

### 3.3 Host side

```mermaid
classDiagram
    class HostEngine {
        +HostEngine(files, caches, settings, onWake)
        +post(bytes) bytes
        +drain() bytes
    }
    class VirtualFileSystem {
        +add(name, diskPath, identity)
        +complete(name)
        +fail(name, why)
        +remove(name)
        +onOpen(callback)
        +open(path) ByteSource
        +identity(path) string
    }
    HostEngine --> VirtualFileSystem
    HostEngine ..> Wire
```

| Type | Role |
|---|---|
| `VirtualFileSystem` (new, `modules/host`) | The files a host serves by name, each a `ServedFile { diskPath, identity }`, and whether it is complete or failed. `identity` gives the host's string at once. `open` of a file not complete calls `onOpen` with the name, then waits on a condition variable until the file is complete, failed or removed, the timeout if the host set one, or the engine's stop. A complete file is not told of, since the engine opens files again to read their rows. Complete, it opens the file on disk with `StdFileSystem`. Any thread may call it. A name names one file for all the host's engines, since caches are kept by name: a host puts the ticket in it, as `T123/first.log`. |
| `RootedCacheStore` (new, `modules/host`) | Keeps the caches of a name under a folder of the host's: those of `T123/first.log` as `DiskCacheStore` keeps those of `<root>/T123/first.log`. They are found by name, before the log is on disk. A name that leaves the folder gets no cache. |
| `HostEngine` (new, `modules/host`) | An engine and its pool, through `LocalBridge`, behind bytes: `post` decodes and posts, and gives an encoded `RequestError` or nothing; `drain` encodes the waiting events as one `EventBatch`, or nothing if there are none. `onWake` is called on an engine thread. It opens the host's files with a stop token, which its destructor stops first, so that an engine that goes away while a log is waited for does not hang. |
| `ivlogcat` (new, `sdk/python`) | nanobind module: `VirtualFileSystem`, `Engine(files, on_wake, cache_folder=None, threads=4)` (a `HostEngine`, with a `RootedCacheStore` over a `DiskCacheStore` when given a folder) with `post`, `drain` and `close`, and `ivlogcat.wire`, the classes of the generated FlatBuffers Python code, for a host that wants to look into a message. Callbacks into Python take the GIL, and so does letting go of a Python object on an engine thread; calls from Python let the GIL go while they may wait for an engine thread, and `close` does too. In the build folder the package is laid out with FlatBuffers' Python library of the same version; installed, that is a dependency. |

A waiting `open` holds the pool thread of the load's one read. Rows of what is loaded, rechecks and other engines' work go on, on the other threads.

The engine has no devices on a server: `StartStream` gets "streaming is not available", as it does now without them.

### 3.4 Client side, in the browser

| Type | Role |
|---|---|
| `IvRemote` (JS, given by the page; `apps/web/server/src/IvRemote.ts`) | `{ send(bytes), onReceive(handler), onClose(handler), chooseFiles(): Promise<[name]> }`. The page's `host.js` sets `window.ivRemote`, as it sets the ADB host now. Ours does when the page's address names a ticket, `?ticket=android-logs`, over a WebSocket to `/remote` on the page's own origin, which the dev server forwards to the example host (`remote.ts`). A link cannot point the viewer at another server. |
| `platform::BrowserRemote` (new, web only) | A `ByteLink` over `IvRemote`, on the browser's main thread, where the app posts: hands received bytes to the `RpcBridge`. Its JS is proxied to the main thread when called from another, as in the tests. |
| `platform::RemoteFilePicker` (new, web only) | Asks `IvRemote.chooseFiles` and gives the names as the files chosen, as `BrowserFilePicker` gives picked ones. |
| `apps/web/Provider`, `WebApp`, `WebHost` | With `window.ivRemote`, the engine is an `RpcBridge` over `BrowserRemote`, files are chosen with `RemoteFilePicker`, and there are no devices: the host's engine streams from none. Without it, as now. `WebHost` takes a function that chooses files, so either picker serves. |

### 3.5 Prefetch: already there

`RowListUpdate` already asks for the rows in view and a screen above and below, and asks again when the view comes within half a screen of the edge of the rows held. So a scroll waits for no answer that comes within half a screen of scrolling. A jump far away, as a drag of the scroll bar or a search result, waits one round trip and about 40 rows, which no prefetch can guess: a few milliseconds on a LAN, about 100 ms over the internet, within the 300 ms the app allows a scroll. No change is made; step E is dropped (2026-12-08).

## 4. Pseudocode

### 4.1 RpcBridge

```cpp
std::expected<void, RequestError> RpcBridge::post(Request r) {
  if (auto bad = RequestCheck::check(r); bad) return std::unexpected(*bad);
  if (m_closed) return std::unexpected(closedError());
  m_link.send(Wire::encode(r));
  return {};
}

void RpcBridge::received(std::span<const std::byte> bytes) {   // main thread
  auto events = Wire::decodeEvents(bytes);
  if (!events) { closed("the engine sent what is not a message"); return; }
  { lock; append(m_events, *events); }
  m_wake();
}

void RpcBridge::closed(std::string why) {
  m_closed = true;
  { lock; m_events.push_back(EngineError{m_lastRun, std::nullopt, {IO, why}}); }
  m_wake();
}
```

A request the engine refuses after a check that passed on the client cannot happen, as both run `RequestCheck`. If it does, as with a newer engine, `HostEngine::post` gives the `RequestError`'s bytes back, the host sends them as they are, and the bridge makes an `EngineError` of the newest load of them. The bridge counts loads as the engine does: one for each `OpenFiles`, `CloseSession` and `StartStream` it sends.

### 4.2 VirtualFileSystem's open

```cpp
std::expected<std::unique_ptr<ByteSource>, Error> VirtualFileSystem::open(const path& name) {
  std::shared_ptr<File> file = find(name);              // added by the host, or an error
  m_onOpen(name);                                       // the host may start getting it
  std::unique_lock lock(file->mutex);
  const bool done = file->changed.wait_for(lock, m_timeout, [&] {   // no timeout by default
    return file->complete || file->failed || file->removed;
  });
  if (file->failed || file->removed) return error(file->why);
  if (!done) return error("the file did not come in time");
  lock.unlock();
  return m_disk.open(file->diskPath);                   // StdFileSystem: a plain file
}

std::expected<std::string, Error> VirtualFileSystem::identity(const path& name) {
  return find(name)->identity;                          // never waits
}
```

### 4.3 A host, in Python

```python
vfs = ivlogcat.VirtualFileSystem()                # open() waits without a timeout

async def viewer(socket):                         # one per connected viewer
    loop = asyncio.get_running_loop()
    woke = asyncio.Event()
    engine = ivlogcat.Engine(files=vfs, on_wake=lambda: loop.call_soon_threadsafe(woke.set))

    async def pump():
        while True:
            await woke.wait(); woke.clear()
            if batch := engine.drain():
                await socket.send(batch)

    asyncio.create_task(pump())
    async for message in socket:
        if refused := engine.post(message):
            await socket.send(refused)

async def open_ticket(ticket):                    # the host's own API
    # The zip's directory: a Range request for the end of the zip, or the
    # ticket system's own list of the logs.
    entries = await list_logs(ticket.url)
    for entry in entries:
        vfs.add(entry.name, entry.disk_path,
                identity=f"{ticket.id}:{entry.crc32:08x}:{entry.size}")
    return [entry.name for entry in entries]       # to the page, to put in order

def on_open(name):                                # from an engine thread
    loop.call_soon_threadsafe(start_getting, name)  # download, decrypt, unpack, then
                                                    # vfs.complete(name), or vfs.fail(name, why)
vfs.on_open(on_open)
```

## 5. Files to change

The work is in five steps, of which four were needed: E turned out to be there already. Each one builds, passes every test, and can be committed alone.

### Step A: request checks and file identity

| File | Change |
|---|---|
| `modules/logcat/api/include/iv/logcat/api/RequestCheck.h`, `src/RequestCheck.cpp` (new; the api gets sources) | §3.1, from `InputManager::check` |
| `modules/logcat/engine/src/InputManager.*` | Calls `RequestCheck` |
| `modules/ports/include/iv/ports/FileSystem.h` | `identity` in place of `info`; `FileInfo` goes |
| `modules/platform/…/StdFileSystem.*`, `BrowserFileSystem.*`, `DiskTempFileStore.*`, `OpfsTempFileStore.*` | `identity` (§3.2) |
| `modules/logcat/engine/src/cache/CacheIdentity.*` | Go; the folder name is a hash of the identity |
| `modules/logcat/engine/src/cache/CacheCheck.*`, `PlanSource.*`, `Run.*` | §3.2: no size at the check, the end unit, the seal on it |
| `tests/logcat/engine/MemoryFileSystem.h`, `FakeDevices.h` (`MemoryTempFileStore`) | `identity` |
| `tests/logcat/api/RequestCheckTest.cpp` (new), `tests/platform/…`, `tests/logcat/engine/cache/…` | §6.1 |

### Step B: wire format

| File | Change |
|---|---|
| `cmake/Dependencies.cmake` | FlatBuffers (pinned FetchContent), its `flatc` built for the host machine also in the web build |
| `modules/logcat/wire/schema/logcat.fbs` (new) | §3.1 |
| `modules/logcat/wire/include/iv/logcat/wire/Wire.h`, `src/Wire.cpp`, `CMakeLists.txt` (new) | `iv_logcat_wire`, its generated header private to it |
| `tests/logcat/wire/WireTest.cpp` (new) | §6.2 |

### Step C: host and Python SDK

| File | Change |
|---|---|
| `modules/host/include/iv/host/VirtualFileSystem.h`, `RootedCacheStore.h`, `HostEngine.h`, `src/…` (new) | §3.3 |
| `cmake/Dependencies.cmake` | nanobind (pinned), only when Python is found and `IV_BUILD_PYTHON` is on |
| `sdk/python/` (new): `CMakeLists.txt`, `src/Module.cpp`, `ivlogcat/__init__.py`, `pyproject.toml`, `examples/host.py` | §3.3. The example serves a local `android-logs.zip` of logs, each a `.zip` or an encrypted `.zip.enc`, over WebSocket (the `websockets` package), as §4.3 does: the names from the zip's directory, each log unpacked when it is opened, slowed down. Binary messages are the engine's; text ones are its own API, as JSON: `{"ticket": name}` gets `{"names": [...]}`. It decrypts with `Tickets.decrypt`, a hook a real host gives its own, since how the key is had and where the nonce and tag are is the host's: without one, an encrypted log fails and the engine reports it |
| `tests/host/VirtualFileSystemTest.cpp`, `HostEngineTest.cpp` (new), `sdk/python/tests/test_engine.py` (new) | §6.3 |

### Step D: the web app as a remote client

| File | Change |
|---|---|
| `modules/ports/include/iv/ports/ByteLink.h` (new) | §3.1 |
| `modules/bridge/rpc/include/iv/bridge/RpcBridge.h`, `src/RpcBridge.cpp`, `CMakeLists.txt` (new) | §3.1, §4.1 |
| `modules/platform/…/BrowserRemote.*`, `RemoteFilePicker.*`, `src/web/BrowserRemote.js` (new) | §3.4 |
| `apps/web/Provider.*`, `WebApp.*`, `WebHost.*` | Remote when the page offers it |
| `apps/web/server/src/remote.ts` (new) | An `IvRemote` over WebSocket, for the example host |
| `tests/bridge/RpcBridgeTest.cpp` (new), `tests/integration/AppEngineTest.cpp`, `RemoteRig.h` (new), `tests/platform/web/BrowserRemoteTest.cpp`, `FakeRemote.js` (new), `apps/web/server/src/remote.spec.ts` (new) | §6.4 |

### Step E: prefetch (dropped)

The app already prefetches (§3.5). Nothing to change.

Docs: [../INTENT.md](../INTENT.md) §6.2 (identity) and §7, §10 Q2 (answered), and [../../DESIGN.md](../../DESIGN.md) §1, §4 and §4.9.

## 6. Verification

Unit tests use fakes: `MemoryFileSystem`, `MemoryCacheStore`, `ManualExecutor`, and a `LoopbackLink` that hands bytes straight to a `HostEngine` in the same process.

### 6.1 Checks and identity (step A)

| Test | Checks |
|---|---|
| `RequestCheckTest` | Every case `InputManager`'s tests check now, through `RequestCheck` |
| `StdFileSystemTest` | The identity changes with a byte in the first or last 1,000, the size, or the time; and not with a byte in the middle |
| `SessionCacheTest` | The cache check reads no byte of a file and asks no size; an empty file's cache, and a resumed cache that already held all its file, are sealed on the end unit; every existing cache test passes |

### 6.2 Wire (step B)

| Test | Checks |
|---|---|
| `WireTest` | Every request and every event round-trips with every field, rows with their text and ranges; an empty batch; bytes that are not a message, cut short or flipped, are an error |

### 6.3 Host (step C)

| Test | Checks |
|---|---|
| `VirtualFileSystemTest` | `identity` answers at once for a file not complete; `open` calls `onOpen`, waits on another thread until `complete`, then reads the file on disk; `fail` and `remove` end a wait with their error; a timeout set by the host ends one; a name never added is an error |
| `HostEngineTest` | Bytes of `OpenFiles` load the files, and drained bytes decode to their events; a refused request gives an encoded error; `onWake` is called |
| Logs that come one by one | With the second log not complete, the engine shows all rows of the first, and those of the second once it is; a ticket opened again, with sealed caches, opens no log |
| `test_engine.py` | The Python module loads a folder through the VFS, calls `on_open`, and returns event bytes the generated Python code reads |

### 6.4 Client (step D)

| Test | Checks |
|---|---|
| `RpcBridgeTest` | Requests are checked, encoded and sent; received batches are drained in order and wake the app; a closed link gives one `EngineError` and refuses further requests |
| `AppEngineTest` | Natively, each of the app's flows (load, loads one after another, scroll and fetch, filter, refused filter, search, copy) runs twice: through `LocalBridge`, and through `RpcBridge` and a `RemoteRig`, whose link hands each message to a `HostEngine` in the process and drains it back. Every check holds both ways: the same rows, positions and copied text |
| `BrowserRemoteTest` (web, under Node) | With a fake `window.ivRemote`: offered or not; messages sent and given back; a lost connection told; `RemoteFilePicker` gives the host's names, also not ASCII |
| `remote.spec.ts` | The page's remote: messages wait for the socket; names come back to `chooseFiles`, or its error; a lost connection is told once, also to a handler set after |

### 6.5 Prefetch (step E, dropped)

`RowListUpdateTest` already covers the rows the app asks for as it scrolls.

### 6.6 By hand (you)

1. Run `sdk/python/examples/host.py` on an `android-logs.zip` of yours, and open the web app against it in your browser: the logs are listed at once; put them in order and open them. Each log's rows show once the example has unpacked it.
2. Filter and search: it should feel as the local engine does, on a local network.
3. Open the same logs again: they open from their caches, and the example unpacks nothing.
4. Stop the host: the app says the connection was lost.
5. With the real host: paste a ticket's link.
