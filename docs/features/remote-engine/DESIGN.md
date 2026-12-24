# Remote engine: design

This design puts the engine behind bytes. The same `Engine` interface works inside the process of the app. It also works inside a program on another machine. The intent is in [INTENT.md](INTENT.md).

## 1. Summary

This section lists the parts of the design. The engine has one interface, `logcat::Engine`. The app posts requests to it and drains events from it. To drain means to take the events that wait. The remote engine encodes the requests and the events as FlatBuffers. It sends them across a link that the host owns.

| Part | Where it runs | Does |
|---|---|---|
| `RpcBridge`, `RemoteStreamer` | In the app | They are an `Engine` and a `Streamer` over a `ByteLink` |
| `iv_logcat_host` | A program of its own | It runs one engine and, optionally, one `CaptureService`. It uses stdin and stdout |
| Python SDK `ivlogcat` | In a Python host | It starts `iv_logcat_host`, serves files by name, and passes bytes |
| TypeScript SDK `ivlogcat/node` | In the VSCode extension, or a Node server | It starts `iv_logcat_host` with real paths, and passes frames |
| TypeScript SDK `ivlogcat/web` | In a webview, or a page | It holds the app in WebAssembly. It does not use ImGui |

### 1.1 Philosophy

This subsection lists the rules that the design follows.

- The engine never touches the network. The app never touches it either. Something else gives the app a link.
- There is one engine for each viewer. There is one engine for each process.
- Requests and events cross the wire unchanged. They keep the same types and the same meaning.
- One place checks a request: `RequestCheck`. The local engine and `RpcBridge` both call it. So the app hears of a wrong request at once, from either one.
- The host owns downloads, unpacking, decryption, sign-in, and access. The engine only reads files.
- Each file system says what identifies its files. The engine only compares those strings.
- A cache check never opens its file and never waits.
- A file is whole when the engine opens it. It does not change after that.
- File contents never cross the pipe. The program reads files from disk.
- A program consists of its arguments, the real parts, and a class that does the work. The tests use the class without a process. They test the process once.
- A viewer reaches only what the host gives it. Reaching more needs an argument. The Python SDK never gives that argument.
- A wrong message from a viewer is refused. The program continues. A wrong message from the host ends the program.
- The program stops in this order: the input, the engine, the streams, and then the pipes. A host never needs to kill it.

## 2. High-level design

This section shows how the parts fit together. It also shows how a request moves through them.

### 2.1 Parts

This subsection shows the parts in three groups: the viewer, the host, and the program.

```mermaid
flowchart LR
    subgraph Viewer["The viewer: browser, webview"]
        App["app<br/>RpcBridge, RemoteStreamer"]
    end
    subgraph Host["The host: the integrator's server, or the VSCode extension"]
        SDK["SDK: Engine (Python)<br/>or Program (TypeScript)"]
        Get["downloads, unpacks, decrypts"]
    end
    subgraph Program["iv_logcat_host, one for each viewer"]
        HP["HostProgram"] --> HE["HostEngine"]
        HP --> CS["CaptureService<br/>(only with --streams)"]
        HE --> VFS["VirtualFileSystem"]
    end
    App <-->|"bytes, over the host's link"| SDK
    SDK <-->|"frames on stdin and stdout"| HP
    Get --> Disk[("files on disk<br/>and caches")]
    VFS --> Disk
    CS --> ADB[("adb server")]
```

There are two links. Do not confuse them.

| Link | Between | Carries |
|---|---|---|
| The view bridge | A TypeScript UI and the app in WebAssembly, in one page | `view.fbs`: intents in, state out |
| The engine link | The app and `iv_logcat_host`, across processes | `logcat.fbs` and `stream.fbs`, in frames |

### 2.2 A request and its events

This subsection shows the path of one request and its events.

```mermaid
sequenceDiagram
    participant App
    participant RB as RpcBridge
    participant Host
    participant P as iv_logcat_host
    participant E as Engine

    App->>RB: post(SetLayer)
    RB->>RB: RequestCheck::check
    RB->>Host: bytes of a RequestBody
    Host->>P: frame, kind 0
    P->>E: post(Request)
    E-->>P: wake, on an engine thread
    P->>P: drain the events, pace the progress
    P-->>Host: frames, kind 0, each an EventBatch
    Host-->>RB: received(bytes)
    RB->>RB: decode, queue, wake the app
    App->>RB: drain()
```

The engine does not answer a request that it takes. Nobody waits for an answer. A refused request gives a `RequestErrorBody`. That error stays in order with the events.

### 2.3 Opening a ticket's logs

This subsection shows how the engine opens the logs of one ticket.

```mermaid
sequenceDiagram
    participant User
    participant Host
    participant VFS as VirtualFileSystem
    participant E as Engine

    User->>Host: a ticket's link
    Host->>Host: read the archive's directory: names, CRC-32s, sizes
    Host->>VFS: add(name, disk path, identity), for each log
    Host-->>User: the names, as the files chosen
    User->>E: OpenFiles(names), after the user puts them in order
    E->>VFS: identity(name), for each: at once, nothing read
    Note over E: sealed caches need no file
    E->>VFS: open(the first log with no complete cache)
    VFS-->>Host: FileWanted(name)
    Host->>Host: download, unpack, decrypt
    Host->>VFS: complete(name), or fail(name, why)
    VFS-->>E: the file, whole, on disk
    Note over E,Host: the engine reads it while the host gets the next log
```

- **Names first.** The host adds all the names before it downloads a log. So the user can arrange them at once.
- **Identity without a read.** The host gives each log a unique string, such as `<ticket>:<crc32>:<size>`. The cache check asks only for this string. So it never waits for a download.
- **`open` waits for the whole log.** The engine opens files one after another. So it waits for one file at a time.
- **Downloads when wanted.** `FileWanted` tells the host which log the engine wants. The engine never opens a log whose cache is sealed. So a ticket that opens again needs no download.
- `fail` and `remove` end an `open` that waits. They end it with an error. The engine reports that file. Then it continues with the others.

### 2.4 The dialog at start

This subsection shows how the web viewer opens the "put in order" dialog when it starts. The host asks for it with a field of `window.ivRemote`:

```ts
interface IvRemote {
  // ... send, onReceive, onClose, chooseFiles, rootFolder, list, save
  /** Show the "put in order" dialog at start, with chooseFiles(). */
  openFilesAtStart?: boolean;
}
```

