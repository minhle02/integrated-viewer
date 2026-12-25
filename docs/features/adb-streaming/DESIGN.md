# ADB streaming: design

This document describes how the tool meets the needs in [INTENT.md](INTENT.md).

## 1. Summary

This section gives the main idea of the design and its key terms.

The engine only indexes, caches and queries logs. A **capture service** runs beside the engine. It talks to the devices. It writes each stream to a file. The engine opens that file as a growing file.

- A **stream** is the live log of one device, which the app gets over ADB.
- A **capture** is the file that the app writes for one stream.
- A **growing file** is a file that still gets new data.
- A **port** is an interface that one module gives to another.
- A **ticket** is a number that names one start of a stream.

| Need | How the design meets it |
|---|---|
| Devices, on desktop and web | One ADB client. It holds pure logic. The device loop opens the connections. On desktop, a connection is a TCP socket. On the web, a connection is a stream of the website's host. |
| A stream that the engine can filter and search | The stream is one growing file. The engine opens it with `OpenFiles`. It follows the file through the `GrowingFiles` port. |
| An app or page without devices | It has no `Streamer` and no `GrowingFiles` port. Nothing asks it for devices. |
| Pause | The view stops following the newest line. The engine and the capture service do not know about pause. |

**Philosophy**

- The ADB client turns bytes into meaning. It opens no sockets. It starts no threads. It reads no clock.
- The device loop gives byte streams to an ADB server. One ADB connection is one channel of the loop.
- The tool speaks to the ADB server, not to the USB protocol of the device.
- On the web, the website's host owns the network. The host handles addresses, tokens, WebRTC, WebSocket and PacketMux. The viewer asks its host for a stream. The viewer knows nothing about how the host carries it.
- The engine queries logs. It does not manage devices.
- The app decides what shows. The capture service only writes. The data does not pass through the app.
- A growing file is a file. The engine has no other way to open one. Only the first open of a capture follows it.
- Only whole lines enter a capture. The capture never waits for filtering.
- A missing capability is a null port. It is never a port that fails.
- A call from the app never waits.

## 2. High-level design

This section shows the order of events, from Start to Stop.

```mermaid
sequenceDiagram
    actor U as User
    participant A as App
    participant C as CaptureService
    participant I as IngestUpdate<br/>(device loop)
    participant S as adb server
    participant E as Engine

    U->>A: Start
    A->>E: CloseSession
    A->>C: start(serial, ticket)
    C->>I: StartIngest
    I->>I: file task: CaptureStore::create()
    C-->>A: StreamChanged STARTING, with the file
    A->>E: OpenFiles(file)
    E->>C: follow(file)
    C-->>E: its extent so far
    I->>S: host:transport:serial, then exec:logcat
    C-->>A: StreamChanged RUNNING
    loop whole lines arrive
        I->>I: write task: TempFile::append
        C-->>E: grew(extent)
        E-->>A: progress and rows, as for files
    end
    U->>A: Stop
    A->>C: stop()
    C-->>E: grew(extent, ended)
    C-->>A: StreamChanged STOPPED
```

The device loop opens the log. The engine calls `follow` on its own thread. Either one can come first. Only the engine's `follow` is certain to come after the file exists.

## 3. Layers

This section lists each module, what it holds, and what it depends on.

| Module | Holds | Depends on |
|---|---|---|
| `iv_adb` | Encoding and decoding of the protocol: `Handshake`, `DeviceListDecoder`, `ServiceName`, and `StreamUpdate`, the state machine of one stream | `iv_base` |
| `iv_ports` | `DeviceService`, `Reactor`, `ServerLauncher`, `CaptureStore`, `TempFileStore`, `TempFile`, `GrowingFiles` | `iv_base` |
| `iv_device` | `AdbDeviceService`, `DeviceWatchUpdate` | `iv_adb`, `iv_ports` |
| `iv_platform` | Desktop: `PollReactor`, `ProcessServerLauncher`, `AdbLocator`, `DiskTempFileStore`. Web: `BrowserReactor`, `OpfsTempFileStore` | `iv_ports` |
| `iv_logcat_core` | `LineAssembler` | Same as other core code |
| `iv_logcat_capture` | `CaptureService`, `IngestUpdate` and its file tasks, `JoinFinder` | The api, core and ports modules, `iv_adb`, `iv_io`. Not the engine. |
| `iv_logcat_engine` | `GrowthFeed`, `CaptureReader`, `CaptureTail` | Never `iv_adb` or `iv_logcat_capture` |
| `apps/web-common/server` | The host website: the tunnel code, in TypeScript | `packetmux` (JS) |

