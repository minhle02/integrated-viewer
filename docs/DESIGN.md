# Integrated Viewer: design

How the tool meets [INTENT.md](INTENT.md). The order of work is in [ROADMAP.md](ROADMAP.md).

**State of the code:** a skeleton that runs through the layers, plus the `threadtime` parser. Most of what follows is planned. Section 8 says which files exist.

**Contents:** [1 Layers](#1-layers) · [2 Class diagrams](#2-class-diagrams) · [3 Sequence diagrams](#3-sequence-diagrams) · [4 Engine](#4-engine) · [5 App and UI](#5-app-and-ui) · [6 Bootstrap](#6-bootstrap) · [7 Ownership and errors](#7-ownership-and-errors) · [8 Files and folders](#8-files-and-folders-roles-and-responsibilities) · [9 Performance](#9-performance) · [10 Toolchain](#10-toolchain)

## 1. Layers

### 1.1 Block diagram

Who does what while the viewer runs. Solid arrows are calls, dotted arrows are events or implementations.

```mermaid
flowchart TB
    subgraph front["Front end (UI thread)"]
        UI["<b>UI</b> : logcat/ui<br/>Draws the Model<br/>Turns input into messages"]
        APP["<b>App</b> : logcat/app<br/>Model, Msg, Update<br/>Scroll position, filter list, search text"]
    end

    subgraph engine["logcat/engine"]
        IM["<b>InputManager</b><br/>Accepts requests<br/>Rejects invalid, replaces stale"]
        SESSION["<b>Session</b><br/>Owns all log state<br/>Runs and cancels jobs<br/>Serves rows, sends events"]
        PROC["<b>BlockProcessor</b> (stateless)<br/>Filters and searches a block<br/>Reads rows"]
    end

    CORE["<b>Core</b> : logcat/core<br/>Parsing, line index, filter and search matching<br/>No I/O, no threads"]
    PORTS["<b>Ports</b> (interfaces)<br/>FileSystem, ByteSource, ByteSink,<br/>SpoolStore, DeviceService, Executor"]
    IMPL["<b>platform, device, adb</b><br/>Files, threads, sockets, ADB"]

    UI -->|messages| APP
    APP -->|view model| UI
    APP -->|requests| IM
    IM -->|valid, latest requests| SESSION
    SESSION -.->|"events: progress, counts, rows, errors"| APP
    SESSION -->|work on a block| PROC
    PROC --> CORE
    SESSION --> CORE
    SESSION --> PORTS
    PROC --> PORTS
    IMPL -.->|implements| PORTS
```

### 1.2 Roles and responsibilities

| Layer | Owns | Responsible for | Never |
|---|---|---|---|
| UI | widget-only state | drawing, turning input into `Msg` | reads files, holds more log data than it shows |
| App | filter list, file order, scroll position, search text, selection, bookmarks, visible rows | `Update::apply`, sending requests | parses or filters |
| `InputManager` | the queue of waiting requests | rejecting requests that are wrong in themselves, replacing stale ones | blocks the caller, touches log data |
| `Session` | current filters, open files, filtered blocks, search hits, run number | jobs and their threads, cancellation, merging results, serving rows, putting row reads before scans, limiting the event rate | parses or filters itself |
| `BlockProcessor` | nothing between calls | filtering and searching one block, reading rows | keeps state, starts threads |
| Core | nothing shared | parsing, line indexing, filter and search matching | does I/O |
| Ports | interfaces only | describing what the engine needs from outside | contain implementations |

- Requests go down through `InputManager`. Events come back from `Session` directly.
- `InputManager`, `Session` and `BlockProcessor` are classes in one module, `logcat/engine`.

### 1.3 Module dependencies

Who may include whom. Each module is its own CMake library, so the build enforces this. `iv_base` and the standard library are allowed everywhere and are not drawn.

```mermaid
flowchart TB
    APPS["apps/*"]
    LUI["iv_logcat_ui"]
    LAPP["iv_logcat_app"]
    LENG["iv_logcat_engine"]
    LCORE["iv_logcat_core"]
    KIT["iv_ui_kit"]
    PORTS["iv_ports"]
    DEV["iv_device"]
    PLAT["iv_platform"]
    ADB["iv_adb"]

    APPS -->|create and wire| LUI
    APPS --> PLAT
    APPS --> DEV
    LUI --> LAPP
    LUI --> KIT
    LAPP --> LENG
    LENG --> LCORE
    LENG --> PORTS
    DEV --> PORTS
    DEV --> ADB
    PLAT --> PORTS
    PLAT --> ADB
```

| Library | May depend on | Must not contain |
|---|---|---|
| `iv_base` | standard library only | feature-specific code |
| `iv_ports` | nothing else | implementations |
| `iv_logcat_core` | regex library | I/O, threads, UI |
| `iv_logcat_engine` | `iv_logcat_core`, `iv_ports` | UI, OS calls |
| `iv_logcat_app` | `iv_logcat_engine` public API | ImGui, OS calls |
| `iv_logcat_ui` | `iv_logcat_app`, `iv_ui_kit`, Dear ImGui | log processing |
| `iv_ui_kit` | Dear ImGui | anything logcat-specific |
| `iv_adb` | nothing else; defines the transport interface it needs | anything feature-specific, OS calls |
| `iv_device` | `iv_ports`, `iv_adb` | anything feature-specific, OS calls |
| `iv_platform` | `iv_ports`, `iv_adb`, OS | anything feature-specific, UI |

- Features depend on `ports`, never on `platform`. `platform` depends on no feature.
- `iv_device` provides device tracking and streams. Logcat uses it now, shell and scrcpy can later.
- A new UI toolkit can reuse everything from `iv_logcat_app` down, or only the engine.
- The command-line tool uses the engine directly, which also proves the separation.

## 2. Class diagrams

Names and signatures of classes that do not exist yet are a first proposal and may change as they are written. Types are shortened: `std::` is left out, and every `expected` carries `base::Error`.

### 2.1 Engine

```mermaid
classDiagram
    direction LR

    class InputManager {
        +post(Request) expected~void~
        +wait(stop_token) optional~Request~
    }
    class Session {
        +Session(Ports, InputManager, wake)
        +drain() vector~Event~
        +shutdown() void
        -m_filters FilterSet
        -m_rows RowMap
        -m_hits vector~SearchHitBlock~
        -m_runNumber uint64_t
    }
    class BlockProcessor {
        +filterBlock(BlockPosition, bytes) FilteredBlock$
        +searchBlock(bytes, FilteredBlock, SearchMatcher) SearchHitBlock$
        +readRows(ByteSource, FilteredBlock, lines) expected~vector~$
    }
    class BlockReader {
        +BlockReader(ByteSource, blockSize)
        +next(buffer) expected~Block~
    }
    class RowMap {
        +add(FilteredBlock) void
        +rowCount() uint64_t
        +find(row) optional~RowLocation~
        +rowOf(LineId) optional~uint64_t~
    }
    class Ports {
        <<struct>>
        +files FileSystem
        +spool SpoolStore
        +devices DeviceService
        +executor Executor
    }
    class FilteredBlock {
        <<struct>>
        +position BlockPosition
        +byteCount uint64_t
        +lines LineIndex
        +visibleBits vector~uint64_t~
    }
    class SearchHitBlock {
        <<struct>>
        +block FilteredBlock
        +hitBits vector~uint64_t~
    }
    class Request {
        <<variant>>
        OpenFiles
        StartStream
        StopStream
        CloseSession
        SetFilters
        SetStyles
        FetchRows
        Search
        SaveStream
    }
    class Event {
        <<variant>>
        DeviceList
        StreamState
        LoadProgress
        RowCountChanged
        RowsReady
        SearchProgress
        SaveDone
        EngineError
    }

    Session --> InputManager : takes requests
    InputManager ..> Request : queues
    Session ..> Event : produces
    Session ..> BlockProcessor : uses
    Session --> Ports : borrows
    Session *-- RowMap
    Session ..> BlockReader : each load worker uses one
    RowMap o-- FilteredBlock : shared, immutable
    Session o-- SearchHitBlock
    BlockProcessor ..> FilteredBlock : creates
    SearchHitBlock --> FilteredBlock
```

### 2.2 Core and shared data

`LineId` and `Row` belong to the engine's public headers. The rest is in `logcat/core`.

```mermaid
classDiagram
    direction LR

    class LogLineParser {
        +parse(string_view) optional~LogLine~$
    }
    class LogLine {
        <<struct>>
        +time string_view
        +pid uint32_t
        +tid uint32_t
        +level LogLevel
        +tag string_view
        +message string_view
    }
    class LineIndex {
        +feed(span chunk) void
        +lineCount() uint64_t
        +locate(lineNumber) optional~LineLocation~
    }
    class LineBits {
        +create(lineCount) vector$
        +set(bits, line) void$
        +test(bits, line) bool$
        +countBefore(bits, line) uint64_t$
        +count(bits) uint64_t$
        +findNth(bits, index) optional~uint64_t~$
    }
    class LineLocation {
        <<struct>>
        +offset uint64_t
        +endOffset uint64_t
        +skipCount uint32_t
    }
    class FilterSet {
        <<struct>>
        +filters vector~Filter~
        +quick Predicate
    }
    class Filter {
        <<struct>>
        +id FilterId
        +kind FilterKind
        +enabled bool
        +when Predicate
        +style optional~Style~
    }
    class Predicate {
        <<struct>>
        +levels LevelMask
        +pid optional~uint32_t~
        +tid optional~uint32_t~
        +tag optional~TextMatch~
        +message optional~TextMatch~
    }
    class TextMatch {
        <<struct>>
        +pattern string
        +isRegex bool
        +ignoreCase bool
    }
    class TextMatcher {
        +TextMatcher(TextMatch)
        +matches(string_view) bool
    }
    class FilterEvaluator {
        +FilterEvaluator(FilterSet)
        +isVisible(LogLine) bool
        +styleOf(LogLine) optional~Style~
    }
    class SearchQuery {
        <<struct>>
        +mode SearchMode
        +fields Predicate
        +line optional~TextMatch~
    }
    class SearchMatcher {
        +SearchMatcher(SearchQuery)
        +matches(rawLine, LogLine) bool
    }
    class LineId {
        <<struct>>
        +segment uint32_t
        +line uint64_t
    }
    class Row {
        <<struct>>
        +id LineId
        +time string
        +pid uint32_t
        +tid uint32_t
        +level LogLevel
        +tag string
        +message string
        +style optional~Style~
    }

    LogLineParser ..> LogLine : returns
    LineIndex ..> LineLocation : returns
    FilterSet *-- Filter
    Filter *-- Predicate
    Predicate *-- TextMatch
    FilterEvaluator ..> FilterSet : compiled from
    FilterEvaluator *-- TextMatcher
    SearchMatcher ..> SearchQuery : compiled from
    SearchMatcher *-- TextMatcher
    SearchQuery *-- Predicate
    Row *-- LineId
```

- `LogLine` holds views into the block being read. `Row` owns its text, because it leaves the engine.
- `FilterEvaluator` and `SearchMatcher` compile each regex once, when they are created.
- `Row::style` and the use of `FilterEvaluator` in `BlockProcessor` arrive with filters (M2). Until then a line is visible if it parses.

### 2.3 Ports and implementations

The methods of `SpoolStore`, `DeviceService` and `Executor` are not designed yet.

```mermaid
classDiagram
    direction TB

    class FileSystem {
        <<interface>>
        +open(path) expected~ByteSource~
        +create(path) expected~ByteSink~
    }
    class ByteSource {
        <<interface>>
        +size() uint64_t
        +read(offset, buffer) expected~size_t~
    }
    class ByteSink {
        <<interface>>
        +append(bytes) expected~void~
    }
    class SpoolStore {
        <<interface>>
    }
    class DeviceService {
        <<interface>>
    }
    class Executor {
        <<interface>>
        +post(Task) void
    }
    class Task {
        <<interface>>
        +priority() TaskPriority
        +run() void
    }
    class Transport {
        <<interface>>
    }
    class StdFileSystem
    class TempSpoolStore
    class ThreadPool
    class AdbDeviceService
    class AdbClient
    class SocketTransport

    FileSystem ..> ByteSource : opens
    FileSystem ..> ByteSink : creates
    SpoolStore ..> ByteSink : creates
    FileSystem <|.. StdFileSystem
    SpoolStore <|.. TempSpoolStore
    Executor <|.. ThreadPool
    Executor ..> Task : runs
    DeviceService <|.. AdbDeviceService
    AdbDeviceService --> AdbClient
    AdbClient --> Transport
    Transport <|.. SocketTransport
```

| Interface | Desktop | Web (later) |
|---|---|---|
| `FileSystem`, `ByteSource` | `platform`: block reads | browser file read in a worker |
| `SpoolStore`, `ByteSink` | `platform`: temporary files | bounded memory buffer |
| `DeviceService` | `device`: ADB server on `localhost:5037` | WebUSB or WebSocket bridge |
| `Executor` | `platform`: thread pool | pthreads (Web Workers) |

`ByteSource` only reads and `ByteSink` only appends. Today `FileSystem` has `open` alone, and `create` arrives with saving.

### 2.4 App and UI

```mermaid
classDiagram
    direction LR

    class Model {
        <<struct>>
        +files
        +filters FilterSet
        +searchQuery SearchQuery
        +scrollAnchor LineId
        +rows vector~Row~
        +selection
        +bookmarks
        +progress
        +devices
        +following bool
    }
    class Msg {
        <<variant>>
    }
    class Cmd {
        <<variant>>
    }
    class Update {
        +apply(Model, Msg) pair$
    }
    class Runtime {
        +Runtime(InputManager, Session)
        +dispatch(Msg) void
        +step() void
        +model() Model
    }
    class LogView {
        +draw(Model, Dispatch) void$
    }
    class VirtualTable {
        <<widget>>
    }
    class Window {
        +frame(Runtime) bool
        +waker() function
    }

    Runtime *-- Model
    Runtime ..> Update : calls
    Runtime ..> Cmd : executes
    Update ..> Msg : reads
    Update ..> Cmd : returns
    LogView ..> Model : reads
    LogView ..> Msg : emits
    LogView ..> VirtualTable : draws with
    Window --> Runtime : drives
```

`Update::apply` returns `std::pair<Model, std::vector<Cmd>>`.

## 3. Sequence diagrams

One per user action. In all of them:

- **App** means `Runtime` and `Update` together. Everything left of `InputManager` runs on the UI thread.
- A solid arrow is a call or a request. A dotted arrow is a reply or an event.
- "Event" arrows are collected by `Session::drain()` after the engine wakes the UI.

### 3.1 Start the app

```mermaid
sequenceDiagram
    actor U as User
    participant M as Main
    participant P as Provider
    participant W as Window
    participant A as App
    participant IM as InputManager
    participant S as Session

    U->>M: launch
    M->>P: create platform services
    M->>W: create window
    M->>P: create ADB client and device service
    M->>IM: create
    M->>S: create (ports, input, waker)
    M->>A: construct Runtime (input, session)
    A->>IM: SetFilters (the initial filter set)
    IM->>S: SetFilters, stored for the next run
    S-->>A: DeviceList (empty or an error if adb is missing)
    loop every frame that has something to do
        M->>W: frame(runtime)
        W->>A: step
    end
```

### 3.2 Open files

```mermaid
sequenceDiagram
    actor U as User
    participant UI
    participant A as App
    participant IM as InputManager
    participant S as Session
    participant W as Load workers
    participant P as Ports

    U->>UI: choose files
    UI->>A: FilesChosen
    A->>A: sort by name
    A-->>UI: file list
    U->>UI: reorder if needed, then Open
    UI->>A: OpenConfirmed
    A->>IM: OpenFiles (ordered paths)
    IM->>S: OpenFiles
    S->>S: drop old state, new run number
    S->>W: start, viewed file first
    loop each file, 4 MB at a time
        W->>P: read
        P-->>W: bytes
        W->>W: BlockProcessor filterBlock
        W-->>S: FilteredBlock
        S-->>A: RowCountChanged, LoadProgress
    end
    A->>IM: FetchRows (the visible window)
    IM->>S: FetchRows
    S-->>A: RowsReady
    A-->>UI: updated Model
```

The first `FetchRows` is sent as soon as there are rows, long before the load ends. See 3.5.

### 3.3 Apply a filter change

Adding, editing, enabling or disabling a positive, negative or quick filter.

```mermaid
sequenceDiagram
    actor U as User
    participant UI
    participant A as App
    participant IM as InputManager
    participant S as Session
    participant W as Load workers

    U->>UI: edit a filter, press Apply or Enter
    UI->>A: FiltersApplied
    A->>IM: SetFilters (the whole set)
    alt invalid, such as a bad regex
        IM-->>A: error
        A-->>UI: show it, keep the current results
    else valid
        IM->>IM: drop waiting fetch, search and style requests
        IM->>S: SetFilters
        S->>W: request stop (load and search)
        S->>S: new run number, discard blocks and hits
        S->>W: start from the first byte of every file
        W-->>S: late result of the old run
        S->>S: ignore it
        W-->>S: FilteredBlock
        S-->>A: RowCountChanged (new run)
        A->>IM: FetchRows (anchored on the line in view)
        IM->>S: FetchRows
        S-->>A: RowsReady
        A-->>UI: updated Model
    end
```

`Session` does not wait for old workers to finish. Their results carry an old run number and are dropped. During streaming, the new run reads the spool from its start and then continues with new data.

### 3.4 Change a color or reorder filters

```mermaid
sequenceDiagram
    actor U as User
    participant UI
    participant A as App
    participant IM as InputManager
    participant S as Session

    U->>UI: change a color, a color filter or the order
    UI->>A: StylesChanged
    A->>IM: SetStyles (the whole set)
    IM->>S: SetStyles
    S->>S: replace the filter set, same run, no reload
    A->>IM: FetchRows (same window)
    IM->>S: FetchRows
    S-->>A: RowsReady with new colors
    A-->>UI: updated Model
```

### 3.5 Scroll, drag the scrollbar or go to a line

```mermaid
sequenceDiagram
    actor U as User
    participant UI
    participant A as App
    participant IM as InputManager
    participant S as Session
    participant F as Row fetch
    participant W as Load workers
    participant P as Ports

    U->>UI: wheel, drag or go to line
    UI->>A: ScrollMoved
    A-->>UI: new position now, placeholder rows
    A->>IM: FetchRows (view, first row or anchor, count)
    Note over IM: a newer FetchRows replaces a waiting one
    IM->>S: FetchRows
    alt rows already cached
        S-->>A: RowsReady
    else must be read
        S->>W: raise flag, pause after the current block
        S->>F: read
        F->>P: read the 64-line groups
        P-->>F: bytes
        F->>F: BlockProcessor readRows
        F-->>S: rows
        S->>W: clear flag, continue
        S-->>A: RowsReady
    end
    A-->>UI: updated Model
```

A target that is not loaded yet is remembered, its file is loaded next, and the rows are sent when ready.

### 3.6 Search

```mermaid
sequenceDiagram
    actor U as User
    participant UI
    participant A as App
    participant IM as InputManager
    participant S as Session
    participant W as Search workers
    participant P as Ports

    U->>UI: fill in a query, press Enter
    UI->>A: SearchStarted
    A->>IM: Search (query)
    alt invalid regex
        IM-->>A: error
    else valid
        IM->>S: Search
        S->>W: stop the previous search, if any
        S->>S: copy the list of filtered blocks
        S->>W: start
        loop each copied block that has visible lines
            W->>P: read
            P-->>W: bytes
            W->>W: BlockProcessor searchBlock
            W-->>S: SearchHitBlock
            S-->>A: SearchProgress (hits, files covered)
        end
        A->>IM: FetchRows (results view)
        IM->>S: FetchRows
        S-->>A: RowsReady (results view)
        A-->>UI: results panel
    end
```

Blocks that finish loading after Enter was pressed are not part of this search.

### 3.7 Click a search result

```mermaid
sequenceDiagram
    actor U as User
    participant UI
    participant A as App
    participant IM as InputManager
    participant S as Session

    U->>UI: click a result
    UI->>A: ResultClicked (LineId)
    A->>IM: FetchRows (main view, anchored on LineId)
    IM->>S: FetchRows
    S->>S: row = visible lines before this one
    S-->>A: RowsReady with the anchor's row number
    A-->>UI: main view scrolled and the line selected
```

No separate "jump" request is needed.

### 3.8 Start streaming from a device

```mermaid
sequenceDiagram
    actor U as User
    participant UI
    participant A as App
    participant IM as InputManager
    participant S as Session
    participant I as Ingest thread
    participant P as Ports
    participant W as Load workers

    S-->>A: DeviceList (whenever devices change)
    U->>UI: select a device, press Start
    UI->>A: StreamStartClicked
    A->>IM: StartStream (device)
    IM->>S: StartStream
    S->>S: drop old state, new run number
    S->>I: start
    I->>P: open logcat on the device
    S-->>A: StreamState (running)
    loop while the device sends
        P-->>I: bytes
        I->>P: append to the spool (ByteSink)
        I-->>S: new complete lines
        S->>W: filter the new block
        W-->>S: FilteredBlock
        S-->>A: RowCountChanged (about 30 per second at most)
        opt following the newest line
            A->>IM: FetchRows (last rows)
            IM->>S: FetchRows
            S-->>A: RowsReady
            A-->>UI: updated Model
        end
    end
    opt device disconnects or adb fails
        I-->>S: stream ended
        S-->>A: StreamState (stopped, reason)
    end
```

### 3.9 Pause and resume

```mermaid
sequenceDiagram
    actor U as User
    participant UI
    participant A as App
    participant IM as InputManager
    participant S as Session

    U->>UI: Pause, or scroll up
    UI->>A: Paused
    A->>A: following = false
    Note over S: capture and filtering continue
    S-->>A: RowCountChanged
    A-->>UI: scrollbar updates, rows stay still
    U->>UI: Resume
    UI->>A: Resumed
    A->>A: following = true
    A->>IM: FetchRows (last rows)
    IM->>S: FetchRows
    S-->>A: RowsReady
    A-->>UI: newest rows
```

### 3.10 Stop streaming

```mermaid
sequenceDiagram
    actor U as User
    participant UI
    participant A as App
    participant IM as InputManager
    participant S as Session
    participant I as Ingest thread

    U->>UI: Stop
    UI->>A: StreamStopClicked
    A->>IM: StopStream
    IM->>S: StopStream
    S->>I: request stop
    I-->>S: last complete lines
    S-->>A: StreamState (stopped)
    A-->>UI: captured log stays open
```

The captured log can still be scrolled, filtered, searched and saved.

### 3.11 Add a bookmark and jump to it

```mermaid
sequenceDiagram
    actor U as User
    participant UI
    participant A as App
    participant IM as InputManager
    participant S as Session

    U->>UI: bookmark a line
    UI->>A: BookmarkToggled
    A->>A: keep LineId and a copy of the text
    A-->>UI: marked
    U->>UI: click a bookmark
    UI->>A: BookmarkClicked
    A->>IM: FetchRows (main view, anchored on LineId)
    IM->>S: FetchRows
    alt line is visible
        S-->>A: RowsReady at that line
    else hidden by the filters
        S-->>A: RowsReady at the next visible line
    end
```

The engine knows nothing about bookmarks.

### 3.12 Save the streamed log

```mermaid
sequenceDiagram
    actor U as User
    participant UI
    participant A as App
    participant IM as InputManager
    participant S as Session
    participant W as Save worker
    participant P as Ports

    U->>UI: Save, choose a destination
    UI->>A: SaveConfirmed
    A->>IM: SaveStream (path)
    IM->>S: SaveStream
    S->>S: note how much has been captured
    S->>W: start
    W->>P: create the destination (ByteSink)
    loop each temporary segment, up to the noted length
        W->>P: read
        P-->>W: bytes
        W->>P: append unchanged
    end
    W-->>S: done or failed
    alt succeeded
        S-->>A: SaveDone
    else failed, such as a full disk
        S-->>A: EngineError
    end
```

The stream keeps running during a save. The bytes are copied as received, including lines that do not parse.

### 3.13 Close the session or quit

```mermaid
sequenceDiagram
    actor U as User
    participant M as Main
    participant A as App
    participant IM as InputManager
    participant S as Session
    participant W as All threads

    alt close the session
        U->>A: Close
        A->>IM: CloseSession
        IM->>S: CloseSession
        S->>W: request stop
        S->>S: discard blocks, hits and temporary files, keep the current filters
        S-->>A: RowCountChanged (0)
    else quit
        U->>M: close the window
        M->>S: shutdown
        S->>W: request stop on all
        S->>W: join
        M->>M: objects destroyed in reverse order
    end
```

## 4. Engine

### 4.1 Requests and events

The app posts requests to `InputManager` and drains events from `Session`. No call blocks the UI thread.

| Request | While one of the same kind is waiting |
|---|---|
| `FetchRows` | replace the one for the same view |
| `SetFilters` | replace it, and drop waiting `SetStyles`, `FetchRows` and `Search` |
| `SetStyles` | replace it |
| `Search` | replace it |
| `OpenFiles`, `SaveStream`, stream control, `CloseSession` | keep all, in order |

- `Session` holds the latest filter set in memory, and `OpenFiles` and `StartStream` use it. The engine never stores filters.
- `SaveStream` copies the captured stream. It is not filtered.
- `SetFilters` changes which lines are shown and starts a new run. `SetStyles` changes colors or order only.
- `OpenFiles` carries files already in time order, oldest first. The engine never sorts.
- `FetchRows` names a view (log or search results), a count, and either a first row or an anchor line.
- Stale requests are replaced, not delayed by a timer.
- `InputManager` rejects what is wrong in itself, such as an invalid regex or an empty file list.
- `Session` clamps a row past the end instead of rejecting it, because the row count changes during loading.
- Events carry copies, never references into engine memory.
- Every load has a run number, and every search a search number. The app ignores events older than the newest it has seen.
- `RowsReady` gives the run number, view, first row, total row count, rows, and the row number of the anchor.
- `RowCountChanged` and progress events are limited to about 30 per second.

### 4.2 Loading

> Loading has been redesigned: see [features/session-engine/DESIGN.md](features/session-engine/DESIGN.md). Files are no longer loaded 4 at a time, rows are only appended, and the viewed file is not loaded first.

- **Files are read with `read()` in 4 MB blocks**, not memory-mapped. An unfinished last line is carried into the next block, so a block always ends on a line boundary. A line longer than a block is still read whole.
- **4 workers, one file each** (configurable). A very large single file would need splitting into ranges, which is not designed.
- **Results are sent after every block**, and the file being viewed is loaded first.
- A session is an ordered list of **segments** (files). `LineId` is `(segment, line within segment)`, and rows are ordered by segment, then line.
- Files finish out of order, so the view stays pinned to a `LineId` while rows appear above it.
- The global line number is shown once all earlier files are loaded.
- Each block produces one `FilteredBlock`, which never changes after it is published. `RowMap` holds them as `std::shared_ptr<const FilteredBlock>`, so a reader can copy the map while the load adds to it.
- The log text itself is never kept in memory.
- `LineIndex` is built per block and stores the offset of every 64th line. Reaching a line means reading from the nearest one and skipping at most 63 lines. `locate` returns where that group starts and ends, so it can be read in one call.

### 4.3 Parsing

- `LogLineParser` returns views into the block, without allocating.
- `time` stays as text. It is converted to a number only if a feature needs to compare times.
- A line that does not parse is ignored without a warning, including `--------- beginning of main` and damaged lines.
- Lines are never sorted by time, since the year is often missing. The order is segment order, then line order.

### 4.4 Filtering

The rules are in INTENT.md, section 5.2.

- Visibility is computed once per line during the load and stored as one bit.
- Color is computed only for the rows being displayed.

### 4.5 Search

- Blocks with no visible lines are skipped. The others are read again, since text is not kept.
- Hits are one bit per line, sent block by block.
- A regex runs on one line at a time, so it cannot match across lines.
- A new search cancels only the search. A new filter cancels the load and the search, and clears the results.
- The results panel is a second filtered view: lines that pass the filters and match the search.

### 4.6 Reading rows

```
row -> file (per-file counts) -> block (running totals) -> line (set bits)
    -> 64-line group (LineIndex) -> read, skip, parse
```

Everything before the read is in memory.

- **Row reads take priority over loading and search.** Workers check a flag between blocks and wait while a fetch is running (`std::atomic::wait`).
- Rows in the same group share one read. Recently read groups are cached, and one screen is read ahead.
- Rows are read from the original files. **Later, if measurements justify it,** matches may also be written to a temporary file while they are sparse (starting guess: under 5% of a file's lines), so scattered rows become adjacent.

### 4.7 Threads and cancellation

> A newer proposal replaces parts of this section: see [features/session-engine/DESIGN.md](features/session-engine/DESIGN.md).

| Thread | Role |
|---|---|
| UI | Runs the app loop. Only posts requests and drains events. |
| Session | Sole owner of session state. Takes requests, merges worker results. |
| Load, search and save workers | Process blocks. Share nothing that changes. |
| Row fetch | Reads and parses the rows on screen. |
| Ingest (per stream) | Reads ADB bytes, appends them to the spool, reports new data. |

- Cancellation uses `std::stop_token`, checked between blocks. All workers are told to stop before any is joined.
- A read already in progress cannot be interrupted, so the UI thread never waits for a worker.
- Threading sits behind `Executor`, so tests can run on one thread.

### 4.8 Live streaming

- Incoming bytes are appended to temporary files (the spool) and processed like file blocks.
- The spool is split into segments of 100 MB, cut at line boundaries, so a reload runs on all workers as it does for opened files. Saving joins them into one file.
- **(proposed)** Nothing is dropped, so that Save always writes the whole capture. If the disk fills up, the stream stops with a message and what was captured stays.
- The spool is deleted when the session is closed or replaced, and on quit. A running save finishes before a close or replace deletes it.
- **(proposed)** On desktop, speak the ADB server's socket protocol instead of parsing the output of an `adb` child process. It gives device tracking directly and can later serve shell and scrcpy. `adb` must still be installed to start the server.

## 5. App and UI

### 5.1 App layer (Elm Architecture)

```
wait for input or engine wake
turn both into Msg values -> Update::apply -> run Cmds
draw the frame
```

- **The Model holds UI state only.** The log stays in the engine, so updating the Model stays cheap.
- A **Cmd** describes an effect. `Runtime` executes it, usually by posting a request.
- Session events become `Msg` values, so `Update::apply` is the only place state changes, and can be tested without a window or a device.
- File order is decided here: alphabetical by default, changeable by the user. A new order means opening the files again.
- Short-lived widget state, such as column widths during a drag, may stay inside ImGui.
- The scroll position is anchored to a `LineId`.
- Filters and bookmarks belong here, not in the engine. Storing them is not designed yet, and must go through an interface so this layer makes no OS calls.
- Bookmarks keep a copy of the line text, so they can be shown without the engine.
- The app redraws only when something happens, with a few extra frames for ImGui to settle.

### 5.2 UI (Dear ImGui)

- **Custom virtual scrolling is required.** ImGui scroll positions are `float`, which loses precision long before tens of millions of rows. The table draws a window of rows and drives its own scrollbar with a 64-bit row index.
- **(proposed)** SDL3 with OpenGL 3 on desktop and WebGL 2 on web. OpenGL is deprecated on macOS, so a Metal backend may be needed later.
- The log view and the search results use the same table component, which lives in `ui-kit` with the theme.
- A file list shows the load order and lets the user change it.
- The log panel is self-contained, ready for a layout shared with shell and scrcpy.

### 5.3 Scrolling

- The UI never reads the disk. The position moves at once, and rows not yet received are drawn as placeholders.
- The newest request wins. A fling does not queue the positions it passed.
- A few screens around the position are cached.
- The scrollbar range is frozen while dragging.
- On a 1,000 pixel scrollbar with 75 million rows, one pixel is 75,000 rows, so wheel, keyboard, go to line and search results are needed for fine movement.

```
thumbHeight = max(MIN_HEIGHT, track * visible / total)
thumbTop    = (track - thumbHeight) * firstRow / (total - visible)
dragging:     firstRow = thumbTop / (track - thumbHeight) * (total - visible)
```

There is no scrollbar when `total <= visible`. ImGui's internal `ScrollbarEx` accepts 64-bit values, though internal functions can change between versions.

## 6. Bootstrap

Modules receive their dependencies through constructors. Each app has factories that create the objects, and its `Main.cpp` owns them. There is no service locator and no DI framework.

### 6.1 Rules

1. `Provider<T>::create(...)` is a factory. It takes dependencies as parameters and returns a `std::unique_ptr<T>`.
2. Only code under `apps/` includes `Provider.h`.
3. Code under `modules/` never includes it.
4. `tests/` and `bench/` construct modules directly, passing fakes or the objects being measured.
5. Services are never singletons. STYLE.md's singleton rule applies only where a global variable would otherwise be needed.

A service locator inside modules was rejected: it hides what a module needs and makes the logic hard to trace.

### 6.2 Providers

```cpp
// apps/desktop/Provider.h: the dependency map
template <class T>
class Provider {
  static_assert(false, "no provider for this type");
};

template <>
class Provider<ports::FileSystem> {
 public:
  static std::unique_ptr<ports::FileSystem> create();
};

template <>
class Provider<logcat::Session> {
 public:
  static std::unique_ptr<logcat::Session> create(const logcat::Ports i_ports,
                                                 logcat::InputManager& i_input,
                                                 std::function<void()> i_wake);
};
// ...one specialization per service
```

`Provider.cpp` defines each `create`, so concrete types and OS headers stay out of the header.

| Mistake | Result |
|---|---|
| No provider for a type | compile error |
| Wrong or missing dependency | compile error |
| `create` declared but not defined | link error |

The `static_assert` has been checked with Apple Clang 17 and Emscripten 6.0.6, not yet with MSVC.

On desktop, `Provider.cpp` holds what macOS and Windows share, and `ProviderMacos.cpp` and `ProviderWindows.cpp` hold what differs. CMake selects the file, so no `#ifdef` is needed.

### 6.3 Startup and shutdown

The order is shown in 3.1 and 3.13.

```cpp
// apps/desktop/Main.cpp (namespace qualifiers shortened)
int main(const int argc, const char* const argv[]) {
  // 1. Configuration
  const Config config = ConfigParser::parse(argc, argv);

  // 2. Platform services
  const auto files = Provider<ports::FileSystem>::create();
  const auto spool = Provider<ports::SpoolStore>::create(config);
  const auto executor = Provider<ports::Executor>::create();

  // 3. Window and renderer
  const auto window = Provider<Window>::create(config);

  // 4. Shared services
  const auto adb = Provider<adb::Client>::create();
  const auto devices = Provider<ports::DeviceService>::create(*adb, *executor);

  // 5. Features
  const auto input = Provider<logcat::InputManager>::create();
  const auto session = Provider<logcat::Session>::create(
      logcat::Ports{*files, *spool, *devices, *executor}, *input,
      window->waker());
  logcat::Runtime runtime(*input, *session);

  // 6. Run, then shut down
  while (window->frame(runtime)) {
  }
  session->shutdown();
}  // objects are destroyed in reverse order
```

- Services are created through providers. Plain objects, such as `Config` and `Runtime`, are constructed directly.
- Anything that owns threads has an explicit `shutdown()`. Destructors are a backstop only.
- A missing `adb` does not stop startup. File viewing works, and the device list shows the error.
- Startup never blocks the UI on `adb`.
- **Web:** `main` returns while the loop continues through callbacks, so the objects live in a heap-allocated app struct, and nothing may rely on a destructor to save data. Its members must be declared in dependency order, which the compiler does not fully check.

## 7. Ownership and errors

| Meaning | Type |
|---|---|
| Creating and handing over ownership | `std::unique_ptr<T>` |
| Using something owned elsewhere | `T&` |
| Same, but it may be absent | `T*` |
| Lifetime really shared, such as data that workers still read | `std::shared_ptr<T>`, rarely |

| Situation | Use | Examples |
|---|---|---|
| Failure that is expected and the caller should handle | `std::expected<T, base::Error>` | file not found, read error, invalid regex |
| Failure that cannot reasonably be recovered locally | let the exception propagate | out of memory |
| A bug in our code | `assert`, then fix it | index out of range |

- Check a `std::expected` before using `*` or `->`: on an error they are undefined behaviour. `.value()` throws instead.
- `std::expected` does not catch exceptions. Code that must turn one into an error value catches it explicitly.
- **No exception may leave `main` or a thread's function.** `main` catches everything. Each task on a worker thread catches its own and reports `EngineError`, because an escaping exception calls `std::terminate`.

## 8. Files and folders: roles and responsibilities

### 8.1 Top level

| Path | Role |
|---|---|
| `CMakeLists.txt`, `CMakePresets.json` | build entry point, and the named debug, release and sanitizer builds |
| `cmake/` | shared build rules |
| `modules/` | all reusable code, one library per folder |
| `apps/` | executables: providers and `main`, kept thin |
| `tests/` | tests, mirroring `modules/` |
| `bench/` (planned) | benchmarks |
| `tools/` (planned) | developer tools, such as the test log generator |
| `assets/` (planned) | fonts, icons |
| `docs/` | `INTENT.md`, `DESIGN.md`, `ROADMAP.md`, and `references/` (local only, ignored by git) |
| `README.md`, `STYLE.md` | how to build, and the code style |
| `.clang-format`, `.clang-tidy`, `.clangd` | formatting, lint and editor settings |

| `cmake/` file | Role |
|---|---|
| `Module.cmake` | `iv_add_module`, the shape of every library |
| `Dependencies.cmake` | third-party code, pinned by version and hash |
| `Warnings.cmake` | compiler warnings |
| `Sanitizers.cmake` | AddressSanitizer, UBSan and ThreadSanitizer switches |
| `Lint.cmake` | the `format`, `format-check` and `tidy` targets |

### 8.2 Shape of a module

```
modules/logcat/engine/
├── CMakeLists.txt
├── include/iv/logcat/engine/    # public headers
└── src/                         # implementation and private headers
```

- A module sees only the headers of libraries it links to.
- Folders follow namespaces under `iv`, such as `iv::logcat::Session`.
- Folders are created when there is code for them.
- Later features become `modules/shell/` and `modules/scrcpy/` beside `logcat/`.

### 8.3 Modules and files

"Exists" means the file is in the repository. Otherwise the milestone or task that adds it is given ([ROADMAP.md](ROADMAP.md)). Each name below stands for its header and, where needed, its source file.

| File | Responsibility | State |
|---|---|---|
| **`modules/base`** | small utilities for every module | |
| `Error.h` | error code and message | exists |
| **`modules/ports`** | interfaces to the outside world | |
| `ByteSource.h` | random-access reading | exists |
| `FileSystem.h` | opens a `ByteSource`, later creates a `ByteSink` for saving | exists |
| `ByteSink.h` | appending bytes | M4 |
| `SpoolStore.h` | temporary storage for a stream | M4 |
| `DeviceService.h` | device list and logcat streams | M4 |
| `Executor.h` | running work on threads | exists |
| **`modules/platform`** | OS implementations of the ports | |
| `StdFileSystem` | files through the standard library | exists |
| `ThreadPool` | `Executor` | exists |
| `TempSpoolStore` | `SpoolStore` | M4 |
| `SocketTransport` | sockets for ADB | M4 |
| **`modules/adb`** | the ADB protocol | |
| `Client`, `Transport.h` | talking to the ADB server | M4 |
| **`modules/device`** | devices, shared between features | |
| `AdbDeviceService` | `DeviceService` over ADB | M4 |
| **`modules/ui-kit`** | ImGui pieces not tied to logcat | |
| `VirtualTable`, `Theme` | large table and colors | M3 |
| **`modules/logcat/core`** | pure logic: no I/O, no threads | |
| `LogLine.h` | one parsed line and `LogLevel` | exists |
| `LogLineParser` | parses `threadtime` | exists |
| `LineCounter` | counts lines for the skeleton, removed with `Engine` | exists |
| `LineIndex` | finds a line within a block | exists |
| `LineBits` | one bit per line: set, count, find | exists |
| `Filter.h` | `Filter`, `FilterSet`, `Predicate`, `Style` | M2 |
| `TextMatcher` | substring and regex matching | M2 |
| `FilterEvaluator` | visibility and color of a line | M2 |
| `SearchQuery.h`, `SearchMatcher` | search modes and matching | M2 |
| **`modules/logcat/engine`** | log state, jobs and threads | |
| `Engine` | skeleton, replaced by the classes below | exists |
| `Ports.h`, `SessionSettings.h` | what the engine needs from outside, and its sizes | exists, grows |
| `BlockReader` | reads a source in blocks ending on line boundaries | exists |
| `BlockProcessor`, `FilteredBlock.h` | work on one block, and its result | exists |
| `RowMap` | maps row numbers to lines and back, across files | exists |
| `LineId.h`, `Row.h` | line identity, and a line sent to the app | exists |
| `Request.h`, `Event.h` | what goes in and what comes out | exists |
| `Message.h`, `Handler.h` | what a looper carries, and what receives it | exists |
| `Looper`, `LooperThread` | the message queue and its loop, and a thread running it | exists |
| `InputManager` | accepts requests | exists |
| `FileSetReader` | reads the files one after another | exists |
| `EventSink.h`, `EventOutbox` | where events go, and what holds them for the app | exists |
| `NullEventSink.h`, `NullExecutor.h` | what a replaced run is switched to | exists |
| `Session` | handles messages and replaces runs | exists |
| `Run`, `WorkerResult.h`, `RunTasks` | one load, its tasks and their results | exists |
| `RowReader` | reads the rows chosen for a fetch | exists |
| **`modules/logcat/app`** | Elm layer, no ImGui | |
| `Model.h`, `Msg.h`, `Cmd.h` | state, inputs, effects | M3 |
| `Update` | the only place state changes | M3 |
| `Runtime` | runs commands, turns events into messages | M3 |
| **`modules/logcat/ui`** | ImGui views | |
| `LogView` | log table | M3 |
| `FilterPanel`, `SearchPanel`, `FileListPanel` | filters, results, load order | M3 |
| `DevicePanel` | device selection and stream control | M4 |

### 8.4 Apps and tests

| Path | Responsibility | State |
|---|---|---|
| `apps/cli/` | command-line tool: `Main.cpp`, `Provider.h`, `Provider.cpp` | exists |
| `apps/desktop/` | desktop viewer: also `ProviderMacos.cpp`, `ProviderWindows.cpp` | M3 |
| `apps/web/` | web viewer | M6 |
| `tests/<module>/` | unit tests, one executable per module | exists |
| `tests/data/` | small sample logs | exists |
| `tests/boundaries/` | checks that forbidden code fails to compile | exists |

## 9. Performance

Targets are in INTENT.md, section 6.

### 9.1 Measurements

Taken on 2026-11-29 on an Apple M4 (macOS 26.5, 24 GB), with 2 GB of synthetic logs of about 135 bytes per line, mostly single runs. Windows, slower disks and network drives are unmeasured. The benchmark code is not in the repository.

| What | Result |
|---|---|
| Read from SSD with `read()`, 4 MB blocks | 2.9 GB/s (1 thread), 3.5 GB/s (4) |
| Read and parse, one file per worker | 1.1 GB/s (1 thread), 3.5 GB/s (4) |
| Same with memory mapping | 0.6 GB/s (1 thread), 2.2 GB/s (4) |
| Parse, data already in memory | 1.6 GB/s (1 thread), 10 GB/s (10) |
| 60 scattered reads, idle disk | 5.5 ms (1 reader), 1.2 ms (8) |
| Same during a scan, no priority | 220 ms (1 reader), 31 ms (8) |
| Same, scan pausing for the fetch | 10 ms (1 reader), 4.9 ms (8) |
| Writing matches to temporary files during a scan of 10 GB (scaled) | none 2.9 s, 20% of lines 3.5 s, all lines 6.9 s |
| Line endings, in memory, 1 thread | `memchr` 10.9 GB/s, NEON 20.3 GB/s |

**ripgrep was compared and will not be used.** It counts matches 2 to 9 times faster than parsing every line, but was slower when it had to report many matching lines. It does not understand log fields, is a separate Rust program and cannot run in the web build. Searching for the text before parsing, as it does, was 1.4 to 3.4 times faster than parsing every line in a rough NEON test.

### 9.2 Load path

`BlockReader`, `BlockProcessor` and `RowMap` as built in tasks 1.2 to 1.4, release build, same machine, one 2 GB synthetic file of 133-byte lines **already in the file cache**. With 4 threads, each read the same file. Not yet the M1 benchmark, which reads 10 GB from the SSD.

| What | Result |
|---|---|
| Read, index and parse, 1 thread | 1.0 GB/s |
| Same, 4 threads | 3.7 GB/s |
| Kept in memory, scaled to 10 GB | 19 MB |
| 60 scattered rows, one read each | 0.3 ms |
| `StdFileSystem` read alone, 1 thread | 7 GB/s (`pread`: 22 GB/s) |
| `LineIndex::feed` alone | 5.3 GB/s (`memchr` loop: 11.7 GB/s) |

Reading through `std::ifstream` and finding newlines with `std::ranges::find` are both slower than they could be. Neither limits the load yet, since parsing is slower than both.

### 9.3 Estimates

- 10 GB with heavy text filters: 3 to 5 s with 4 workers. Not measured.
- For about 75 million lines (10 GB), line offsets, visible bits and search hits each take about 9.4 MB.

## 10. Toolchain

- C++23, CMake with Ninja presets. Dependencies come through `FetchContent`, pinned by version and archive hash.
- Checked by compiling on macOS with Apple Clang 17 and Emscripten 6.0.6: `std::print`, `std::expected`, ranges and `std::jthread` compile. `<stacktrace>` is missing from both; a library such as cpptrace can replace it if wanted. Windows has not been checked.
- **(proposed)** Regex: PCRE2 behind `TextMatcher` (`std::regex` is too slow for this volume), with a match limit and a fast path for plain substrings. Its JIT is not available on WASM. Regex speed is unmeasured.
- SIMD: plain C++ first. Per-CPU versions (NEON, SSE2, WASM SIMD128) are added only where a benchmark justifies them, behind the same interface, one source file per instruction set chosen by CMake. Each is tested against the plain version, also under AddressSanitizer. Plain-text search and line indexing are the candidates.
- Tests: Catch2 3.16.1. Benchmarks will run against generated 10 GB data.
- Sanitizers: the macOS ASan/UBSan and TSan builds use Homebrew LLVM. With Apple Clang 17 on macOS 26.5, a trivial program hangs under ASan and crashes under TSan.
- Style: STYLE.md, formatted by `.clang-format` (Google base). `.clang-tidy` checks part of the naming rules, and the rest is left to review.
- `int` appears only where the language or a library requires it.
- `main` is declared `int main(const int argc, const char* const argv[])`. The array form is for readability, so unlike other arguments `argv` itself is not `const`.
- Type aliases with `using` are allowed. `using namespace` and using-declarations are not.
- File offsets and line counts are `uint64_t`, because `size_t` is 32 bits on WASM.