```mermaid
sequenceDiagram
    participant H as host.js
    participant W as WebApp
    participant U as AppUpdate
    participant P as RemoteFilePicker
    participant User

    H->>H: window.ivRemote = {..., openFilesAtStart: true}
    W->>P: openFilesAtStart(), only in remote mode
    P-->>W: true
    W->>U: AppStarted{volumes, chooseFiles: true}
    U->>U: FilesBrowsePressed to FilesUpdate
    U->>P: ChooseFiles, through LogcatEffects
    P->>H: ivRemote.chooseFiles()
    H-->>P: the names
    P-->>U: FilesChosen(names)
    U-->>User: the "put in order" dialog
    User->>U: Open, or Cancel
```

- **The same path as the button.** `AppStarted` sends the message of the **Open files** button, `FilesBrowsePressed`. All the steps after it are those of the button.
- **The host chooses the files.** The dialog holds the names that `chooseFiles()` gives. An empty list shows no dialog. A failed `chooseFiles()` logs the error and shows no dialog, as for the button.
- **One time only.** The viewer reads the field one time, when it starts. A later change of the field does nothing.
- **The value `true` only.** Any other value, or no field, starts the viewer with no dialog.
- **Remote mode only.** `WebApp` reads the field only when it makes `RemoteWiring`. In local mode, and in the desktop app, `AppStarted` has `chooseFiles` false. The `Viewer` of `ivlogcat/web` does not have this option.
- **The user can act first.** The viewer works while `chooseFiles()` waits. If the user presses **Open files** in that time, each answer shows the dialog with its own names. The last answer stays.

| Part | Change |
|---|---|
| `AppStarted` | Gets `bool chooseFiles = false`. With true, `AppUpdate` gives `FilesBrowsePressed` to the files feature after the other features start |
| `platform::RemoteFilePicker` | Gets `static bool openFilesAtStart()`, with the name of the field. It reads `window.ivRemote.openFilesAtStart === true` through `BrowserRemote.js` |
| `WebApp` | Chooses `RemoteWiring` when `BrowserRemote::isOffered()` is true. At that point it also asks `RemoteFilePicker::openFilesAtStart()`. It sends `AppStarted{volumes, that answer}`. In local mode the answer is false |
| `IvRemote.ts` and the guide of the Python SDK | Describe the field |

### 2.5 Scrolling over a network

This subsection explains how the app gets rows over a network without waiting for each scroll.

`RowListUpdate` asks for the rows in view. It also asks for one screen above them, and one screen below. It asks again when the view comes within half a screen of the edge of the rows that it holds. So a usual scroll does not wait for an answer. A jump far away, such as a drag of the scroll bar or a search result, waits for one round trip of about 40 rows. That wait is a few milliseconds on a LAN. Over the internet, it is about 100 ms. That is within the 300 ms that the app allows.

## 3. Low-level design

This section describes each part in detail. It goes from the app side to the program side.

### 3.1 The app side

This subsection shows the classes in the app and how they relate.

```mermaid
classDiagram
    class Engine { <<interface>> +post(Request) +drain() }
    class Streamer { <<interface>> +start(serial, ticket) +stop() +retry() +drain() }
    class ByteLink { <<interface>> +send(message) }
    class RpcBridge { +received(bytes) +closed(why) }
    class RemoteStreamer { +received(bytes) +closed(why) }
    class Wire { <<static>> }
    class StreamWire { <<static>> }
    class RequestCheck { <<static>> +check(Request) }
    Engine <|.. RpcBridge
    Streamer <|.. RemoteStreamer
    RpcBridge --> ByteLink
    RemoteStreamer --> ByteLink
    RpcBridge ..> Wire
    RpcBridge ..> RequestCheck
    RemoteStreamer ..> StreamWire
```

| Type | Header | Role |
|---|---|---|
| `ports::ByteLink` | [ByteLink.h](../../../modules/ports/include/iv/ports/ByteLink.h) | Sends the bytes of one message. The owner of the link gives the received bytes back to the bridge |
| `logcat::Wire` | [Wire.h](../../../modules/logcat/wire/include/iv/logcat/wire/Wire.h) | Encodes and decodes requests, events, and request errors. Decoding runs the FlatBuffers verifier first. Then it checks the kind of the body and every enum value. Bytes that are not a message of the kind asked for give an error. They never cause a crash |
| `logcat::StreamWire` | [StreamWire.h](../../../modules/logcat/wire/include/iv/logcat/wire/StreamWire.h) | It does the same for `StreamRequest` (`StartStream`, `StopStream`, `RetryDevices`) and `StreamEvent` (`DeviceList`, `StreamChanged`) |
| `logcat::RequestCheck` | [RequestCheck.h](../../../modules/logcat/api/include/iv/logcat/api/RequestCheck.h) | It checks each request alone: an empty file list, the size of a `FetchRows`, and the layers |
| `bridge::RpcBridge` | [RpcBridge.h](../../../modules/bridge/rpc/include/iv/bridge/RpcBridge.h) | It is an `Engine` over a `ByteLink`. It decodes received batches. It queues them for `drain`. It wakes the app for each one. When the link closes, it gives an `EngineError` with no file: "the connection to the engine was lost: …" |
| `bridge::RemoteStreamer` | [RemoteStreamer.h](../../../modules/bridge/rpc/include/iv/bridge/RemoteStreamer.h) | It is a `Streamer` over a `ByteLink`. `drain` keeps only the newest `DeviceList`. When the link closes, it gives one `DeviceList`. The error in that list says why. It also gives a `StreamChanged(STOPPED)` for the stream that it knows of. A message that is not an event ends the link |

### 3.2 File identity

This subsection explains how each file system makes its identity string.

`ports::FileSystem` has `open(ref)` and `identity(ref)`. The identity is a string. It changes when the content of the file can change. The `identity` call never waits. Each file system makes its own identity:

| File system | Identity |
|---|---|
| `StdFileSystem`, `BrowserFileSystem` | The size, the time of the last change, and the first and last 1,000 bytes |
| `VirtualFileSystem` | The string that the host gave |

The name of a file's cache folder is a hash of its identity. So any string is a safe folder name. See [the cache design](../engine-cache/DESIGN.md).

### 3.3 The program side

This subsection shows the classes in the program and how they relate.