The platform module does not know logcat. The app gives the store a folder, `temp-live-run`. It also gives a name prefix, `logcat`.

## 4. Low-level design

This section gives the interfaces of each layer and the rules that they follow.

### 4.1 ADB, reactor and device

This subsection describes the ADB client, the reactor and the device service.

```mermaid
classDiagram
    class Reactor {
        <<interface ports>>
        open(channel, endpoint)
        send(channel, bytes)
        pauseRead(channel)
        resumeRead(channel)
        close(channel)
    }
    class StreamUpdate {
        <<adb>>
        start(services) StreamState
        opened(state) StreamStep
        received(state, bytes) StreamStep
        closed(state, error) StreamStep
    }
    class Handshake {
        request() bytes
        feed(bytes) size_t
        isDone() bool
    }
    class DeviceListDecoder {
        feed(bytes) DeviceList
    }
    class DeviceService {
        <<interface ports>>
        watch(listener)
        unwatch(listener)
        retry()
    }
    class ServerLauncher {
        <<interface ports>>
        startCommand() optional~Process~
    }
    DeviceService <|.. AdbDeviceService
    AdbDeviceService --> DeviceWatchUpdate : adds to the Router
    AdbDeviceService --> ServerLauncher : desktop only
    DeviceWatchUpdate ..> StreamUpdate
    DeviceWatchUpdate ..> DeviceListDecoder
    DeviceWatchUpdate ..> Reactor : channels, through the Router
    StreamUpdate --> Handshake
    Reactor <|.. PollReactor
    Reactor <|.. BrowserReactor
    ServerLauncher <|.. ProcessServerLauncher
```

- `Reactor` opens channels and does not wait. A channel goes to an `Endpoint`: the ADB server (`AdbServer`) or a program (`Process`). The reactor reports `Opened`, `Received`, `Sent` and `Closed` to the loop.
- `StreamUpdate` drives a `Handshake` from the events of one channel. It does no I/O. The feature that owns the channel writes what `StreamUpdate` gives, and closes the channel when the stream ends.
- `DeviceWatchUpdate` is a feature of the device loop. It follows `host:track-devices`. `AdbDeviceService` adds it to the `io::Router` and passes its news to the listeners.
- `ServerLauncher` gives only the program that starts the server (`adb start-server`) as a `Process`. It starts nothing itself.

### 4.2 Capture service and engine

This subsection describes the interfaces between the capture service and the engine.

```mermaid
classDiagram
    class Streamer {
        <<interface api>>
        start(serial, ticket)
        stop()
        retry()
        drain() vector~StreamEvent~
    }
    class GrowingFiles {
        <<interface ports>>
        follow(file, listener) optional~FileExtent~
        unfollow(listener)
    }
    class GrowthListener {
        <<interface ports>>
        grew(extent)
    }
    class CaptureStore {
        <<interface ports>>
        create() TempFile
    }
    class TempFileStore {
        <<interface ports>>
        list()
        remove(path)
        removeOlderThan(limit)
    }
    Streamer <|.. CaptureService
    GrowingFiles <|.. CaptureService
    CaptureService ..> IngestUpdate : posts through the Router
    CaptureService ..> DeviceService
    IngestUpdate ..> CaptureStore : creates the file, in a task
    IngestUpdate --> LineAssembler
    CaptureStore <|-- TempFileStore
    TempFileStore <|.. DiskTempFileStore
    TempFileStore <|.. OpfsTempFileStore
    GrowthListener <|.. GrowthFeed
    Session ..> GrowingFiles
    Session *-- GrowthFeed
    LogcatEffects ..> Streamer
    StreamSource ..> Streamer
```

