# Streaming logs over ADB: design

**State: all six steps are built (2026-12-04), awaiting review. The web viewer has not been run in a browser yet: [checklist](../web/CHECKLIST.md).** Requirements are INTENT.md 5.5, and this is ROADMAP M4, plus streaming in the web build, which no milestone covers yet.

**Contents:** [1 Philosophy](#1-philosophy) · [2 Decisions](#2-decisions) · [3 Layers](#3-layers) · [4 Class diagrams](#4-class-diagrams) · [5 ADB and transports](#5-adb-client-and-transports) · [6 Web](#6-web) · [7 Capture and engine](#7-capture-and-engine) · [8 Sequences](#8-sequence-diagrams) · [9 App](#9-app-states-messages-views-update) · [10 Steps](#10-steps) · [11 Open](#11-open)

## 1. Philosophy

- The ADB client turns bytes into meaning. It opens no sockets, starts no threads and reads no clock.
- A transport gives byte streams to an ADB server. One ADB connection is one stream.
- The web host owns the network: addresses, tokens, WebRTC, WebSocket and PacketMux.
- The viewer asks its host for a stream, and knows nothing about how it is carried.
- The tool speaks to the ADB server, not to the device's USB protocol.
- A capture is one growing file. Filters, search and rows work on it unchanged.
- Capture never waits for filtering. Filtering reads the capture at its own pace.
- Only whole lines enter a capture.
- A new stream starts fresh: new lines, new file.
- Captures outlive their stream and the app. Only age removes them.
- Pause is the view's business. The engine does not know about it.

## 2. Decisions

| Topic | Decided |
|---|---|
| ADB client | pure logic, with a stream-based transport |
| Desktop server | run `adb start-server` when the client cannot connect |
| Web tunnel | PacketMux in JS with its SDK, ported from RemoteDevice |
| Web negotiation | WebRTC and WebSocket are the host's. For now the host is `apps/web/server` |
| Web address | supplied by the hosting site |
| Local testing | the backend is at `http://127.0.0.1:7878`, and Vite forwards `/api` to it |
| Capture storage | temporary files behind a `TempFile` interface: beside the binary on desktop, OPFS on the web |
| Capture file | `temp-live-run/logcat-<timestamp in ns>.log`, one per capture |
| Retention | at app start, captures older than 3 days are deleted |
| **Start**, or opening files | the earlier capture stays on disk, so nothing warns |
| Later | viewing and downloading earlier captures |
| Log command | `logcat -v threadtime -T 1` |

This replaced two things written earlier: a warning before a capture is discarded, and 100 MB segments deleted with their session. Deleting captures by hand is for later, outside this work.

**Checked on 2026-12-04:** through the local backend, unchanged, a `tcp-forward` stream to port 5037 answered `host:version` and `host:devices` without a token. No device was attached.

## 3. Layers

| Module | New or changed | Holds | Depends on |
|---|---|---|---|
| `iv_adb` | new | protocol encoding and decoding, `Stream`, `Transport` | `iv_base` |
| `iv_ports` | changed | `DeviceService`, `LiveSource`, `ServerLauncher`, `TempFileStore`, `TempFile` | `iv_base` |
| `iv_device` | new | `AdbDeviceService` | `iv_adb`, `iv_ports` |
| `iv_platform` | changed | desktop: `SocketTransport`, `ProcessServerLauncher`, `DiskTempFileStore`. Web: `BrowserTransport`, `OpfsTempFileStore` | `iv_adb`, `iv_ports` |
| `iv_logcat_core` | changed | `LineAssembler` | as today |
| `iv_logcat_engine` | changed | `Capture`, `IngestThread`, `CaptureReader` | as today, never `iv_adb` |
| `apps/web/server` | changed | the host site: tunnel code in TypeScript | `packetmux` (JS) |

`TempFileStore` and `TempFile` replace the `SpoolStore` and `ByteSink` ports planned in DESIGN.md 2.3. The platform knows nothing of logcat: the app gives the store its folder, `temp-live-run`, and its name prefix, `logcat`.

## 4. Class diagrams

### 4.1 ADB, transport and device

```mermaid
classDiagram
    class Transport {
        <<interface adb>>
        +open() expected~Stream~
    }
    class Stream {
        <<interface adb>>
        +read(buffer, timeout) expected~ReadResult~
        +write(bytes) expected~void~
        +cancel() void
    }
    class Handshake {
        +request() bytes
        +feed(bytes) expected~size_t~
        +isDone() bool
    }
    class DeviceListDecoder {
        +feed(bytes) expected~DeviceList~
    }
    class DeviceService {
        <<interface ports>>
        +watch(listener) void
        +unwatch(listener) void
        +retry() void
        +openLogcat(serial) expected~LiveSource~
    }
    class LiveSource {
        <<interface ports>>
        +read(buffer, timeout) expected~ReadResult~
        +cancel() void
    }
    class ServerLauncher {
        <<interface ports>>
        +startServer() expected~void~
    }

    Transport ..> Stream : opens
    DeviceService <|.. AdbDeviceService
    DeviceService ..> LiveSource : opens
    AdbDeviceService --> Transport
    AdbDeviceService --> ServerLauncher : desktop only
    AdbDeviceService ..> Handshake
    AdbDeviceService ..> DeviceListDecoder
    Transport <|.. SocketTransport
    Transport <|.. BrowserTransport
    ServerLauncher <|.. ProcessServerLauncher
```

- `Stream::read` waits at most the timeout, and answers data, timeout or end. `cancel` may be called from any thread and wakes a waiting read.
- `LiveSource` repeats the shape of `Stream` because the engine may not depend on `iv_adb`.
- `ReadResult` and `ReadState` live in `iv_base`.

### 4.2 Capture and engine

```mermaid
classDiagram
    class FileSystem {
        <<interface ports>>
        +open(path) expected~ByteSource~
    }
    class TempFileStore {
        <<interface ports>>
        +create() expected~TempFile~
        +removeOlderThan(time) expected~void~
    }
    class TempFile {
        <<interface ports>>
        +path() path
        +append(bytes) expected~void~
    }
    class BlockSource {
        <<interface>>
        +next(buffer) expected~NextBlock~
    }

    Session --> Run
    Session --> Capture : while streaming or shown
    Capture --> IngestThread : while it runs
    IngestThread --> LiveSource
    IngestThread --> LineAssembler
    IngestThread --> TempFile : appends
    FileSystem <|-- TempFileStore
    TempFileStore ..> TempFile : creates
    TempFileStore <|.. DiskTempFileStore
    TempFileStore <|.. OpfsTempFileStore
    Run --> BlockSource
    BlockSource <|.. FileSetReader
    BlockSource <|.. CaptureReader
    CaptureReader ..> TempFileStore : reads
```

- A `Capture` is what the session keeps of a stream: the file's path and size, and its thread. It outlives runs: a new filter makes a new `Run` over the same file.
- The store is a `FileSystem`, so `RowReader` and `SearchReader` read a capture unchanged.
- Tasks of a detached run may still be reading. They read through the store, which outlives every session.
- `LineAssembler` is pure: bytes in, whole lines out.

### 4.3 TempFile

```cpp
namespace iv::ports {

// A file being written. It stays after this object is gone, unless nothing was
// written to it.
class TempFile {
 public:
  virtual ~TempFile() = default;

  // What the store's open() takes.
  virtual const std::filesystem::path& path() const = 0;

  // Adds bytes at the end. A reader opened afterwards sees them. One thread at
  // a time.
  virtual std::expected<void, base::Error> append(
      const std::span<const std::byte> i_bytes) = 0;
};

// The temporary files of one folder. open() reads any of them, also one still
// being written, from any thread.
class TempFileStore : public FileSystem {
 public:
  // A new, empty file, named after the time it is made.
  virtual std::expected<std::unique_ptr<TempFile>, base::Error> create() = 0;

  // Deletes the files last written before i_limit.
  virtual std::expected<void, base::Error> removeOlderThan(
      const std::chrono::system_clock::time_point i_limit) = 0;
};

}  // namespace iv::ports
```

**Names and retention, both stores:**

- A capture is `temp-live-run/logcat-<ns>.log`, where `<ns>` is nanoseconds since 1970 when it was started. The names sort in time order.
- A name already taken is never reused: the next number is tried.
- The app calls `removeOlderThan(now - 72 hours)` once at start, off the UI thread, so that startup does not wait.
- Age is counted from the **last write**, not from the name, so a long capture is not deleted while it holds newer lines.
- Only files named `logcat-<digits>.log` are ever deleted. Anything else in the folder is left alone.

**Desktop, `DiskTempFileStore`:**

- The folder is `<folder of the binary>/temp-live-run/`. The app finds the binary's folder and passes it in.
- If the folder cannot be written, starting a stream fails with that reason. This will matter once the app is a `.app` bundle or installed under `Program Files`.

**Web, `OpfsTempFileStore`:**

- Fast synchronous access (`FileSystemSyncAccessHandle`) exists only in workers, and a handle stays in the worker that made it.
- So **one pthread of its own holds every handle**. `append` and reads are passed to it, with `emscripten::ProxyingQueue`. Creating a file waits for the browser's promises there.
- Reads from all workers go through that one thread. **Speed to be measured**, above all when a filter change rereads a large capture.
- The folder is `temp-live-run` in the origin's private file system.
- The browser refuses to delete a file another tab still has open. Such a file is left for a later start.
- When the browser's quota is full, `append` fails, and the stream stops as for a full disk.
- Bytes go through a plain buffer, as not every browser reads or writes shared WASM memory through a handle.
- A file being written is read through its handle, any other as a `File`, which locks nothing. A write is flushed at once.
- Names are made and checked by `TempFileName`, which the desktop store uses too.

## 5. ADB client and transports

### 5.1 Protocol used

A request is 4 hex digits of length, then the service. The reply is `OKAY`, or `FAIL` with a length and a message.

| Use | Requests on one connection | Then |
|---|---|---|
| Watch devices | `host:track-devices` | repeated: length, then `serial\tstate` lines |
| Log of a device | `host:transport:<serial>`, then `exec:logcat -v threadtime -T 1` | raw log bytes until the end |

- `-T 1` starts with the newest line the device already holds, then follows. A capture therefore begins with one older line.
- `exec:` rather than `shell:`, so that no terminal changes the line endings and saved bytes stay as sent.
- Data may arrive in the same read as `OKAY`. `Handshake::feed` returns how much was its own, and the rest is data.
- **Checked on a device (2026-12-04):** lines end in `\n` alone, `-T 1` first sends a `--------- beginning of` marker and then follows, and closing the connection ends `logcat` on the device.

```cpp
namespace iv::adb {

// The exchange that comes before a service's data. It does no I/O.
class Handshake {
 public:
  explicit Handshake(std::vector<std::string> i_services);

  // What to write now. Empty while a reply is awaited, and when done.
  std::span<const std::byte> request() const;
  void requestSent();

  // Returns how many bytes of i_bytes belonged to the handshake. An error is
  // the server's FAIL message, or a reply that is not understood.
  std::expected<size_t, base::Error> feed(
      const std::span<const std::byte> i_bytes);

  bool isDone() const;
};

}  // namespace iv::adb
```

### 5.2 Transports

| | Desktop `SocketTransport` | Web `BrowserTransport` |
|---|---|---|
| `open` | TCP to `127.0.0.1:5037` | asks the host for a stream |
| `read` | `poll` with the timeout, then `recv` | the host stream's `read`, aborted at the timeout |
| `cancel` | wakes the `poll` through a pipe | the host stream's `close` |
| Backpressure | TCP window | the host reads from the network only as fast as the viewer reads |

Reads block, as `ByteSource::read` does, and are made only on the device and ingest threads.

### 5.3 Starting the server (desktop)

- `AdbDeviceService` tries to connect. On failure it calls `startServer` once, then connects again. One mutex stops two threads starting it at once.
- The launcher runs `<adb> start-server` with `posix_spawn`, without a shell, and with its output sent to the null device. The daemon it leaves behind would hold a pipe open.
- Finding `adb` (`AdbLocator`): the `--adb` option, then `ANDROID_HOME`, then `~/Library/Android/sdk/platform-tools`, then `PATH`. An app opened from Finder does not get the shell's `PATH`.
- A `FAIL` reply never starts the server.
- On the web there is nothing to start: `AdbDeviceService` is made without a launcher, and the host's own reason is shown. A launcher that only said "cannot reach the server" would have hidden it.

## 6. Web

### 6.1 Who does what

```mermaid
flowchart LR
    subgraph wasm["Viewer (WASM pthreads)"]
        T["BrowserTransport<br/>device and ingest threads"]
        O["OpfsTempFileStore<br/>its own thread"]
    end
    subgraph page["Host site, main thread (JS)"]
        H["ivAdbHost"]
        S["SessionManager<br/>PacketMux client"]
        D["WebRTC or WebSocket"]
    end
    V["Vite<br/>/api proxy"]
    subgraph backend["Backend :7878"]
        B["PacketMux server<br/>tcp-forward"]
        A["ADB server :5037"]
    end
    T -- "open, read, write, close" --> H
    H --> S
    S --> D
    D -- "WebSocket, and WebRTC signalling" --> V
    V --> B
    D -. "WebRTC data, direct" .-> B
    B --> A
```

### 6.2 The contract between host and viewer

All the viewer knows of the network. The host sets `window.ivAdbHost` before the viewer starts.

```ts
interface IvAdbStream {
  // null: the connection is over. An aborted read loses nothing.
  read(options: { signal: AbortSignal }): Promise<Uint8Array | null>
  write(bytes: Uint8Array): Promise<void>
  close(): void
}

interface IvAdbHost {
  // One new connection to the ADB server. Rejects with the reason, for people.
  open(options: { signal: AbortSignal }): Promise<IvAdbStream>
}
```

- Without `ivAdbHost`, the viewer works with files and shows no device controls.
- Another hosting site sets its own `ivAdbHost`. Nothing in the viewer changes.
- The bridge works as `BrowserFileSystem` does: `proxySyncWithCtx`, finished when the promise settles. `BrowserCall` does this for the transport and the file store.
- `BrowserTransport` gives `open` 15 s and `write` 10 s (`BrowserTimes`). A write not taken by then fails and closes its stream, as does `cancel` for a waiting one. A host's own promise cannot be taken back, so what it does later is ignored. A piece larger than the reader's buffer is kept in the page until the next read.
- Bytes are copied out of the WASM memory before `write`: WebSockets and data channels refuse shared memory.

### 6.3 The host site, `apps/web/server`

| File in `src/` | From RemoteDevice `adb/core` | Change |
|---|---|---|
| `tunnel/WebSocketTransport.ts` | `v3/WebSocketTransport.ts` | none |
| `tunnel/WebRtcTransport.ts` | `v3/WebRtcTransport.ts` | none |
| `tunnel/SessionManager.ts` | `v3/SessionManager.ts` | sets the receive window |
| `tunnel/AdbHost.ts` | `v3/V3ServerConnector.ts` | returns an `IvAdbStream`, without the `yume-chan` types |
| `host.ts` | `createWebConnector.ts` | builds same-origin URLs and sets `window.ivAdbHost` |

- Their specs and test doubles come too, run with Vitest.
- Not ported: the V2 tunnel, the settings and the shared-session registry, since a page has one manager.
- WebRTC is tried first, with the fallback to the WebSocket, which is RemoteDevice's default. `?tunnel=websocket` forces the WebSocket.
- No token is needed locally. The URL builder keeps its place for one.
- `packetmux` 0.3.0 comes from its GitHub release, the version the backend uses.
- Receive window 2 MB. The default 256 KB limits one stream to about 5 MB/s at a 50 ms round trip.
- `open` waits until the backend has accepted the stream, one round trip, so that a host without an ADB server fails there and says why.
- One session per page, made at the first connection. Leaving the page ends it, which frees the backend's WebRTC slot at once.
- `npm test` runs the specs. With `IV_BACKEND_URL` set, three more run against a real backend. `npm run typecheck` checks the types.

**Build and serve:**

- `npm run build` in the server project builds the viewer, installs it into `dist/web`, and writes `host.js` there as one file (`npm run build:host` writes only that).
- `vite preview` forwards `/api`, WebSockets included, to `http://127.0.0.1:7878`. The page stays on one origin, so it needs no CORS and no mixed content.
- The viewer's `index.html` imports `host.js` if it is there, then starts.
- The thread pool in `apps/web` grows from 7 to 10: device, ingest and file threads.

## 7. Capture and engine

### 7.1 Requests and events

```cpp
struct StartStream {
  std::string serial;
};
struct StopStream {};
struct RetryDevices {};  // try the ADB server again, starting it if need be

struct DeviceList {
  std::vector<ports::Device> devices;
  std::optional<base::Error> error;  // why the list cannot be had
};

enum StreamStatus : uint8_t {
  STREAM_STATUS_STARTING = 0,
  STREAM_STATUS_RUNNING,
  STREAM_STATUS_STOPPED,
  STREAM_STATUS_MAX,
};

struct StreamChanged {
  uint64_t run = 0U;  // the run the capture began in
  StreamStatus status = STREAM_STATUS_STARTING;
  std::optional<base::Error> error;  // why it stopped, if not asked to
};
```

The ingest and device threads reach the session through its looper, with `IngestStarted`, `CaptureGrew`, `IngestEnded` and `DevicesChanged`.

### 7.2 Ingest

```
IngestThread(serial, file):                     // the session made the file
  source = devices.openLogcat(serial)           // may start the adb server
  if error: post IngestEnded{error}; return
  post IngestStarted
  loop:
    result = source.read(buffer, time left until the next publish)
    assembler.feed(result bytes)
    if 100 ms passed since the last write, or 1 MB is waiting, or the stream ended:
      if whole lines are waiting:
        file.append(lines)                      // readable when it returns
        if error: post IngestEnded{error}; return
        post CaptureGrew{size}
    if the stream ended or failed:
      append the unfinished line, if any
      post IngestEnded{reason}; return
```

- A capture is one file, however long it gets. Offsets are 64-bit, and blocks are read in parallel whatever the number of files.
- A start that fails writes nothing, so its file is removed.
- The 100 ms limit keeps the number of blocks down: at most 36,000 an hour. **Their memory use is to be measured.**
- `StopStream` calls `cancel`. The session does not wait for the thread, which may still be connecting.

### 7.3 Changes to the existing engine

| Today | Needed |
|---|---|
| `Run` reads a `FileSetReader` | `Run` reads a `BlockSource`, which can answer "nothing yet". `CaptureReader` opens the file again as it grows |
| `ROW_GROWTH_OPEN` until the load ends | `DONE` once the run has caught up with what was captured when it began. Otherwise a fetch by `LineId` could wait for a line that never comes |
| `SetFilters` reloads if files are open | Also if there is a capture. The app must count that run too (`startsLoad`) |
| `OpenFiles`, `CloseSession` replace files | They also end the capture. Its file stays |

### 7.4 Earlier captures (later, not in these steps)

- Viewing one is a run over its file, read through the store. The engine needs nothing new for the log itself.
- Listing them needs one more method on `TempFileStore`.
- Downloading is a copy on desktop, and a browser download on the web.
- Saving the current stream (M5) is the same copy, with no segments to join.

## 8. Sequence diagrams

### 8.1 App starts: old captures and the device list

```mermaid
sequenceDiagram
    participant App
    participant F as TempFileStore
    participant S as Session
    participant D as AdbDeviceService
    participant T as Transport
    participant L as ServerLauncher
    participant A as ADB server

    App->>F: removeOlderThan(3 days ago), in the background
    S->>D: watch
    D->>T: open
    T-->>D: refused
    D->>L: startServer
    L->>A: adb start-server
    D->>T: open
    T->>A: connect
    D->>A: host:track-devices
    A-->>D: OKAY
    loop whenever devices change
        A-->>D: device list
        D-->>S: DevicesChanged
        S-->>S: publish DeviceList
    end
```

If the connection ends, the service publishes an empty list with the reason, and tries again after a pause that grows to 8 s. It starts the server only on the first try and on **Retry**.

### 8.2 Web: opening a connection

```mermaid
sequenceDiagram
    participant V as BrowserTransport
    participant H as ivAdbHost
    participant M as SessionManager
    participant P as Vite proxy
    participant B as Backend

    V->>H: open()
    H->>M: openStream(tcp-forward, 5037)
    opt no session yet
        M->>P: POST /api/v3/transport/rtc/offer
        P->>B: forward
        alt data channel opens
            M->>B: PacketMux over WebRTC, direct
        else refused, busy or timed out
            M->>P: WebSocket /api/v3/transport/ws
            P->>B: PacketMux over WebSocket
        end
    end
    M->>B: OPEN tcp-forward
    H-->>V: IvAdbStream
    V->>H: write(host:track-devices)
```

Every later connection is one more stream on the same session. A lost session is dialed again by the host.

### 8.3 Start streaming

```mermaid
sequenceDiagram
    actor U as User
    participant App
    participant S as Session
    participant F as TempFileStore
    participant I as IngestThread
    participant A as ADB server

    U->>App: Start
    App->>S: StartStream(serial)
    S->>S: end the earlier capture, keeping its file
    S->>F: create()
    F-->>S: logcat-(ns).log
    S->>S: new run over that file
    S->>I: start
    S-->>App: StreamChanged(starting)
    I->>A: host:transport, then exec:logcat
    A-->>I: OKAY
    I-->>S: IngestStarted
    S-->>App: StreamChanged(running)
    loop while the device sends
        A-->>I: bytes
        I->>I: append whole lines to the file
        I-->>S: CaptureGrew(size)
        S->>S: read and filter the new block
        S-->>App: RowCountChanged
        opt following
            App->>S: FetchRows(last rows)
            S-->>App: RowsReady
        end
    end
```

### 8.4 Change filters while streaming

```mermaid
sequenceDiagram
    actor U as User
    participant App
    participant S as Session
    participant I as IngestThread

    U->>App: Apply
    App->>S: SetFilters
    S->>S: detach the run, new run over the same file
    Note over I: goes on appending
    loop until caught up
        S->>S: read and filter from the start
        S-->>App: RowCountChanged
    end
    I-->>S: CaptureGrew
    S->>S: carry on with new data
```

### 8.5 Stop, and losing the stream

```mermaid
sequenceDiagram
    actor U as User
    participant App
    participant S as Session
    participant I as IngestThread

    alt the user stops
        U->>App: Stop
        App->>S: StopStream
        S->>I: cancel
    else unplugged, server restarted, tunnel lost or disk full
        I->>I: read or append fails
    end
    I-->>S: IngestEnded(reason)
    S-->>App: StreamChanged(stopped, reason)
    Note over S: the capture stays, with its rows and search
```

A stopped stream is not resumed by itself. Streams do not survive a lost PacketMux connection, though the session reconnects.

**Pause and Resume** send nothing to the engine: they turn following off and on.

## 9. App: states, messages, views, update

A feature, `stream`, in `logcat/app`. It is the same on desktop and web. The layout is boards 10 to 15 of the [mock](https://claude.ai/artifact/DRfuzRFkAy6XycWeJwDzZf).

```
state StreamState:
  devices: list of Device
  devicesError: optional error
  chosen: optional string          // the device picked
  phase: None | Starting | Running | Stopped(optional error)
  serial, file, run, lineCount, readError     // of the stream shown

message StreamMsg:
  // the user
  DeviceChosen(serial) | StartPressed | StopPressed | RetryPressed
  | PausePressed | ResumePressed
  // the parent
  | Began(run) | Closed | Reloading
  // the engine
  | DevicesListed(list) | Reported(change) | Counted(lines) | ReadFailed(error)

view topBar(state, following):
  chooser(state.devices, state.chosen)   // what is not ready is greyed out, with why
  if Starting or Running: "Stop"
  else if devicesError:   "Retry", and the chooser says "adb not reachable"
  else:                   "Start", enabled if the chosen device is ready
  pause toggle, on while Running and not following

view sidePanel:  if a stream is shown, its file, instead of the open files
view statusLine: phase, lines, shown, and following or "View paused, still capturing"
view log:        while a stream has no row: what it is waiting for

update(state, msg):
  DevicesListed:  keep the chosen one while listed; else pick the only ready one
  StartPressed:   -> out: StartWanted(chosen)
  Reported:       ignore unless msg.run == state.run
  Pause/Resume:   -> out: FollowWanted(false | true)

parent, on StartWanted:
  new load (run += 1); files give way; rows and bookmarks cleared; follow
  stream.Began(run); post StartStream(serial)
parent, on opening or closing files: stream.Closed
parent, on engine events: DeviceList and StreamChanged go to the stream;
  LoadProgress and EngineError go to the stream if one is shown, else to files
```

- A filter change starts a new run but not a new capture, so `StreamChanged` is matched by the run the stream began with.
- Pausing is the log's `following`, so scrolling up or clicking a line pauses too.
- The app counts a load for new filters whenever a stream is shown. So the engine starts one then, even for a stream that could not begin.
- `StreamChanged` carries the file's path, which the side panel and the selected line show.

**Views and wiring:**

- `StreamControls` and `StreamPanel` in `logcat/ui`. The UI kit gained `Dropdown`.
- With the stream controls on the bar, PID, TID and tag fields give up width so that the message field keeps room.
- Only an app that can reach devices shows any of it (`AppViewMemory::offersDevices`): the desktop app, and the web app on a page with `ivAdbHost`.
- Both apps delete old captures at start on their pool (`PruneTask`, in `apps/common`).
- `apps/desktop` takes `--adb PATH`, and honours adb's `ANDROID_ADB_SERVER_PORT`.
- `apps/web` makes the transport, the service and the store only if the page offers devices, and starts 10 threads in advance.

## 10. Steps

| Step | Delivers | Tested by |
|---|---|---|
| 1 | `iv_adb`: `Handshake`, `DeviceListDecoder` | bytes split at every position, `FAIL`, cut-off and invalid replies |
| 2 | `SocketTransport`, launcher, `AdbDeviceService`, `devices` and `logcat` in `iv_cli` | a scripted fake transport, then your device |
| 3 | `TempFile`, `DiskTempFileStore`, `LineAssembler`, `IngestThread`, `CaptureReader`, a growing `Run` | a fake device replaying generated logs: captured bytes equal sent bytes; only captures over 3 days old deleted, and nothing else; filter change under TSan |
| 4 | The `stream` feature and its views, after a layout mock | update tests, then by hand |
| 5 | Host site: the ported tunnel, `host.js`, the Vite proxy | the ported specs; `host:version` from the browser console against your backend |
| 6 | Viewer on the web: `BrowserTransport`, `OpfsTempFileStore` | under Node with a fake `ivAdbHost`; OPFS and the whole path in Chrome |

- All six steps are built. A quiet device sent about 20 lines a second, which says nothing about the rate under load (INTENT.md 7, question 1, still open).
- The desktop viewer streamed from a real device on 2026-12-04. Unplugging, a restarted server, a long capture and a busy device are items 24 to 34 of the [checklist](../desktop/CHECKLIST.md).
- Step 5: 114 specs pass, and three more against the real backend, directly and through the proxy over HTTP and HTTPS. Those ran in Node, so over the WebSocket only.
- Step 6: under Node, a fake `ivAdbHost` and a fake OPFS in memory. **Not yet run in a browser:** OPFS, WebRTC, the screens, and how fast a capture is written and read again. These are in the [web checklist](../web/CHECKLIST.md).
- Saving stays in M5. Windows sockets and process start come with task 3.8.

## 11. Open

Captures are limited by age only, so three days of heavy streaming can fill the disk or the browser's quota. Until earlier captures can be viewed there is no way to delete them from the viewer, and on the web they are hard to reach otherwise.

| Question | Proposed |
|---|---|
| What happens when there is no space left? | the stream stops and says why, and nothing is deleted early. A size limit can come with the view of earlier captures |