```mermaid
classDiagram
    class HostProgram {
        +HostProgram(PipeIn, PipeOut, HostPorts, HostSettings)
        +run() int
    }
    class HostEngine {
        +post(bytes) optional bytes
        +drainFrames(maxBytes) vector bytes
    }
    class VirtualFileSystem {
        +add(name, ServedFile)
        +complete(name) bool
        +fail(name, Error) bool
        +remove(name) bool
        +onOpen(callback)
        +open(name, stop) ByteSource
        +identity(name) string
    }
    class ReadLoop
    class FrameWriter { +send(kind, payload) bool +sendLog(LogRecord) +finish() }
    class FrameReader { +feed(bytes) +next() Frame }
    class FrameLogHandler { <<LogHandler>> }
    class ProgressPacer
    class VolumeCacheStore { <<CacheStore>> }
    class RootedCacheStore { <<CacheStore>> }
    class CaptureService { <<Streamer>> }
    HostProgram --> ReadLoop
    HostProgram --> FrameWriter
    HostProgram --> HostEngine
    HostProgram --> VirtualFileSystem
    HostProgram --> ProgressPacer
    HostProgram --> CaptureService
    HostProgram --> FrameLogHandler
    ReadLoop --> FrameReader
    FrameLogHandler --> FrameWriter
    HostEngine --> VirtualFileSystem
    VolumeCacheStore --> RootedCacheStore
```

All of these are in `iv_host` ([modules/host](../../../modules/host/include/iv/host)), except `CaptureService` (`iv_logcat_capture`) and `StdioPipes` (`iv_platform`).

```cpp
struct HostSettings {
  uint32_t threads = 4U;  // that read and parse, at least 1
  std::optional<std::chrono::milliseconds> openTimeout;
  uint8_t logLevel = IV_LOG_LEVEL_WARNING;  // the most chatty that is sent
  uint32_t maxFrameBytes = MAX_FRAME_BYTES;
  std::chrono::milliseconds progressInterval{200};
};
struct StreamPorts { ports::DeviceService* devices; ports::TempFileStore* captures; };
struct HostPorts { ports::CacheStore* caches; ports::FileSystem* disk; StreamPorts streams; };
```

The full declarations are in [HostProgram.h](../../../modules/host/include/iv/host/HostProgram.h) and [HostEngine.h](../../../modules/host/include/iv/host/HostEngine.h).

- **`HostProgram`** makes these parts, in this order: the log handler, the `FrameWriter`, the `VirtualFileSystem`, the `CaptureService` if there are streams, the `HostEngine`, and last the `ReadLoop`. So no frame arrives before the part that handles it exists. `run()` blocks until the program ends. It returns the exit code.
  - `onFrame` runs on the read thread. Kind 0 goes to `HostEngine::post`. A refusal goes back as a frame. Kind 1 goes to the files. Kind 3 goes to the streams. The program skips kind 2, or a kind that it does not know, with a warning.
  - `pump` runs on an engine thread when the engine wakes. It drains the events. It passes them through the `ProgressPacer`. Then it sends them as frames, under a lock. So two wakes never send their batches out of order. It never waits for the pipe.
  - `pumpStreams` drains the `CaptureService` under a lock of its own. The service can wake the engine while it holds its own lock. So one pump that took both locks could deadlock.
  - The program stops in this order: the `ReadLoop`, the engine, the `CaptureService`, the files, and then the writer.
- **`HostEngine`** is an engine and its pool. It works through `LocalBridge`, behind bytes. It reads the `HOST` volume through the `VirtualFileSystem`. `HostEngineExtras` gives it these optional parts: `disk` for `FILES`, `captures` for `CAPTURES`, and `growing` (the `CaptureService`) for the files that it follows. A `ref` names a file in a volume. A ref to a volume that it does not serve fails to open. Its destructor stops the waits of `open` first. So an engine that goes away while it waits for a log does not hang.
- **`VirtualFileSystem`** keeps the files that the host serves, by name. Each file is a `ServedFile { diskPath, identity }`. Each file is in one state: coming, complete, failed, or removed.
  - `identity` gives the host's string at once.
  - `open` of a file that is still coming calls `onOpen` with the name. Then `open` waits until the file is complete, failed, or removed. It also stops waiting at the timeout, or when the engine stops. A complete file opens with no call to `onOpen`. The reason is that the engine opens files again to read their rows.
  - Its errors name the file as the viewer knows it. They never name its disk path. The errors are:
    - "the host no longer serves X"
    - "the engine stopped waiting for X"
    - "X did not come in time"
    - "cannot open the file X"
  - One name is one file for all the engines of a host. Caches are kept by name. A host puts the ticket in the name, as in `T123/first.log`.
- **`VolumeCacheStore`** picks a cache store by the volume of the ref. It uses `files` for `FILES` (beside the file), `host` for `HOST`, and `captures` for `CAPTURES` (beside the capture). Without a store for a volume, the engine reads the file as text.
- **`RootedCacheStore`** keeps the caches of a name under the cache folder. It keeps those of `T123/first.log` in the same way that `DiskCacheStore` keeps those of `<root>/T123/first.log`. It finds them by name, before the log is on disk. A name that leaves the folder gets no cache.
- **`ProgressPacer`** holds `LoadProgress` and the `PanelProgress` of each panel. The newest of each kind replaces the older one. Any other event goes at once, after the progress that waits. Progress goes at once if no progress was sent during `progressInterval`. Otherwise, a thread of the program sends it when that time is over. With 16 logs of 100 MB, one filter gives about 5 frames instead of about 3,300.
- **`HostEngine::drainFrames(maxBytes)`** gives the events as one or more batches. Each batch fits a frame. It puts all the events in one batch if they fit. If they do not fit, it splits them in half, again and again. An event that does not fit alone is a `RowsReady` or a `CopyReady`. That event goes again with no rows. The error, with its size, goes to the log. The app takes a copy with fewer rows than it asked for. So a copy is short, not stuck.

### 3.4 Streams in the program

This subsection shows how a stream runs in the program.