These are the interface files: [Streamer.h](../../../modules/logcat/api/include/iv/logcat/api/Streamer.h), [GrowingFiles.h](../../../modules/ports/include/iv/ports/GrowingFiles.h), [DeviceService.h](../../../modules/ports/include/iv/ports/DeviceService.h), [TempFileStore.h](../../../modules/ports/include/iv/ports/TempFileStore.h), [CaptureService.h](../../../modules/logcat/capture/include/iv/logcat/capture/CaptureService.h).

```cpp
struct FileExtent {
  uint64_t size = 0U;  // bytes that may be read
  bool ended = false;  // no more will come
};

struct StreamChanged {
  uint64_t ticket = 0U;  // that of the start it began with
  StreamStatus status;   // STARTING, RUNNING or STOPPED
  std::optional<base::Error> error;  // why it stopped, if not asked to
  ports::FileRef file;               // of the CAPTURES volume. Empty if none
};
using StreamEvent = std::variant<DeviceList, StreamChanged>;
```

- `Streamer::drain` gives the events that wait, oldest first. Of the `DeviceList` events, only the newest one stays.
- `GrowingFiles::follow` gives the extent of a capture only the first time that the engine asks for it. A followed load reads the file from its start. It writes the cache as it reads. So the file must have no cache yet. A later open, such as one from the Explorer, reads the capture as any other file. That open uses its cache.
- `CaptureService::start` removes the captures that have ended. It cancels the capture that runs. Then it posts `StartIngest` for the new capture. `stop` posts `CancelIngest` for the last capture. Neither call waits.
- The device loop must stop before the capture service ends. The engine follows the files of the service, so the service must exist longer than the engine.

## 5. ADB client and reactors

This section describes the ADB protocol that the client speaks, the two reactors, and the device list with the server.

### 5.1 Protocol

This subsection describes the requests that the client sends and the replies that it reads.

A request has 4 hex digits of length. The service name follows. The reply is `OKAY`. Or the reply is `FAIL`, with a length and a message.

| Use | Requests on one connection | Then |
|---|---|---|
| Watch devices | `host:track-devices` | Repeats: a length, then `serial\tstate` lines |
| Log of a device | `host:transport:<serial>`, then `exec:logcat -v threadtime -T 1` | Raw log bytes, until the end |

- `-T 1` starts with the newest line that the device holds. Then it follows the log. So a capture starts with one older line. The output starts with a `--------- beginning of` marker.
- The client uses `exec:`, not `shell:`. This stops a terminal from changing the line endings. Lines end in `\n` alone.
- Closing the connection ends `logcat` on the device.
- Data can arrive in the same read as `OKAY`. `Handshake::feed` returns how many bytes belong to the handshake. The rest is data.

These are the client files: [Handshake.h](../../../modules/adb/include/iv/adb/Handshake.h), [DeviceListDecoder.h](../../../modules/adb/include/iv/adb/DeviceListDecoder.h), [AdbDeviceService.h](../../../modules/device/include/iv/device/AdbDeviceService.h).

### 5.2 Reactors

This subsection compares the desktop reactor with the web reactor.

| | Desktop `PollReactor` | Web `BrowserReactor` |
|---|---|---|
| `open` to the ADB server | TCP to `127.0.0.1:5037` | Asks the host for a stream |
| Bytes in | The loop waits on the sockets with `poll`, and reads when a socket has bytes | The host's reads call the reactor back. The reactor reports `Received`. |
| `close` | Closes the socket | Calls the host stream's `close` |
| Backpressure | `pauseRead`, and the TCP window | `pauseRead`. The host reads from the network only as fast as the viewer reads. |

No call waits. The reactor reports every result as an event on the loop's thread. The web checks for the page's adb host with `BrowserReactor::isOffered()`.

### 5.3 The device list and the server

This subsection describes how the device service gets the device list and starts the server.

```mermaid
sequenceDiagram
    participant C as CaptureService
    participant D as DeviceWatchUpdate<br/>(device loop)
    participant R as Reactor
    participant A as ADB server

    C->>D: watch
    D->>R: open AdbServer channel
    R-->>D: Closed, refused
    D->>R: open Process channel: adb start-server
    R->>A: starts it
    R-->>D: Closed, exit code 0
    D->>R: open AdbServer channel
    D->>A: host:track-devices
    A-->>D: OKAY
    loop each change of devices
        A-->>D: device list
        D-->>C: devicesChanged
        C-->>C: DeviceList event
    end
```

