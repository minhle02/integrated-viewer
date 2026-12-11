# Phase 6, step 4: devices out of the engine — design

**Status:** approved and implemented. Every build and ThreadSanitizer pass
(§7). The by-hand checks have not been done.

Step 4 of [../ARCHITECTURE.md §5](../ARCHITECTURE.md#5-order-of-work): row 5
of its table.

**The goal:** the engine only indexes, caches and queries logs. A capture
service beside it talks to the devices and writes each stream to a file. The
engine opens that file as one that is still growing.

The engine's ports and API, the wire and the app change. The screens do not, so
there is no mockup. The code below is pseudocode.

## 1. Summary

### 1.1 Why

| | As-is | To-be |
|---|---|---|
| Devices | `Session` watches them, and passes on `DeviceList` and `RetryDevices` | `CaptureService`, beside the engine |
| A stream | `StartStream`, `StopStream`, `StreamChanged`, and an `IngestThread` in the engine | `Streamer`, an interface the app calls |
| Making a capture | The engine, through `DeviceService` and `CaptureStore` | `CaptureService`, with the same two |
| Opening a capture | A load of its own kind, made by `StartStream` | `OpenFiles` of one file that `GrowingFiles` says is growing |
| How the engine hears of growth | `LiveInput` from its own thread | `LiveInput` from the `GrowingFiles` port |
| Engine ports | `files`, `executor`, `devices`, `captures`, `caches` | `files`, `executor`, `growing`, `caches` |
| Number of a stream | The load it began with (`run`) | A ticket the app gives |
| A page or host without devices | An engine that refuses `StartStream` | No `Streamer`, so there is nothing to ask |

### 1.2 Questions ARCHITECTURE.md left open

| Question | Answer | Reason |
|---|---|---|
| A request of its own for a capture, or `OpenFiles` | `OpenFiles` | The platform knows whether a file is being written, as it knows how to open it. The engine keeps one way to open |

### 1.3 Philosophy

- The engine queries logs; it does not manage devices.
- The app decides what is shown; the capture service only writes.
- The data does not pass through the app.
- A growing file is a file: the engine has no other way to open it.
- Only the first open of a capture follows it.
- A missing capability is a null port, never a failing one.
- A call from the app never waits.

## 2. High-level design

```mermaid
sequenceDiagram
    participant A as App
    participant C as CaptureService
    participant D as DeviceService
    participant E as Engine

    A->>E: CloseSession
    A->>C: start(serial, ticket)
    C->>C: CaptureStore::create()
    C-->>A: STARTING, with the file
    C->>D: openLogcat(serial)
    A->>E: OpenFiles(file)
    E->>C: follow(file)
    C-->>E: its extent so far
    C-->>A: RUNNING
    loop whole lines arrive
        C->>C: TempFile::append
        C-->>E: grew(extent)
        E-->>A: progress and rows, as now
    end
    A->>C: stop()
    C-->>E: grew(extent, ended)
    C-->>A: STOPPED
```

`openLogcat` and `follow` happen on different threads, in either order. Only
the engine's `follow` is certain to come after the file is made.

## 3. Low-level design

```mermaid
classDiagram
    class GrowingFiles {
        <<interface, ports>>
        +follow(file, listener) optional~FileExtent~
        +unfollow(listener)
    }
    class GrowthListener {
        <<interface, ports>>
        +grew(extent)
    }
    class Streamer {
        <<interface, api>>
        +start(serial, ticket)
        +stop()
        +retry()
        +drain() vector~StreamEvent~
    }
    class CaptureService {
        <<capture>>
    }
    class IngestThread {
        <<capture>>
    }
    class DeviceService {
        <<interface, ports>>
    }
    class CaptureStore {
        <<interface, ports>>
    }
    class Session {
        <<engine>>
    }
    class GrowthFeed {
        <<engine>>
    }

    Streamer <|.. CaptureService
    GrowingFiles <|.. CaptureService
    CaptureService *-- IngestThread
    CaptureService ..> DeviceService
    CaptureService ..> CaptureStore
    GrowthListener <|.. GrowthFeed
    Session ..> GrowingFiles
    Session *-- GrowthFeed
    LogcatEffects ..> Streamer
    StreamSource ..> Streamer
```

`CaptureService` is a new module, `modules/logcat/capture`
(`iv_logcat_capture`). It depends on the api, core (for `LineAssembler`) and
ports. The engine does not depend on it, nor it on the engine.

## 4. Pseudo code

### 4.1 The new port

```cpp
// How far a file that is being written goes. It replaces CaptureExtent.
struct FileExtent {
  uint64_t size = 0U;  // bytes that may be read
  bool ended = false;  // no more will come
};

class GrowthListener {
  // On any thread. It must return soon, and not call GrowingFiles.
  virtual void grew(const FileExtent& i_extent) = 0;
};

class GrowingFiles {
  // The extent of a new file, one being written or just written, the first time
  // it is asked for; i_listener is told how it goes on. Nothing for any other
  // file, and for a later ask.
  virtual std::optional<FileExtent> follow(const FileRef& i_file,
                                           GrowthListener& i_listener) = 0;
  // The listener is not called after this returns.
  virtual void unfollow(GrowthListener& i_listener) = 0;
};
```

**Why only the first time:** a followed load reads the file from its start and
writes its cache as it goes, so the file must have no cache yet. A later open,
from the explorer, reads the file as any other and goes on with its cache.

### 4.2 The streamer

```cpp
enum StreamStatus { STARTING, RUNNING, STOPPED };

struct StreamChanged {
  uint64_t ticket = 0U;
  StreamStatus status;
  std::optional<base::Error> error;  // why it stopped, if not asked to
  ports::FileRef file;               // empty if none could be made
};

using StreamEvent = std::variant<DeviceList, StreamChanged>;

class Streamer {
  // Ends the stream there is, and writes the log of the device to a new file.
  virtual void start(const std::string& i_serial, uint64_t i_ticket) = 0;
  virtual void stop() = 0;   // what it brought stays in its file
  virtual void retry() = 0;  // try to reach the devices again
  // The events waiting. Of DeviceList only the newest.
  virtual std::vector<StreamEvent> drain() = 0;
};
```

### 4.3 The capture service

```cpp
class CaptureService final : public Streamer,
                             public ports::GrowingFiles,
                             private ports::DeviceListener,
                             private IngestListener {
  CaptureService(DeviceService&, CaptureStore&, std::function<void()> i_wake);

  struct Capture {
    ports::FileRef file;
    FileExtent extent;
    bool asked = false;                    // followed once already
    GrowthListener* follower = nullptr;
    std::unique_ptr<IngestThread> ingest;  // null once it has ended
  };
  std::vector<Capture> m_captures;  // the last is the one asked for last
};
```

`start` drops the captures that have ended, cancels the one still running, and
starts a thread. `stop` cancels the last. Neither waits.

`IngestThread` is the engine's, with two differences. It makes the file itself,
as the browser's store may not be called from the page's main thread. And it
tells an `IngestListener` (made, started, grew, ended) where it posted to the
engine's looper. `grew` and `ended` give a `FileExtent`.

Waiting for a thread, for a log that is slow to open, moves from the engine's
destructor to the service's. The service must outlive the engine.

### 4.4 The engine

```cpp
void Session::open(std::vector<ports::FileRef> i_files) {  // also for close
  unfollow();                     // drops m_feed and m_extent
  m_refs = std::move(i_files);
  if (m_ports.growing && m_refs.size() == 1U) {
    auto feed = std::make_unique<GrowthFeed>(m_looper, ++m_followNumber);
    m_extent = m_ports.growing->follow(m_refs.front(), *feed);
    if (m_extent) m_feed = std::move(feed);
  }
  reload();  // Run(m_refs, m_extent): a followed load if there is an extent
}

void Session::on(const FileGrew& i_input) {  // LiveInput, from GrowthFeed
  if (i_input.follow == m_followNumber && m_extent) {
    m_extent = i_input.extent;
    m_run->grow(*m_extent);
  }
}
```

`Run`, `LoadPipeline`, `CaptureReader` and `CaptureTail` stay as they are, but
for the name of the extent.

### 4.5 The app

`LogcatEffects` is given a `Streamer*`, null where there are no devices. A
`StreamSource` turns its events into `ToStream` messages, and is added only
where there is a streamer.

```cpp
// Cmd
struct StartStream { std::string serial; uint64_t ticket; };
struct StopStream {};
struct RetryDevices {};

// StreamUpdate
on(StreamBegan):    forget(); ++ticket; phase = Starting
on(StreamReported): drop it unless shown and change.ticket == ticket
                    if STARTING and there is a file: out StreamLoadWanted{file}
                    ... the phases, as now
on(StreamClosed):   if active: out StreamStopWanted; forget()

// AppUpdate
StreamStartWanted:  closeLog()            // newLoad, CloseSession, clear
                    follow the log
                    StreamBegan
                    cmd StartStream{serial, ticket}
StreamLoadWanted:   newLoad(); cmd PostRequest{OpenFiles{{file}}}
```

Whatever replaces a stream now goes through `StreamClosed`, which stops it, as
the engine no longer does.

### 4.6 Wiring

| Where | Gets |
|---|---|
| Desktop | `CaptureService` over `AdbDeviceService` and `DiskTempFileStore`, as engine port `growing` and as the app's streamer |
| Web, with devices | The same, over `BrowserTransport` and the OPFS store |
| Web without devices, web remote, host engine, CLI | Nothing |

`Wiring::offersDevices()` becomes `Wiring::streamer()`.

## 5. Files to change

| Where | What |
|---|---|
| `ports` | New `GrowingFiles.h` |
| `logcat/api` | New `Streamer.h`, with `DeviceList` and `StreamChanged`. Remove the three stream requests and two events from `Request.h`, `Event.h`, `RequestCheck.cpp` |
| `logcat/wire` | Remove them from `logcat.fbs` and `Wire.cpp`. Identifier `IVLE` |
| `bridge/rpc` | `startsLoad` loses `StartStream` |
| `logcat/capture` | New: `CaptureService`, `IngestThread` (moved), `CMakeLists.txt` |
| `logcat/engine` | `Ports`, `Session`, `LiveInput`, `EventOutbox`. `DeviceFeed` becomes `GrowthFeed`. Remove `IngestThread`, `CaptureExtent.h` |
| `logcat/app` | `Cmd`, `LogcatEffects`, new `StreamSource`, `stream/*`, `AppUpdate` |
| `apps` | `desktop/Main.cpp`, `web/` (`Wiring`, `LocalWiring`, `RemoteWiring`, `WebApp`), `cli/Main.cpp` |
| `host` | A comment, and the `Ports` it builds |
| `tests` | §7. `FakeDevices.h` moves to `logcat/capture`; its in-memory store, which `CaptureReaderTest` uses too, to `logcat/engine/MemoryTempFileStore.h` |
| `docs` | `ARCHITECTURE.md`: step 4 built, its open question answered |

### 5.1 Order

One change. The two sub-steps planned could not be apart: the first would have
defined `DeviceList` and `StreamChanged` a second time.

## 6. Behaviour changes

| What | Effect |
|---|---|
| Starting a stream is two loads: an empty one, then the capture | None to see |
| The wire gets a new identifier | The web app and the host must be rebuilt together |
| A capture file that cannot be made | The log is empty and the error shown, as now. The engine is not told |
| A capture opened with other files | It is read as far as it went, and not followed |

## 7. Verification

| What | How |
|---|---|
| Writing a stream | New `CaptureServiceTest`, from `SessionStreamTest`: whole lines, a log that cannot be opened, a file that cannot take more, a file per stream, a slow open, devices and retry |
| `follow` | The first ask answers, a second does not; an empty file that is gone still answers; no call after `unfollow` |
| Following a file | `SessionStreamTest` keeps the filter, search, fetch and cache cases, with a fake `GrowingFiles` and a file in memory. No thread, so no timing |
| The app | `StreamUpdateTest` and `AppUpdateTest`: the ticket, when the capture is opened, what stops a stream |
| Together | `StreamThreadsTest`, `WebStreamTest` and `DesktopUiTest`, wired as in §4.6 |
| Builds | `macos-debug`, `macos-release`, `web-release`, clang-tidy, and `macos-tsan`, as this step moves threads |

**By hand, by you:** in the browser and on desktop, start a stream, pause,
stop, start again, open files while it runs, unplug the device while it runs,
and reopen a capture from past-streaming-data.