```mermaid
sequenceDiagram
    participant A as App (RemoteStreamer, RpcBridge)
    participant P as HostProgram
    participant C as CaptureService
    participant E as HostEngine

    A->>P: kind 3: RetryDevices
    P->>C: retry()
    C-->>P: DeviceList
    P-->>A: kind 3: DevicesChanged
    A->>P: kind 3: StartStream(serial, ticket)
    P->>C: start(serial, ticket)
    C-->>P: StreamChanged(STARTING, file)
    P-->>A: kind 3: StreamChanged
    A->>P: kind 0: OpenFiles(file)
    P->>E: post
    E->>C: follow(file)
    loop whole lines arrive
        C-->>E: grew
        P-->>A: kind 0: EventBatch
    end
    A->>P: kind 3: StopStream
    P->>C: stop()
    C-->>P: StreamChanged(STOPPED)
    P-->>A: kind 3: StreamChanged
```

- The app drives a stream, and the program runs it. The program decides nothing about when to start.
- With `--streams`, `Main` makes these parts:
  - A `SocketTransport` to the port of the adb server.
  - A `ProcessServerLauncher`.
  - An `AdbDeviceService` with the default `AdbTimes`.
  - A `DiskTempFileStore(folder, "logcat")`.

  Before it serves, it removes the captures that are older than 72 hours.
- A capture keeps its cache beside it. `DiskTempFileStore::remove` removes both.
- Without `--streams`, the program answers at once with the error "this program streams nothing". `RetryDevices` gets a `DevicesChanged` with no device. `StartStream` gets a `StreamChanged(STOPPED)` with the ticket from the request. `StopStream` gets nothing.
- `CaptureService` runs one stream at a time. A second `StartStream` ends the first.

For how a stream runs on the device side, see [the ADB streaming design](../adb-streaming/DESIGN.md).

## 4. The wire format

This section is the contract between a host and `iv_logcat_host`. The C++ codec, the Python SDK, and the TypeScript SDK all read and write this format. The golden file [tests/data/host/frames.hex](../../../tests/data/host/frames.hex) holds one frame of each message. The tests of each language read that file.

### 4.1 Frames

This subsection gives the layout of a frame. A **frame** is one message on a pipe.

```
[u32 length, little-endian] [u8 kind] [payload of that length]
```

The header is 5 bytes (`FRAME_HEADER_BYTES`). The length counts only the payload.

| `kind` | Name | Direction | Payload |
|---|---|---|---|
| 0 | `ENGINE_MESSAGE` | Both | A `Message` of `logcat.fbs` |
| 1 | `VIRTUAL_FILE_MESSAGE` | Both | A `Message` of `virtual_files.fbs` |
| 2 | `LOG_MESSAGE` | Only from the program | A `LogRecord` of `log.fbs` |
| 3 | `STREAM_MESSAGE` | Both | A `Message` of `stream.fbs` |

- The payload says what a frame means. The kind only tells the reader which schema to use.
- A reader skips a frame of a kind that it does not know, and it logs the frame. So a new kind breaks no old reader.
- A length above `MAX_FRAME_BYTES` (256 MiB) is garbage. It ends the connection. A reader never reserves the whole announced length at once. So a garbage length costs no memory.
- A payload that does not match its kind ends the connection. Kind 0 is the exception (see 4.2).
- A pipe that closes in the middle of a frame is an error.

The C++ declarations are in [Frame.h](../../../modules/host/include/iv/host/Frame.h). The Python ones are in [_frames.py](../../../sdk/python/ivlogcat/_frames.py). The TypeScript ones are in [FrameKind.ts](../../../sdk/typescript/src/FrameKind.ts) and [Frames.ts](../../../sdk/typescript/src/node/Frames.ts).

### 4.2 The engine's messages

This subsection describes the messages that the engine link carries.

Schema: [logcat.fbs](../../../modules/logcat/wire/schema/logcat.fbs), namespace `iv.logcat.wire.fb`, file identifier `IVLE`.

```fbs
union Request { OpenFiles, FetchRows, CloseSession, SetLayer, FetchCopy }
union Event {
  LoadProgress, PanelProgress, PanelFinished, PanelError, RowsReady,
  LoadFinished, EngineError, CopyReady, CacheChecking, CacheChecked
}
table EventItem { event: Event (required); }
table RequestBody { request: Request (required); }
table EventBatch { events: [EventItem]; }  // the events of one drain, in order
table RequestErrorBody { filter_id: uint = null; error: Error (required); }
union Body { RequestBody, EventBatch, RequestErrorBody }
table Message { body: Body (required); }
root_type Message;
```

- There is one table for each request and each event. Each table has the fields of the C++ struct. Each event is in a table, because not every language has vectors of unions.
- A viewer sends a `RequestBody`. The program sends `EventBatch` messages. It sends a `RequestErrorBody` when it refuses a request.
- The program refuses bytes of kind 0 that are not a request, in the same way. Those bytes do not end the connection. The viewer behind them can belong to anyone.

### 4.3 The files' messages

This subsection describes the messages about files.

Schema: [virtual_files.fbs](../../../modules/host/schema/virtual_files.fbs).

```fbs
namespace iv.host.fb;

// The identifier changes when a field changes what it means.
file_identifier "IVVF";

// To the process. A name is relative, with '/' between its parts; a path is as
// the machine writes it. All are UTF-8.
table FileAdded {
  name: string (required);
  disk_path: string (required);
  identity: string (required);  // unique to this version of the file
}
table FileCompleted { name: string (required); }
table FileFailed {
  name: string (required);
  why: string (required);
}
table FileRemoved { name: string (required); }

// From the process: an engine waits for this file, which is not complete.
table FileWanted { name: string (required); }

union Body { FileAdded, FileCompleted, FileFailed, FileRemoved, FileWanted }

table Message {
  body: Body (required);
}

root_type Message;
```

- The host sends `FileCompleted` only after the whole file is at its path. The engine does not read a file that is still coming.
- The `why` text of `FileFailed` goes to the viewer. It must not name a path on the host's disk.
- If the host sends a `FileWanted`, the program skips it, with a warning. Any other wrong message about files ends the program.

### 4.4 The logs

This subsection describes the log messages that the program sends.

Schema: [log.fbs](../../../modules/host/schema/log.fbs).

```fbs
namespace iv.host.fb;

file_identifier "IVLG";

// The values of IV_LOG_LEVEL_* in iv/base/Log.h.
enum Severity : ubyte { Unused, Fatal, Error, Warning, Info, Debug, Verbose }

table LogRecord {
  severity: Severity;
  time_ms: ulong;           // since 1970, UTC, when it was logged
  text: string (required);  // "[file:line][function] message", UTF-8
  dropped: uint;            // records lost just before this one
}

root_type LogRecord;
```