- When the connection ends, the watch sends an empty list with the reason. It tries again after a pause. The pause starts at 500 ms and grows to 8 s (`AdbTimes`).
- When the watch cannot reach the server, it starts the server with a process channel. It does this only on the first try and on **Retry**. The program is `<adb> start-server`, from `ServerLauncher::startCommand`. The start may run for 15 s at most (`AdbTimes::serverStart`). When the program ends with exit code 0, the watch connects again.
- The watch is one feature on one loop, so two starts of the server cannot run together. A `FAIL` reply never starts the server.
- The launcher runs `<adb> start-server` without a shell. The reactor reads the output of the process as `Received` events. The watch keeps the last words of it for the error message.
- A close of the process channel by the watch ends the process (SIGTERM, then SIGKILL after 500 ms). The server that the process started stays.
- `AdbLocator` finds `adb` in this order:
  1. The `--adb` option.
  2. `ANDROID_HOME`.
  3. The Android Studio SDK. On macOS, it is `~/Library/Android/sdk/platform-tools`. On Windows, it is under `%LOCALAPPDATA%`.
  4. `PATH`.

  An app opened from Finder does not get the shell's `PATH`. The locator also honors `ANDROID_ADB_SERVER_PORT`.
- On the web, there is nothing to start. `AdbDeviceService` has no launcher. A process channel is not available on the web. The app shows the reason that the host gives.

## 6. Captures

This section describes how a stream becomes a capture file, how captures are named and removed, and how the engine follows them.

### 6.1 Ingest

This subsection describes what the ingest does for one stream.

`IngestUpdate`, in [IngestUpdate.cpp](../../../modules/logcat/capture/src/IngestUpdate.cpp), is a feature of the device loop. See [I/O loop](../io-loop/DESIGN.md). It does no I/O itself. Tasks on the file worker do the file work, in [IngestTasks.cpp](../../../modules/logcat/capture/src/IngestTasks.cpp). A task holds the file while it runs, and posts one result. For one stream, the ingest does these steps:

1. A task makes the file through the `CaptureStore`. The browser's store must not be called from the main thread, and the main thread is the loop of the web.
2. The ingest opens a channel to the ADB server. It asks for `host:transport:<serial>`, then for the log. It does not start the ADB server: the device watch starts it. If the server does not answer in 10 s, the stream fails.
3. The ingest gives the bytes to a `LineAssembler`. The `LineAssembler` keeps the unfinished end of a line until its newline arrives.
4. A task appends the whole lines to the file. The first lines are written at once. After a write, the next write waits for 100 ms, or until 1 MB of whole lines waits. Only one write runs at a time. The new bytes can be read when `append` returns. Then the ingest tells the capture service that the file grew.
5. When 8 MB waits, the ingest pauses the reads of the channel. When a write ends and less than 8 MB waits, the reads continue.
6. When the stream ends or fails, the last write includes the unfinished line, if there is one. Then a task lets the file go, and the ingest tells the capture service that the file ended.

- No line is dropped while the loop runs. If the disk or the quota is full, `append` fails. The stream then stops, and the reason is given. The data that was captured stays.
- When the device loop stops, for example when the program ends, the lines that wait are not written.
- A failed start writes nothing, so its file is removed.
- The 100 ms limit keeps the number of blocks low. There are 36,000 blocks an hour at most.

### 6.2 Names and age

This subsection describes how captures are named, how old captures are removed, and how the two file stores work.

- A capture is named `logcat-<ns>.log`. `<ns>` is the number of nanoseconds since 1970 at the start. The names sort in time order. The store never uses a name again. If a name exists, the store tries the next number. `TempFileName` makes and checks the names for both stores.
- At start, each app runs `PruneTask` on its pool. `PruneTask` calls `removeOlderThan(now - 72 hours)`. Startup does not wait for it.
- Age counts from the **last write**, not from the name. So the app does not remove a long capture that has new lines.
- The store removes only files named `logcat-<digits>.log`. It leaves anything else in the folder.

**Desktop, `DiskTempFileStore`:** The folder is `temp-live-run`. It is in the program's folder. If the app cannot write there, a start fails. The start gives that reason.

**Web, `OpfsTempFileStore`:**

- Fast synchronous access (`FileSystemSyncAccessHandle`) exists only in workers. A handle stays in the worker that made it. So **one thread of the store holds every handle**. The other threads pass their writes and reads to that thread.
- A file that is being written is read through its handle. Any other file is read as a `File`. A `File` locks nothing. A write is flushed at once.
- The browser refuses to remove a file that another tab has open. That file stays until a later start.
- Bytes go through a plain buffer. Not every browser reads or writes shared WASM memory through a handle.

### 6.3 The engine follows the capture

This subsection describes how the engine opens a capture and reads it as it grows.

- `Session::open` stops following the file it followed before. If there is a `growing` port, and the request opens one file, `Session::open` asks `follow` with a new `GrowthFeed`. If the answer has an extent, the load is a followed load.
- `GrowthFeed` is the `GrowthListener`. It posts `FileGrew` to the session's looper. The event carries the number of its follow. The session drops any `FileGrew` from an older follow.
- `CaptureReader` reads the file again as it grows. It reads the rows as whole blocks. `CaptureTail` holds the open end after the last whole block. Each time the file grows, the engine reads the open end again from the text.
- If there is a cache store, the session caches the capture as it arrives. The session holds the cache's lock for the whole stream. The tail is filtered and searched like any block. It replaces the last block of the panels. It is the only block that is ever replaced. It is replaced only by a block with the same lines and more, so no row moves. When the stream ends, the engine writes the last block and seals the journal. See [Engine cache](../engine-cache/DESIGN.md).
- A new filter makes a new run over the same file. The capture goes on. The new run reads the file from its start. Then it follows the file.

## 7. The app

This section describes the stream feature of the app, its messages, and its parent.

The `stream` feature is in `logcat/app`. It is the same on desktop, on the web and in VSCode.

| Part | What |
|---|---|
| [StreamState.h](../../../modules/logcat/app/include/iv/logcat/app/stream/StreamState.h) | The devices. The chosen device. The phase (`StreamNone`, `StreamStarting`, `StreamRunning` or `StreamStopped`). The serial, file, ticket and line count of the stream that shows. |
| [StreamMsg.h](../../../modules/logcat/app/include/iv/logcat/app/stream/StreamMsg.h) | Messages from the user: `DeviceChosen`, `StreamStartPressed`, `StreamStopPressed`, `DevicesRetryPressed`, `StreamPausePressed`, `StreamResumePressed`. Messages from the parent: `StreamBegan`, `StreamClosed`. Messages from the streamer: `DevicesListed`, `StreamReported`. Messages from the engine: `StreamCounted`, `StreamReadFailed`. |
| [StreamOut.h](../../../modules/logcat/app/include/iv/logcat/app/stream/StreamOut.h) | Outputs: `StreamStartWanted`, `StreamStopWanted`, `StreamLoadWanted`, `DevicesRetryWanted`, `StreamFollowWanted` |
| `StreamSource` | Turns the streamer's events into stream messages. The app adds it only where a streamer exists. |
| `StreamControls`, `StreamPanel` | The views. They show the device chooser, Start or Stop, Retry and pause in the top bar. They show the stream's file in the side panel. |

The parent, in [AppUpdate.cpp](../../../modules/logcat/app/src/AppUpdate.cpp), does this:

| Out | What the parent does |
|---|---|
| `StreamStartWanted` | Closes the log. The close makes a new load, sends `CloseSession`, and clears the rows and bookmarks. Follows the log. Sends `StreamBegan` with the next ticket. Sends the command `StartStream{serial, ticket}`. |
| `StreamLoadWanted` | Runs on the first `StreamChanged` that has a file. It makes a new load and calls `OpenFiles` for that one file. |
| `StreamStopWanted` | Sends the command `StopStream`. |
| `StreamFollowWanted` | Follows the newest line, or stops following. |

- `StreamReported` counts only if it has the ticket of the stream that shows. So a stream that started earlier cannot change the view.
- Anything that replaces a stream sends `StreamClosed`. That message stops the stream if it runs.
- **Pause** stops the log from following. Scrolling up also pauses. So does a click on a line. Pause and Resume send nothing to the engine or the streamer.
- The views show device controls only when the app can reach devices. The check is `AppViewMemory::offersDevices`.
- The status line shows the phase and the lines. While the view does not follow, it shows "View paused, still capturing".