- **A log never makes the engine wait.** Records wait in a queue of 1,024 for the writer thread. When the queue is full, the writer drops new records and counts them. The next record that gets in carries the count in `dropped`.
- **Writing a record does not log.**
- **What is built in and what is sent.** A release build leaves out all logs below warning. The Linux presets set `IV_LOG_LEVEL` to 5 (debug). So `--log-level debug` has something to send. `--log-level` sets what the program sends.
- **stderr** holds what no frame can carry: a bad argument, a failure to write stdout, an abort, or a report of a sanitizer. A fatal log goes to both of these places, because the process ends right after it.
- **The host must read stderr too.** Or it must send stderr to a file. A full pipe stops the process.

### 4.5 The streams' messages

This subsection describes the messages for streams.

Schema: [stream.fbs](../../../modules/logcat/wire/schema/stream.fbs), namespace `iv.logcat.stream.fb`, file identifier `IVST`. It is in `iv_logcat_wire`, because the app in WebAssembly needs it too.

```fbs
enum DeviceStatus : ubyte { Ready, Offline, Unauthorized, Other }
enum StreamStatus : ubyte { Starting, Running, Stopped }

table StreamError { code: ubyte; message: string (required); }  // ErrorCode of iv/base/Error.h
table Device { serial: string (required); status: DeviceStatus; }

// To the program.
table StartStream { serial: string (required); ticket: ulong; }
table StopStream {}
table RetryDevices {}

// From the program.
table DevicesChanged { devices: [Device]; error: StreamError; }
table StreamChanged {
  ticket: ulong;
  status: StreamStatus;
  error: StreamError;     // why it stopped, if not asked to
  file_path: string;      // of the CAPTURES volume; empty if none was made
}

union Body { StartStream, StopStream, RetryDevices, DevicesChanged, StreamChanged }
table Message { body: Body (required); }
root_type Message;
```

- Requests go to the program, and events come from it. A message in the wrong direction ends the connection.
- `file_path` is a path on the machine of the program. Only a program with `--streams` sends one. The viewer of such a program is the user's own.
- `DeviceStatus`, `StreamStatus`, and `Severity` are copies of C++ enums. A test checks that each value matches.

### 4.6 Rules of the pipes

This subsection gives the rules for reading and writing the pipes.

- Reading never waits for writing. Each side has a thread that only reads.
- The read thread of the program never waits for a file.
- One writer at a time on each pipe. A call to send only queues.

The buffer of a pipe is small. By default, it is about 64 KiB on Linux, 16 KiB on macOS, and 4 KiB on Windows. The buffer limits only how much is in the pipe at one time. It does not limit the size of a frame. A large frame goes in pieces, and the reader joins them. The danger is a deadlock. A deadlock happens when both sides write and neither reads. The rules above prevent it. A host must obey the same rules, and it must drain stderr.

### 4.7 Changes to the format

- A field is added only at the end of a table. A member is added only at the end of a union.
- The file identifier of a schema changes when a field changes what it means.

## 5. The program `iv_logcat_host`

This section describes the program `iv_logcat_host`, its command line, and its pipes. [apps/logcat-engine/Main.cpp](../../../apps/logcat-engine/Main.cpp) reads the arguments. Then it calls `StdioPipes::takeOver`. Then it makes the ports and runs `HostProgram`.

### 5.1 The command line

This subsection lists the options of `iv_logcat_host`.

`iv_logcat_host [options]`. Each option takes its value from the next word.

| Option | Meaning | Default |
|---|---|---|
| `--cache-folder <path>` | Where the caches of the `HOST` files are kept, by name | None: those files are read as text |
| `--threads <n>` | Threads that read and parse, from 1 to 256 | 4 |
| `--open-timeout <seconds>` | How long an open waits for a file that is not complete. The value is at least 1 | None: an open waits |
| `--log-level <name>` | `fatal`, `error`, `warning`, `info`, `debug` or `verbose` | `warning` |
| `--open-paths` | A viewer can name files of this machine (`FILES` volume). Their caches are kept beside the files | Off |
| `--streams` | The program streams from the devices of this machine. It needs `--capture-folder` | Off |
| `--capture-folder <path>` | Where captures are written. Used only with `--streams` | None |
| `--help` | The usage on stdout, then exit 0 | |

A wrong option, a missing value, a wrong value, or an option given twice gives the usage on stderr and exit 2. The program reads the arguments before it takes the pipes. So only `--help` writes to stdout.

**Exit codes:** 0 when stdin ended. 1 when a read or a write failed, or when a frame from the host was wrong. 2 when the arguments were wrong.

### 5.2 What a viewer can reach

This subsection says which files and devices a viewer can reach.

| Volume | Served when | Cache |
|---|---|---|
| `HOST` | Always: the files that the host added | Under `--cache-folder`, by name. Otherwise, none |
| `FILES` | Only with `--open-paths` | Beside the file, in `.iv_cache/` |
| `CAPTURES` | Only with `--streams` | Beside the capture |

The Python SDK never passes `--open-paths` or `--streams`. Otherwise, a viewer far away could read any file or device of the machine. The TypeScript SDK `Program` always passes `--open-paths`. The viewer in VSCode is the user's own. A server that serves other people must not use `Program` as it is.

### 5.3 The pipes

This subsection describes how the program takes over stdin and stdout.

`main` calls `StdioPipes::takeOver()` once, first.

- On POSIX, it copies fd 1 to a private descriptor. Then it points fd 1 at stderr. So a stray `printf`, or a library, cannot put bytes between frames. It ignores `SIGPIPE`. So a closed stdout is a failed write, not a death.
- On Windows, it does the same with the handles. It also sets stdin and the private copy to binary mode.
- `read` tries again after a signal. `write` continues after a short write, until all bytes are out.
- `PipeIn::cancel` wakes a read that waits. Then the read returns 0, as it does at the end.

`ReadLoop` reads 64 KiB at a time. `FrameWriter` takes a frame and a log in turn. So neither starves the other. A failed write calls `onBroken` once. After that, the writer drops everything.

## 6. The Python SDK on the program

This section describes the Python SDK. The SDK starts the program and talks to it.

The package `ivlogcat` ([sdk/python](../../../sdk/python)) is plain Python. It starts `iv_logcat_host`, one process for each `Engine`. It speaks the frames of section 4. Nothing in it is made for one specific version of Python.