## 8. The web

This section describes how the web viewer reaches devices through its host website.

### 8.1 Who does what

This subsection shows the parts on the web and what each one does.

```mermaid
flowchart LR
    subgraph wasm["Viewer (WASM)"]
        T["BrowserReactor<br/>device loop, main thread"]
        O["OpfsTempFileStore<br/>its own thread"]
    end
    subgraph page["Host website, main thread (JS)"]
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

### 8.2 The contract between host and viewer

This subsection gives the two interfaces between the host and the viewer.

The viewer knows nothing of the network beyond this. The host sets `window.ivAdbHost` before the viewer starts.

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

- Without `ivAdbHost`, the viewer works with files. It shows no device controls.
- Another website can set its own `ivAdbHost`. The viewer does not change. See [How to integrate the web viewer](../../guides/how-to-integrate-web.md).
- `BrowserReactor` gives `open` 15 s and `write` 10 s. If the host does not take a write in time, the channel closes with an error. A host's promise cannot be taken back. So the reactor ignores anything that the host does later.
- A piece larger than the reader's buffer stays in the page. It waits there until the next read.
- Before `write`, the reactor copies the bytes out of the WASM memory. WebSockets and data channels refuse shared memory.

### 8.3 Opening a connection

This subsection shows the steps from the first `open` to a stream on the backend.

```mermaid
sequenceDiagram
    participant V as BrowserReactor
    participant H as ivAdbHost
    participant M as SessionManager
    participant P as Vite proxy
    participant B as Backend

    V->>H: open()
    H->>M: openStream(tcp-forward, 5037)
    opt no session yet
        M->>P: POST /api/v3/transport/rtc/offer
        P->>B: forward
        alt the data channel opens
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

Each later connection is one more stream on the same session. When the session is lost, the host dials it again. A stream that stopped does not start again on its own.

### 8.4 The host website, `apps/web-common/server`

This subsection lists the files of the host website and what each one does.

| File in `src/` | Does |
|---|---|
| `tunnel/WebSocketTransport.ts`, `tunnel/WebRtcTransport.ts` | Two ways to carry PacketMux |
| `tunnel/SessionManager.ts` | One PacketMux session for the page. Its receive window is 2 MB. |
| `tunnel/AdbHost.ts` | Gives an `IvAdbStream` for each connection |
| `host.ts` | Builds same-origin URLs. Sets `window.ivAdbHost`. |

- WebRTC is tried first. WebSocket is the fallback. `?tunnel=websocket` forces WebSocket.
- No token is needed locally. The URL builder keeps a place for one.
- The `packetmux` package is version 0.3.0. It comes from its GitHub release. The backend uses the same version.
- The receive window is 2 MB. The default of 256 KB limits one stream to about 5 MB/s at a round trip of 50 ms.
- `open` waits until the backend accepts the stream. This takes one round trip. So a host without an ADB server fails at this step, and it gives the reason.
- The page makes the session at the first connection. When the user leaves the page, the session ends. That frees the backend's WebRTC slot at once.
- `vite preview` sends `/api` to `http://127.0.0.1:7878`. This includes WebSockets. The page stays on one origin. So it needs no CORS and no mixed content.
- If `host.js` exists, the viewer's page imports it. Then the viewer starts.

## 9. Wiring

This section lists what each build and each program gets.

| Where | Gets |
|---|---|
| Desktop | `CaptureService` over `AdbDeviceService`. The loop of the program runs `PollReactor`. `AdbDeviceService` runs on that loop and uses `ProcessServerLauncher`. The capture service also uses `DiskTempFileStore`. It is the engine's `growing` port and the app's streamer. The `--adb PATH` option sets the path to `adb`. |
| Web, with `ivAdbHost` | The same, but over `BrowserReactor` and `OpfsTempFileStore`, with no launcher |
| The engine program, for VSCode | The same as desktop, behind the host program. The extension reaches it as a remote streamer. See [Remote engine](../remote-engine/DESIGN.md). |
| Web without devices, web with a host's engine, the command line | No streamer. The command line's `devices` and `logcat` commands use the device service directly. |