```mermaid
flowchart LR
    subgraph host [The host process: Python]
        H[host code] -- post, add, complete --> E[Engine]
        H -- drain --> Q[queue of batches]
        VFS[VirtualFileSystem: the table]
        E -- stdin, one lock --> IN
        RD[stdout thread] --> Q
        RD -- FileWanted --> VFS
        RD -- LogRecord --> LG[logging: ivlogcat.engine]
        ER[stderr thread] --> LG
        VFS -- FileAdded and the others --> E
        RD -. on_wake .-> H
        VFS -. on_open .-> H
    end
    subgraph program [iv_logcat_host]
        IN[(stdin)] --> P[HostProgram]
        P --> OUT[(stdout)]
        P --> ERR[(stderr)]
    end
    OUT --> RD
    ERR --> ER
```

### 6.1 The interface

This subsection shows the public classes of the package.

```python
class Engine:
    def __init__(self, files: VirtualFileSystem, on_wake, cache_folder=None,
                 threads=4, program=None, log_level=None, close_wait=10.0): ...
    def post(self, request: bytes) -> None: ...
    def drain(self) -> Optional[bytes]: ...
    def close(self) -> None: ...        # also __enter__ and __exit__

class VirtualFileSystem:
    def __init__(self, timeout=None): ...
    def add(self, name, disk_path, identity) -> None: ...
    def complete(self, name) -> bool: ...
    def fail(self, name, why) -> bool: ...
    def remove(self, name) -> bool: ...
    def on_open(self, callback) -> None: ...
    def identity(self, name) -> str: ...
```

The package exports `Engine`, `EngineError`, `VirtualFileSystem`, and `wire`. The `wire` classes are the ones that `flatc` makes. A host that wants to look into a message can use them. See [_engine.py](../../../sdk/python/ivlogcat/_engine.py) and [_virtual_files.py](../../../sdk/python/ivlogcat/_virtual_files.py).

### 6.2 `Engine`

This subsection describes how `Engine` starts the program, and what its methods do.

- It finds the program in this order: the `program` argument (a path or a list of words), then the `IV_ENGINE_PROGRAM` variable, then `ivlogcat/bin/iv_logcat_host` (`.exe` on Windows). If none of them exists, it raises `EngineError`.
- It passes `--threads` and `--log-level`. It passes `--cache-folder` when a cache folder is given. It passes `--open-timeout` when `files` has a timeout, rounded up to whole seconds. With no `log_level`, it uses the level of the logger `ivlogcat.engine` when the engine starts.
- It never passes `--open-paths` or `--streams`. A viewer reaches the files that the host added, and no others.
- `post(request)` writes one frame of kind 0. It returns nothing. After `close`, it raises `ValueError`. It raises `EngineError` when the process ends or the pipe breaks.
- `drain()` gives the next batch, or `None`. A batch is the payload of one frame of kind 0. It is an `EventBatch`, or the `RequestErrorBody` of a refused request. After the process ends, it gives what is in the queue. Then it raises `EngineError`.
- The stdout thread calls `on_wake()` when the queue goes from empty to not empty. It also calls `on_wake()` once when the process ends. A host drains until `None` each time it wakes. So it loses no wake.
- `close()` closes stdin. It waits `close_wait` seconds for the program to end. After that wait, it kills the program. It joins both threads. It can be called twice.
- An `EngineError` has the exit code and the last lines of stderr in its message.
- A wrong frame from the program fails the engine, as a death does. It also kills the process. The host cannot trust what comes after the wrong frame.

### 6.3 `VirtualFileSystem`

This subsection describes how `VirtualFileSystem` keeps its table and sends changes.

- It keeps `name -> entry` under one lock. An entry has a disk path, an identity, and a state. The state is one of: coming, complete, or failed (with its text).
- `add`, `complete`, `fail`, and `remove` change the table. Each one writes its frame to each engine that is attached. They do this under the same lock. So the writes keep the order of the changes. `complete`, `fail`, and `remove` return `False` for a name that is not in the table. `identity` raises `KeyError` for that name.
- An `Engine` attaches when it starts. It gets `FileAdded` for each entry. Then it gets `FileCompleted` or `FileFailed` for each entry that is not coming.
- A `FileWanted` from a program calls `on_open(name)`. It does so only if the entry is still coming, and after the lock is released. Two engines can both ask for one file. The host handles that.
- The package never runs a callback of the host while it holds a lock.

### 6.4 Logs

This subsection describes how the Python SDK logs the messages from the program.

The record goes to `logging.getLogger("ivlogcat.engine")` at the level of its severity. Fatal maps to critical, and verbose maps to debug. Its `created` time is set from `time_ms`. A record with `dropped` above 0 comes after a warning. The warning says how many records were lost. The stderr thread logs each line as `ivlogcat.engine.stderr`, at error. A host that wants a file of these logs adds a handler to the logger.

### 6.5 The package

- `pyproject.toml` uses scikit-build-core. It builds `iv_logcat_host` with the CMake of the repository, and installs it in `ivlogcat/bin`. The wheel is `py3-none-<platform>`, for Python 3.9 and newer. Its only dependency is `flatbuffers==25.12.19`.
- In the build folder, `sdk/python/CMakeLists.txt` does four things. It copies the `.py` files. It runs `flatc --python` on the three schemas. It copies the Python library of FlatBuffers. It puts `iv_logcat_host` in `package/ivlogcat/bin/`.
- The example host [sdk/python/examples/host.py](../../../sdk/python/examples/host.py) serves tickets of zip files. Some files are encrypted with AES-GCM (`.enc`). It serves them over a WebSocket. It also has a JSON API for tickets, lists, and saves. It reports a failure to the engine as one fixed text. It logs the real error.

For the build and the tests, see [the development guide](../../development.md).

## 7. The TypeScript SDK and the app client

This section describes the TypeScript SDK, the app client, and the view bridge.

### 7.1 Blocks

This subsection shows the blocks in the webview and in the extension host.

```mermaid
flowchart LR
    subgraph Webview["A webview, or a web page"]
        TsUi["TypeScript UI"]
        Web["ivlogcat/web<br/>Viewer"]
        Client["WebAssembly: iv_logcat_client<br/>AppClient, app, RpcBridge, RemoteStreamer"]
    end
    subgraph ExtHost["The extension host, or a server"]
        Node["ivlogcat/node<br/>Program"]
    end
    subgraph Native["iv_logcat_host"]
        Engine["engine, CaptureService"]
    end
    TsUi <--> Web
    Web <-->|"view.fbs"| Client
    Web <-->|"kind and bytes<br/>postMessage, or a socket"| Node
    Node <-->|"stdin and stdout"| Engine
```

The caller relays messages between `Viewer` and `Program`. In VSCode, it uses `postMessage`. On a web page, it uses a socket. The SDK gives both ends the same two calls. For the UI in VSCode, see [the VSCode design](../vscode/DESIGN.md).

### 7.2 `ivlogcat/node`: `Program`

This subsection describes `Program`, which starts the program from Node.

```ts
interface ProgramOptions {
  captureFolder?: string;  // with it, the program streams
  cacheFolder?: string;
  logLevel?: LogLevel;     // default 'warning'
  threads?: number;        // 1 to 256
  program?: string | string[];
}
class Program {
  static start(options?: ProgramOptions): Program;
  send(kind: FrameKind, bytes: Uint8Array): void;  // kinds 0 and 3 only
  onMessage(listener: (kind: FrameKind, bytes: Uint8Array) => void): void;
  onLog(listener: (record: LogRecord) => void): void;
  onClose(listener: (why: string) => void): void;  // with the last 20 lines of stderr
  close(): Promise<void>;                           // waits up to 10 s, then kills
}
```

- It always passes `--open-paths` and `--log-level`. It passes `--streams --capture-folder` when there is a capture folder.
- It finds the program as the Python SDK does: `program`, then `IV_ENGINE_PROGRAM`, then `bin/` in the package.
- A call to `send` with another kind throws `RangeError`.
- It always reads stdout and stderr. It does not decode engine messages. It passes them on.

See [Program.ts](../../../sdk/typescript/src/node/Program.ts).

### 7.3 `ivlogcat/web`: `Viewer`

This subsection describes `Viewer`, which runs the app in WebAssembly for a page.

```ts
interface ViewerHost {
  send(kind: FrameKind, bytes: Uint8Array): void;  // on to the program
  chooseFiles(): Promise<string[]>;
  chooseSaveFile(suggestedName: string): Promise<string | undefined>;
  copyFile(source: string, destination: string): Promise<number>;  // bytes
  setClipboard(text: string): void;
}
class Viewer {
  static create(wasm: WasmSource, host: ViewerHost,
                options: { streams: boolean }): Promise<Viewer>;
  send(intent: Intent): void;
  onState(listener: (part: Section) => void): () => void;     // gives the newest of each state part first
  received(kind: FrameKind, bytes: Uint8Array): void;          // from the program
  closed(why: string): void;                                   // the program is gone
  dispose(): void;
}
```

`flatc` makes the types `Intent` and `Section` from `view.fbs`. The `Intent` types are object classes, such as `OpenPathsT`. The `Section` types are readers, which copy nothing. A `Section` is one **state part**: one part of the state, such as the files or the log. No `ViewerHost` method can call the viewer before that method returns. See [Viewer.ts](../../../sdk/typescript/src/web/Viewer.ts).

The only runtime dependency of the package is `flatbuffers` 25.9.23. npm does not have 25.12.19, which is the version of `flatc`. The TypeScript code of the two versions differs only for a table above 32 KB.

### 7.4 The app client

This subsection describes `AppClient` and the ports that it uses.

```mermaid
classDiagram
    class AppClient {
        +intent(bytes)
        +received(kind, bytes)
        +closed(why)
        +pump()
    }
    class ClientPort {
        <<interface>>
        +state(bytes)
        +toProgram(kind, bytes)
        +schedulePump()
        +chooseFiles(done)
        +chooseSaveFile(name, done)
        +copyFile(source, destination, done)
        +setClipboard(text)
    }
    class IntentReader { +read(bytes)$ optional Intent }
    class StateWriter { +write(section, state, tables) bytes }
    class TableControl
    ClientPort <|.. WasmPort
    AppClient ..> ClientPort
    AppClient ..> IntentReader
    AppClient --> StateWriter
    AppClient *-- TableControl
    AppClient *-- Runtime
    AppClient *-- RpcBridge
    AppClient *-- RemoteStreamer
    AppClient *-- LogcatEffects
```

- `AppClient` ([AppClient.h](../../../modules/logcat/client/include/iv/logcat/client/AppClient.h)) is portable C++. It has no thread and never waits. The tests use it natively, with a fake port. `WasmPort`, in `apps/logcat-webview`, is the only code that knows Emscripten.
- `AppClient` implements `Host` and `FileDialogs` for the effects. It makes those effects through the port. It adds two volumes that have no root: `FILES` and `CAPTURES`. So the explorer of the app stays empty. `CAPTURES` saves files with `copyFile`.
- `received` gives kind 0 to `RpcBridge`, and kind 3 to `RemoteStreamer`. Their wakes call `schedulePump`. `schedulePump` runs `pump` in a later task. It runs once for all the events that came.
- `pump` steps the runtime. It applies the intents one at a time. It lets each `TableControl` settle. Then it writes each state part. It sends a state part only when its bytes changed.
- `TableControl` does for a remote UI what `VirtualTable` and `RowTable` do for ImGui, with the same `TableScroll` and `TableSelect`. It keeps two things that the app does not keep: how many rows fit, and the track of the scroll bar.

### 7.5 The view bridge

This subsection describes the view bridge, the link between a TypeScript UI and the app in WebAssembly.

Schema: [view.fbs](../../../modules/logcat/client/schema/view.fbs), file identifier `IVVW`. It is FlatBuffers, because that is already a dependency. It makes C++ and TypeScript from one schema. It is small.

- TypeScript draws and takes input. C++ decides. TypeScript matches no pattern. It does no scroll or selection arithmetic.
- An intent is something that a user can do. Engine events, file lists, and save results are not intents. So TypeScript cannot send them.
- The UI owns the words, the layout, the icons, the shortcuts, and the wait for a pause in typing before `QuickApply`.

| Group | Intents |
|---|---|
| Files | `OpenPaths{paths, arrange}`, `FilesBrowse`, `FilesArrange`, `FilesMove`, `FilesRemove`, `FilesOpen`, `FilesCancel`, `FilesClose` |
| Filters | `FilterAdd`, `FilterChange`, `FilterRemove`, `FilterMove`, `FilterToggle`, `FiltersToggleAll`, `FiltersApply` |
| Quick filter | `QuickEdit{pid, tid, tag, message}`, `QuickApply`, `QuickClear`, `LevelToggle` |
| Search | `SearchEdit`, `SearchRegex`, `Search`, `SearchClear` |
| Tables | `TableResized`, `TableScrolled`, `TablePaged`, `TableToEnd`, `ThumbDragged`, `ThumbReleased`, `RowPressed`, `RowDragged`, `RowMenuOpened`, `SelectionStepped`, `CopySelection`, `BookmarkRow` |
| Bookmarks | `BookmarkPress`, `BookmarkRemove` |
| Stream | `DeviceChoose`, `StreamStart`, `StreamStop`, `DevicesRetry`, `StreamPause`, `StreamResume`, `StreamSave` |

| State part | Holds |
|---|---|
| `FilesSection` | The open paths and their order, the phase, the cache check, the lines loaded, the load bar, and the problems |
| `FiltersSection` | The items, the quick filter, the rejected and color errors, and whether Apply does something |
| `LogSection` | The row count, whether it follows, the selection, the thumb, the held rows, the row menu, the selected line, and the lines checked |
| `SearchSection` | The field, the regex, the refusal, the phase, the counts, and a table as in `LogSection` |
| `StreamSection` | The devices, the chosen one, the phase, the file, the counts, the errors, and whether Start does something |
| `BookmarksSection` | The line number, the tag, the message, and whether it is hidden |
| `NoticesSection` | How the last copy and the last save went |
| `UserColorsSection` | The 40 user colors of filters, sent once |

- The app sends each state part whole.
- The state holds the flags that the app calculates, such as whether Start does something. So TypeScript does not calculate them again.
- A table sends the rows that the app holds. Those are the rows in view, and some rows around them. There is no call to ask for rows.
- Text crosses as UTF-8 bytes. Spans count bytes. A cell is its bytes and its highlighted spans. TypeScript cuts the bytes at the spans. Then it decodes each part.
- A level's color is the number of a mark color. The UI maps that number to its theme.
- A filter's color is a user color: a hue and a shade, with a style. `UserColorsSection` gives the RGB of each of the 40, once. The UI draws from it, and keeps no copy. See [user colors](../user-colors/INTENT.md).

### 7.6 The WebAssembly build

This subsection describes how the WebAssembly build is made.

The preset `webview-release` sets `IV_WEB_THREADS` and `IV_BUILD_UI` to off. `apps/logcat-webview` builds `iv_client.js` and `iv_client.wasm`. Neither file needs `SharedArrayBuffer`. `npm run build` in `sdk/typescript` runs that build. Then it puts the module and the code that `flatc` makes into the package.

## 8. Results

This section gives the results of the measurements.

### 8.1 The static Linux build

This subsection gives the results for the static Linux build.

The preset `linux-musl-release` builds with GCC in an Alpine container. It links statically against musl. It sets `IV_BUILD_UI` to off. It sets a stack of 8 MiB for each thread. It uses mimalloc 3.7.2 (`IV_MIMALLOC`). The preset `linux-glibc-release` is the same build without `-static`. It runs on Ubuntu 24.04, and it is the baseline. See [scripts/linux_build.sh](../../../scripts/linux_build.sh).

The measurements ran on arm64. They ran in a virtual machine on a Mac with 10 CPUs and 4 GB. The build used GCC 14.2.0 and 6 workers. The input was 1 GB in 10 files, with 8.1 million lines.

- All 694 tests pass in Alpine, and in the glibc build on Ubuntu 24.04.
- The static binaries run on Ubuntu 20.04 and 24.04.

The table gives speed in seconds, from the middle of three rounds. "x" is the ratio against glibc in the same rounds.

| Case | glibc | musl alone, x | musl with mimalloc | x |
|---|---|---|---|---|
| Build the cache | 1.13 | 1.67 | 1.21 | 1.07 |
| Load from the cache | 0.07 | 1.00 | 0.06 | 0.86 |
| Plain filters | 0.51 | 1.09 | 0.57 | 1.12 |
| Mixed filters | 0.85 | 1.16 | 0.95 | 1.12 |
| Sparse filters | 0.39 | 1.31 | 0.56 | 1.44 |
| Search | 0.54 | 1.04 | 0.56 | 1.04 |

mimalloc reduces the extra cost of the cache build from 67% to 7%. Three cases stay more than 10% slower. Sparse filters are much slower. The probable cause is not profiled. `LiteralMatcher` scans with `std::memchr`. In musl, `std::memchr` is written in C. In glibc, it is written with vector instructions. x64 is not measured.

### 8.2 The app client

This subsection gives the measurements of the app client.

The measurements ran on an Apple silicon Mac. They used Node 24 and `webview-release` (`MinSizeRel`). The input was a file of 200,000 lines. The view showed 100 rows, and 300 rows were held. A listener decodes every cell.

| What | Value |
|---|---|
| `iv_client.wasm` | 902 KB, 384 KB with gzip, 296 KB with brotli |
| `iv_client.js` | 17 KB, 6 KB with gzip |
| `Viewer.create`, with the bytes in hand | 6 ms the first time, 2 ms after that |
| One scroll, `Viewer.send` | Median 0.6 ms, p95 1.1 ms, worst 3.1 ms |
| One step for rows that arrived | Worst 1.8 ms |

So the app runs on the main thread of the webview. A step fits well inside a 16 ms frame. A worker would add a copy and a `postMessage` to every intent and state.

### 8.3 Open points

This subsection lists the points that remain open.

- **Windows pipes.** The pipe buffer is 4 KiB by default. So a large frame is slow. Nobody measured it. A host that makes the pipe can ask for a larger buffer.
- **The Linux wheel.** The wheel must hold the static musl program. That lets it run on every distribution. No script yet builds the wheel in the container.
- **Windows paths in WebAssembly.** `std::filesystem` in WebAssembly does not split on `\`. The SDK sends paths with `/`. The program writes capture paths with `/`. Nobody tried this on Windows.
- **Past captures in a remote app.** The program does not list, save, or remove them. They need another pair of messages.
- **A host that never closes an `Engine`** keeps a process. When the process of the host ends, stdin closes and the program ends.
