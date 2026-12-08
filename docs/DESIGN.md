# Integrated Viewer: design

How the tool meets [INTENT.md](INTENT.md). The order of work is in [ROADMAP.md](ROADMAP.md).

**State of the code:** the engine loads log files and serves rows, and a command-line tool drives it. Of the interface there is only a window and an empty gallery. Most of what follows about it is planned. Streaming is built in the engine, the command-line tool, the desktop viewer and the web viewer, the last not yet tried in a browser ([features/adb-streaming/DESIGN.md](features/adb-streaming/DESIGN.md)). Section 8 says which files exist.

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
        IM["<b>InputManager</b><br/>Accepts requests<br/>Rejects invalid ones"]
        SESSION["<b>Session</b><br/>Owns all log state<br/>Handles one message at a time<br/>Serves rows, sends events"]
        PROC["<b>BlockProcessor</b> (stateless)<br/>Filters and searches a block<br/>Reads rows"]
    end

    CORE["<b>Core</b> : logcat/core<br/>Parsing, line index, filter and search matching<br/>No I/O, no threads"]
    PORTS["<b>Ports</b> (interfaces)<br/>FileSystem, ByteSource, ByteSink,<br/>SpoolStore, DeviceService, Executor"]
    IMPL["<b>platform, device, adb</b><br/>Files, threads, sockets, ADB"]

    UI -->|messages| APP
    APP -->|view model| UI
    APP -->|requests| IM
    IM -->|valid requests, through a looper| SESSION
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
| App | filter list, file order, scroll position, search text, selection, bookmarks, visible rows | the update functions, sending requests | parses or filters |
| `InputManager` | nothing | rejecting requests that are wrong in themselves, posting the others to the looper | blocks the caller, touches log data |
| `Session` | the current run: its filtered blocks and, later, filters and search hits | handling messages one at a time, replacing runs, adding blocks in order, serving rows, publishing events | parses or filters itself, creates threads |
| `BlockProcessor` | nothing between calls | filtering and searching one block, reading rows | keeps state, starts threads |
| Core | nothing shared | parsing, line indexing, filter and search matching | does I/O |
| Ports | interfaces only | describing what the engine needs from outside | contain implementations |

- Requests go down through `InputManager`. Events come back from `Session` directly.
- `InputManager`, `Session` and `BlockProcessor` are classes in one module, `logcat/engine`. They are internal to it: the app sees only the `Engine` interface of `logcat/api`, and `ThreadedEngine` is the engine's one front door.

### 1.3 Module dependencies

Who may include whom. Each module is its own CMake library, so the build enforces this. `iv_base` and the standard library are allowed everywhere and are not drawn.

```mermaid
flowchart TB
    APPS["apps/*"]
    LUI["iv_logcat_ui"]
    LAPP["iv_logcat_app"]
    LAPI["iv_logcat_api"]
    LENG["iv_logcat_engine"]
    LOCAL["iv_bridge_local"]
    LCORE["iv_logcat_core"]
    KIT["iv_ui_kit"]
    MVU["iv_mvu"]
    TABLE["iv_ui_table"]
    WIN["iv_ui_window"]
    PORTS["iv_ports"]
    DEV["iv_device"]
    PLAT["iv_platform"]
    ADB["iv_adb"]

    APPS -->|create and wire| LUI
    APPS --> PLAT
    APPS --> DEV
    APPS --> WIN
    APPS --> MVU
    APPS --> LOCAL
    LUI --> LAPP
    LUI --> KIT
    LAPP --> MVU
    LAPP --> TABLE
    KIT --> TABLE
    LAPP --> LAPI
    LOCAL --> LAPI
    LOCAL --> LENG
    LENG --> LAPI
    LAPI --> LCORE
    LENG --> LCORE
    LENG --> PORTS
    LAPI --> PORTS
    DEV --> PORTS
    DEV --> ADB
    PLAT --> PORTS
    PLAT --> ADB
```

| Library | May depend on | Must not contain |
|---|---|---|
| `iv_base` | standard library only | feature-specific code |
| `iv_ports` | `iv_base` | implementations |
| `iv_logcat_core` | regex library | I/O, threads, UI |
| `iv_logcat_api` | `iv_logcat_core`, `iv_ports` | implementations; header-only: the `Engine` interface, requests, events and rows |
| `iv_logcat_engine` | `iv_logcat_api`, `iv_logcat_core`, `iv_ports` | UI, OS calls; public headers other than `ThreadedEngine.h`, `Ports.h` and `EngineSettings.h` |
| `iv_bridge_local` | `iv_logcat_api`, `iv_logcat_engine` | anything but giving the app an engine in its own process |
| `iv_mvu` | nothing else | logcat, ImGui, OS calls |
| `iv_ui_table` | nothing else | ImGui, anything logcat-specific |
| `iv_logcat_app` | `iv_logcat_api`, `iv_mvu`, `iv_ui_table` | ImGui, OS calls |
| `iv_logcat_ui` | `iv_logcat_app`, `iv_ui_kit`, Dear ImGui | log processing |
| `iv_ui_kit` | Dear ImGui, `iv_ui_table` | anything logcat-specific |
| `iv_ui_window` | SDL3, Dear ImGui | anything logcat-specific, OS calls |
| `iv_adb` | `iv_base`; defines the transport interface it needs | anything feature-specific, OS calls, I/O, threads |
| `iv_device` | `iv_ports`, `iv_adb` | anything feature-specific, OS calls |
| `iv_platform` | `iv_ports`, `iv_adb`, OS | anything feature-specific, UI |

- Features depend on `ports`, never on `platform`. `platform` depends on no feature.
- `iv_device` provides device tracking and streams. Logcat uses it now, shell and scrcpy can later.
- A new UI toolkit can reuse everything from `iv_logcat_app` down, or only the engine.
- The command-line tool uses the engine through the same bridge as the apps, which also proves the separation. Only `apps/` link `iv_bridge_local` and choose where an engine runs.

## 2. Class diagrams

Names and signatures of classes that do not exist yet are a first proposal and may change as they are written. Types are shortened: `std::` is left out, and every `expected` carries `base::Error`.

### 2.1 Engine

```mermaid
classDiagram
    direction LR

    class InputManager {
        +post(Request) expected~void, RequestError~
    }
    class Looper {
        +post(Message) void
        +loop(Handler) void
        +loopOnce(Handler) bool
        +quit() void
    }
    class LooperThread {
        +start() void
        +shutdown() void
    }
    class Handler {
        <<interface>>
        +handle(Message) void
    }
    class Session {
        +Session(Ports, Looper, EngineSettings, wake)
        +handle(Message) void
        +drain() vector~Event~
    }
    class Run {
        +start() void
        +detach() void
        +setLayer(LayerSet) void
        +fetch(FetchRows) void
        +copy(FetchCopy) void
        +on(WorkerResult) void
    }
    class LayerSet {
        <<struct>>
        +filters array~vector~Filter~~
        +versions array~uint64_t~
        +limits array~optional~uint64_t~~
    }
    class LayeredBlock {
        <<struct>>
        +position BlockPosition
        +byteCount uint64_t
        +lines LineIndex
        +passed array~BlockBits~
        +versions array~uint64_t~
    }
    class PanelState {
        <<struct>>
        +view uint64_t
        +rows RowView
        +added size_t
        +linesChecked uint64_t
        +linesToCheck uint64_t
    }
    class EventSink {
        <<interface>>
        +publish(Event) void
    }
    class EventOutbox {
        +publish(Event) void
        +drain() vector~Event~
    }
    class FileSetReader {
        +next(buffer) expected~FileBlock~
    }
    class BlockReader {
        +BlockReader(ByteSource, blockSize)
        +next(buffer) expected~Block~
    }
    class BlockRereader {
        +read(LayeredBlock, bytes) expected~void~
    }
    class RowReader {
        +read(locations) RowBatch
    }
    class RowView {
        +add(FilteredBlock) void
        +rowCount() uint64_t
        +fetch(FetchRows) void
        +next(RowGrowth) optional~RowJob~
        +done(RowReader) void
    }
    class BlockProcessor {
        +index(BlockPosition, bytes) LayeredBlock$
        +evaluate(LayeredBlock, bytes, from, rules) LayeredBlock$
        +readRows(ByteSource, FilteredBlock, lines) expected~vector~$
    }
    class RowMap {
        +add(FilteredBlock) void
        +rowCount() uint64_t
        +find(row) optional~RowLocation~
        +rowOf(LineId) optional~uint64_t~
    }
    class FilteredBlock {
        <<struct>>
        +position BlockPosition
        +byteCount uint64_t
        +lines LineIndex
        +visible BlockBits
    }
    class Ports {
        <<struct>>
        +files FileSystem
        +executor Executor
    }
    class Message {
        <<variant>>
        Request
        WorkerResult
    }
    class Request {
        <<variant>>
        OpenFiles
        FetchRows
        CloseSession
        SetLayer
        FetchCopy
    }
    class Event {
        <<variant>>
        LoadProgress
        PanelProgress
        PanelFinished
        PanelError
        RowsReady
        LoadFinished
        EngineError
        CopyReady
    }

    InputManager ..> Looper : posts to
    LooperThread --> Looper : runs
    Looper ..> Handler : calls
    Looper ..> Message : queues
    Message ..> Request
    Handler <|.. Session
    Session *-- Run : current one, shared with its tasks
    Session *-- EventOutbox
    Session *-- LayerSet : kept across runs
    Session --> Ports : borrows
    EventSink <|.. EventOutbox
    Run --> EventSink : publishes to
    EventSink ..> Event
    Run o-- LayeredBlock : committed, in order
    Run --> LayerSet : the newest
    Run *-- PanelState : one for the log, one for the search
    PanelState *-- RowView
    RowView *-- RowMap
    RowView o-- RowReader : lends in a job
    Run ..> FileSetReader : lends to read tasks
    Run ..> BlockRereader : lends to recheck read tasks
    Run ..> RowReader : lends to row tasks
    Run ..> BlockProcessor : parse and recheck tasks use
    FileSetReader *-- BlockReader
    RowReader ..> BlockProcessor
    RowMap o-- FilteredBlock : shared, immutable
    BlockProcessor ..> LayeredBlock : creates
    LayeredBlock ..> FilteredBlock : a panel takes the bits of its top layer
```

- The diagram shows what is built. The tasks and their results are in [features/session-engine/DESIGN.md](features/session-engine/DESIGN.md).
- There is one `Run`, and no search object: a search is the third layer of the run, and its results are the rows of the second panel (4.5).
- A `RowReader` only reads rows. It does not find filters: colors belong to the app.
- Planned: the requests `SaveStream`, the events `SaveDone`, and the port `SpoolStore`.

### 2.2 Core and shared data

`LineId`, `Row`, `TextRange` and `RowText` belong to the engine's public headers. The rest is in `logcat/core`.

```mermaid
classDiagram
    direction LR

    class LogLineParser {
        +parse(string_view) optional~LogLine~$
    }
    class LogLine {
        <<struct>>
        +time string_view
        +pid string_view
        +tid string_view
        +level LogLevel
        +levelText string_view
        +tag string_view
        +message string_view
        +text string_view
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
    }
    class Predicate {
        <<struct>>
        +levels LevelMask
        +pid optional~TextMatch~
        +tid optional~TextMatch~
        +tag optional~TextMatch~
        +message optional~TextMatch~
        +line optional~TextMatch~
    }
    class Layer {
        <<enum>>
        LAYER_FILTERS
        LAYER_QUICK
        LAYER_SEARCH
    }
    class TextMatch {
        <<struct>>
        +pattern string
        +ignoreCase bool
    }
    class TextMatcher {
        +create(TextMatches) expected~TextMatcher~$
        +matchesAny(string_view) bool
        +findAll(string_view, found) void
    }
    class FilterEvaluator {
        +create(span~Filter~) expected~FilterEvaluator~$
        +isVisible(LogLine) bool
    }
    class FilterMarker {
        +create(span~Filter~) expected~FilterMarker~$
        +matching(LogLine) vector~FilterId~
    }
    class LineId {
        <<struct>>
        +segment uint32_t
        +line uint64_t
    }
    class TextRange {
        <<struct>>
        +offset uint32_t
        +length uint32_t
    }
    class RowText {
        +of(Row, TextRange) string_view$
    }
    class Row {
        <<struct>>
        +id LineId
        +line string
        +time TextRange
        +pid TextRange
        +tid TextRange
        +levelText TextRange
        +tag TextRange
        +message TextRange
        +level LogLevel
        +lineNumber uint64_t
    }

    LogLineParser ..> LogLine : returns
    LineIndex ..> LineLocation : returns
    FilterSet *-- Filter
    Filter *-- Predicate
    Predicate *-- TextMatch
    FilterEvaluator ..> Filter : compiled from the filters of a layer
    FilterEvaluator *-- TextMatcher
    FilterMarker ..> Filter : compiled from
    FilterMarker *-- TextMatcher
    Row *-- LineId
    Row *-- TextRange
    RowText ..> Row : slices
```

- `LogLine` holds views into the block being read. `Row` leaves the engine, so it owns a copy of the line, without its line ending.
- A `Row` says where each field is as positions, not views, since views into its own line would break when it is copied. A position found by searching the line can be compared with them directly.
- `FilterEvaluator` compiles the filters of **one layer**, each regex when it is created. The search is a layer of one positive filter with a pattern on `Predicate::line`, the whole line as written, which `LogLine::text` holds.
- A `TextMatcher` holds several patterns compiled together, so a field is searched once for all of them. **Only one thread may use it at a time**, so tasks cannot share one: each read buffer carries its own `FilterEvaluator` for each layer, with the version of the layer it was compiled from.
- `LevelMask` has one bit per `LogLevel`.
- A line passes a layer if it parses and the layer's filters let it through, and it passes every layer below. An empty layer lets every line through.
- `FilterMarker` says which of its filters match a line, in their order, whatever their kind. It is used by the app, never by the engine: the engine never sees a color filter, and `Row` carries no list of matching filters.

### 2.3 Ports and implementations

The methods of `SpoolStore` and `DeviceService` are not designed yet.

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

`ByteSource` only reads and `ByteSink` only appends. Today `FileSystem` has `open` alone, and `create` arrives with saving. `FileSystem::open` is called from several threads at once.

**Known risk for the web build:** `ByteSource::read` returns the bytes at once. That works on a worker thread, but a browser's main thread can only read a user's file asynchronously. See [features/session-engine/DESIGN.md](features/session-engine/DESIGN.md), section 8.

### 2.4 App and UI

The app layer follows the Elm Architecture. Its runtime, the state of each feature and the wiring to the views are in [features/app-layer/DESIGN.md](features/app-layer/DESIGN.md):

- `iv::mvu::Runtime` holds the state, applies queued messages and runs their commands. It is built, and knows nothing of logcat.
- Each feature has a state, messages and an `apply` of its own. The root is `AppUpdate`, whose outputs are the commands.
- Views read the state and send messages. `Window::frame` calls them through a draw function.

## 3. Sequence diagrams

One per user action. In all of them:

- **App** means `Runtime` and `Update` together. Everything left of `InputManager` runs on the UI thread.
- A solid arrow is a call or a request. A dotted arrow is a reply or an event.
- "Event" arrows are collected by `Session::drain()` after the engine wakes the UI.
- Requests and worker results reach `Session` through its `Looper`, which is not drawn.
- Saving is not built. Its diagram shows the intent.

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
    M->>S: create (ports, looper, waker)
    M->>IM: create (looper)
    M->>S: start the looper thread
    M->>A: construct Runtime (input, session)
    A->>IM: SetLayer (layer 1, the initial filters)
    IM->>S: SetLayer, kept for the next run
    S-->>A: DeviceList (empty or an error if adb is missing)
    loop every frame that has something to do
        M->>W: frame(draw)
        W->>A: draw calls step, then the views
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
    participant W as Thread pool
    participant P as Ports

    U->>UI: choose files
    UI->>A: FilesChosen
    A->>A: sort by name
    A-->>UI: file list
    U->>UI: reorder if needed, then Open
    UI->>A: OpenConfirmed
    A->>IM: OpenFiles (ordered paths)
    IM->>S: OpenFiles
    S->>S: detach the old run, create a new one
    S-->>A: PanelProgress (log, 0 rows)
    loop until everything is read and added
        S->>W: read the next block
        W->>P: read 1 MB
        P-->>W: bytes
        W-->>S: BlockLoaded
        S->>W: parse this block
        W-->>S: BlockParsed
        S->>S: add blocks in number order
        S-->>A: LoadProgress, PanelProgress (log)
    end
    S-->>A: LoadFinished, PanelFinished (log)
    A->>IM: FetchRows (the visible window)
    IM->>S: FetchRows
    S-->>A: RowsReady
    A-->>UI: updated Model
```

Several blocks are parsed at once while the next one is read. The first `FetchRows` is sent as soon as there are rows, long before the load ends. See 3.5.

### 3.3 Apply a filter change

Adding, editing, enabling or disabling a positive, negative or quick filter. The list is layer 1 and the quick filter is layer 2.

```mermaid
sequenceDiagram
    actor U as User
    participant UI
    participant A as App
    participant IM as InputManager
    participant S as Session
    participant W as Thread pool
    participant P as Ports

    U->>UI: edit a filter, press Apply or Enter
    UI->>A: FiltersApplyPressed
    A->>IM: SetLayer (the layer, its filters)
    alt invalid, such as a bad regex
        IM-->>A: error
        A-->>UI: show it, keep the current results
    else valid
        IM->>S: SetLayer
        A->>A: views of the panels above the layer + 1, RowsReload, building
        S->>S: layer version + 1, new panels (view + 1), every block is stale
        S-->>A: PanelProgress (log, 0 rows), PanelProgress (search)
        loop each stale block, in order
            alt no line passed the layer below
                S->>S: bits are known, nothing is read
            else
                S->>W: read the block again
                W->>P: read
                P-->>W: bytes
                W->>W: evaluate the stale layers, on the lines that passed below
                W-->>S: BlockRechecked
            end
            S->>S: each panel takes the block, in order
            S-->>A: PanelProgress
        end
        S-->>A: PanelFinished (log), PanelFinished (search)
        A->>IM: FetchRows (anchored on the line in view)
        IM->>S: FetchRows
        S-->>A: RowsReady
        A-->>UI: updated Model
    end
```

- No new run starts. A load or a stream goes on, and blocks that arrive meanwhile are evaluated with the layers there are. One parsed with older layers is checked again like any stale block.
- A result of a check whose layers were replaced meanwhile is dropped. The scan of the newer layers comes to the block again.
- A panel that shows the layer or a layer above it starts again, so a change of layer 2 makes a new view of the log and of the search, and a change of layer 3 only of the search. Events of an earlier view are dropped, by the engine and by the app.

### 3.4 Change a color or reorder filters

```mermaid
sequenceDiagram
    actor U as User
    participant UI
    participant A as App

    U->>UI: change a color, the order, or any color filter
    UI->>A: FilterChanged
    A->>A: mark the rows held again
    A-->>UI: updated Model, same rows
    Note over UI: each held row has the ids of the filters that match it, so the UI picks again
```

The engine is not told. The app finds which color and positive filters match each row it holds, with a `FilterMarker` made in its update functions. A row's color is the first color filter that matches, by the user's order, or else the first positive one.

### 3.5 Scroll, drag the scrollbar or go to a line

```mermaid
sequenceDiagram
    actor U as User
    participant UI
    participant A as App
    participant IM as InputManager
    participant S as Session
    participant W as Thread pool
    participant P as Ports

    U->>UI: wheel, drag or go to line
    UI->>A: ScrollMoved
    A-->>UI: new position now, placeholder rows
    A->>IM: FetchRows (first row or line, count)
    IM->>S: FetchRows
    S->>S: keep it, replacing one still waiting
    Note over S: starts once no rows are being read and the line is loaded
    S->>S: find where the rows are
    S->>W: read them, ahead of load work
    W->>P: read the 64-line groups
    P-->>W: bytes
    W-->>S: rows
    S-->>A: RowsReady
    A-->>UI: updated Model
```

### 3.6 Search

```mermaid
sequenceDiagram
    actor U as User
    participant UI
    participant A as App
    participant IM as InputManager
    participant S as Session
    participant W as Thread pool
    participant P as Ports

    U->>UI: type a pattern, press Enter
    UI->>A: SearchPressed
    A->>IM: SetLayer (layer 3, the pattern, the lines shown)
    alt invalid or empty pattern
        IM-->>A: error, the earlier search stays
    else valid
        IM->>S: SetLayer
        S->>S: limit = blocks the log has taken, new search panel (view + 1)
        S-->>A: PanelProgress (search, 0 rows)
        loop each block before the limit that has rows
            S->>W: read it again
            W->>P: read
            P-->>W: bytes
            W->>W: evaluate layer 3
            W-->>S: BlockRechecked
            S-->>A: PanelProgress (search: lines checked, hits)
        end
        S-->>A: PanelFinished (search), at the limit
        A->>IM: FetchRows (search, first, count)
        IM->>S: FetchRows
        S-->>A: RowsReady (search)
        A-->>UI: results panel
    end
```

- The search is a snapshot. Blocks that finish loading after Enter was pressed are not part of it, and the panel finishes at its limit while the load goes on. Pressing Enter again gives a new limit and a new view.
- A change of filters keeps the limit: the search is run again over the same blocks, under the new filters.
- `FetchRows` of the search panel can be sent at any time, also while searching.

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
    participant I as IngestThread
    participant P as Ports
    participant W as Thread pool

    S-->>A: DeviceList (whenever devices change)
    U->>UI: select a device, press Start
    UI->>A: StreamStartClicked
    A->>IM: StartStream (serial)
    IM->>S: StartStream
    S->>P: make a temporary file
    S->>I: start
    S->>S: new run over that file
    S-->>A: StreamChanged (starting)
    I->>P: open logcat on the device
    I-->>S: IngestStarted
    S-->>A: StreamChanged (running)
    loop while the device sends
        P-->>I: bytes
        I->>P: append whole lines to the file
        I-->>S: CaptureGrew (size)
        S->>W: read and filter the new block
        W-->>S: FilteredBlock
        S-->>A: PanelProgress (only the newest is kept)
        opt following the newest line
            A->>IM: FetchRows (last rows)
            IM->>S: FetchRows
            S-->>A: RowsReady
            A-->>UI: updated Model
        end
    end
    opt device disconnects, adb fails or the disk is full
        I-->>S: IngestEnded (reason)
        S-->>A: StreamChanged (stopped, reason)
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
    S-->>A: PanelProgress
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
    participant I as IngestThread

    U->>UI: Stop
    UI->>A: StreamStopClicked
    A->>IM: StopStream
    IM->>S: StopStream
    S->>I: cancel
    I-->>S: CaptureGrew (the last lines), then IngestEnded
    S-->>A: StreamChanged (stopped)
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

    U->>UI: right-click a line, choose Bookmark line
    UI->>A: BookmarkAdded(the row)
    A->>A: keep a copy of the row, and judge it by the applied filters
    A-->>UI: listed
    Note over UI: a bookmark whose line is hidden is greyed out
    U->>UI: click a bookmark
    UI->>A: BookmarkPressed
    A->>IM: FetchRows (main view, anchored on LineId)
    IM->>S: FetchRows
    S-->>A: RowsReady at that line
```

The engine knows nothing about bookmarks. There are at most 20, so the app asks of each whether the filters hide it, with the parser and the `FilterEvaluator` the engine uses, when one is added and when new filters are applied.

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
    participant T as LooperThread
    participant W as Thread pool

    alt close the session
        U->>A: Close
        A->>IM: CloseSession
        IM->>S: CloseSession
        S->>S: detach the run, switch to an empty one
        S-->>A: PanelProgress (log, 0 rows)
    else quit
        U->>M: close the window
        M->>T: shutdown (quit the looper, join)
        M->>W: shutdown (drop waiting tasks, join)
        M->>M: objects destroyed in reverse order
    end
```

Closing will also delete temporary files, once there are any. Closing one of several panels destroys its engine while the shared pool keeps running.

## 4. Engine

### 4.1 Requests and events

The app posts requests to `InputManager` and drains events from `Session`. No call blocks the UI thread.

| Request | Events back |
|---|---|
| `OpenFiles` (ordered paths) | `CacheChecking` (one per file, while the caches are checked), `CacheChecked`, then `PanelProgress`, `LoadProgress`, `LoadFinished`, `PanelFinished` |
| `FetchRows` (panel, first row or line, count, ticket) | `RowsReady`, with the same ticket, panel and view |
| `FetchCopy` (panel, stretches of rows, ticket) | `CopyReady`, with the rows in order. A `FetchRows` does not replace it |
| `CloseSession` | `PanelProgress` (0) |
| `SetLayer` (layer, filters, extent) | `PanelProgress` and `PanelFinished` of each panel that starts again, with a new view. No new load |
| `StartStream` (serial) | `StreamChanged`, then as for `OpenFiles` while the stream lasts |
| `StopStream` | `StreamChanged`, `LoadFinished` once all is read |
| `RetryDevices` | `DeviceList`, which also comes by itself when the devices change |
| any of them, on failure | `EngineError`, or `PanelError` for a panel |

- `InputManager` rejects what is wrong in itself: an empty file list, a fetch of no rows or more than 10,000, a panel or layer there is not, and a layer with a color filter, an invalid pattern, a repeated ID, an enabled filter without conditions or an empty search pattern. The error names the filter, for layer 1. A rejected layer leaves everything as it is.
- Nothing is replaced while it waits in the queue. Of several fetches of a panel, `Run` keeps the newest.
- `OpenFiles` carries files already in time order, oldest first. The engine never sorts.
- `FetchRows` says where to start, as a row number or a line, and how many rows. A start past the end gives the last page, because the row count changes during loading. The full rules are in [features/session-engine/DESIGN.md](features/session-engine/DESIGN.md), section 5.3.
- Events carry copies, never references into engine memory.
- Every load has a run number, counted from 1: one load for each `OpenFiles`, `CloseSession` and `StartStream`. A change of layers starts none. The app counts the same, and ignores events of an older load.
- Every panel has a view number within its run, from 0. Each `SetLayer` the engine takes adds 1 to the view of each panel whose top layer is at or above the layer, also with nothing open. The app counts them the same, and ignores events of an earlier view. A new run starts the views again.
- Of `LoadProgress` and `PanelProgress` (of each panel), only the newest uncollected one is kept. The app is woken when an event arrives in an empty outbox.
- An `EngineError` without a file means the load has stopped. A `PanelError` without a file means a panel's checking has stopped.

- `SetLayer` sets the filters of one layer. `Session` holds the layers, and every load uses them, also after a close, except the search layer, which an open empties. The app sends `LAYER_EXTENT_ALL` for layers 1 and 2. The search sends `LAYER_EXTENT_SHOWN`, which the engine turns into a **limit**: the number of blocks the log panel has taken, counted from the first of the run. It does this itself, since the app's counts always trail the engine's. Lines of a block at or after a layer's limit fail it, and are never evaluated. An empty layer has no limit.
- `FetchRows` and `FetchCopy` say which panel they are for, so each panel has its own waiting request.

Planned:

- `SaveStream` copies the captured stream. It is not filtered.

### 4.2 Loading

The detail is in [features/session-engine/DESIGN.md](features/session-engine/DESIGN.md).

- **Files are read with `read()` in 1 MB blocks**, not memory-mapped. An unfinished last line is carried into the next block, so a block ends on a line boundary. A line longer than a block is still read whole.
- **One unit is read at a time, in file order, and each is parsed or decoded by one worker.** A unit is a block of text or a block of a file's cache (section 4.9). Blocks are added in the order they were read, so rows are only ever appended; only a capture's open tail is replaced, by a block with the same lines and more (section 4.8).
- A session is an ordered list of **segments** (files). `LineId` is `(segment, line within segment)`, and rows are ordered by segment, then line.
- Each block produces one `LayeredBlock`, which never changes once it is committed: its line index, and for each layer the bits of the lines that pass it and every layer below. A panel keeps a `FilteredBlock` of it, which shares the bits of its top layer. `RowMap` holds them as `std::shared_ptr<const FilteredBlock>`, and a row read keeps the ones it needs alive.
- The log text itself is never kept in memory.
- `LineIndex` is built per block and stores the offset of every 64th line. Reaching a line means reading from the nearest one and skipping at most 63 lines. `locate` returns where that group starts and ends, so it can be read in one call.

### 4.3 Parsing

- `LogLineParser` returns views into the block, without allocating. `parse` says whether a line is logcat; `read` never fails, and is what the engine, the app and the CLI use.
- The timestamp is two fields, `date` (`MM-DD` or `YYYY-MM-DD`, as written) and `clockTime` (`HH:MM:SS.mmm`). `RowText::time` gives both as one for display. PID and TID must be digits, but are never converted. A time would be converted only if a feature needed to compare times; the cache stores times by date, without a year (docs/upgrade/INTENT.md, section 6.1).
- A line that does not parse, such as `--------- beginning of main` or a damaged line, is a row with level unknown and its whole text as the message. Its other fields are empty, so only conditions on the message or the whole line can match it. The table draws it in the faint color.
- Lines are never sorted by time, since the year is often missing. The order is segment order, then line order.

### 4.4 Layers

The rules are in INTENT.md, section 5.2, and in docs/upgrade/INTENT.md, section 5.

- There are three layers: the filter list, the quick filter and the search. Each block keeps one bitset per layer, `passed[k]`, of the lines that pass layers 1 to k + 1. **An empty layer shares the bitset below it**, so it costs no memory. Every line can pass, also one that does not parse.
- A layer is evaluated only on the lines that passed the layer below. Evaluating is parsing the line and asking the layer's `FilterEvaluator`.
- `LayerSet` holds the filters of every layer, a version for each, and each layer's limit. It never changes: a `SetLayer` makes a new one, with the layer's version one higher. A block records the versions it was evaluated with, so a block is **stale** from the lowest layer whose version is not the newest.
- `BuildTask` (a block of text) and `DecodeTask` (a block of a cache) evaluate all three layers, with the `LayerSet` there was when they were posted. A block that comes back stale is rechecked like any other.
- A filter that is one pattern, and nothing else, only has to answer "does any match?". Negative ones are searched together, and positive ones together. Filters with more conditions check the level first, then search PID, TID, tag and message in that order, stopping at the first that fails. The search layer's pattern is on the row as shown: its fields joined by one space (`ShownRow`), not the line as written.
- A condition on a field the line leaves empty does not match. A filter without any condition matches every line.
- Disabled filters take no part, and their patterns are not checked. A repeated ID is rejected, also among disabled filters.

### 4.5 Panels and rechecks

- A **panel** is a list of rows over one layer's bits: the log is layer 2, the search is layer 3. `Run` has one `PanelState` of each. It takes the committed blocks in order, and only those that are current for its top layer. Each block it takes is a `FilteredBlock` that shares the block's bits. A panel starts again, empty and with a higher view, when a layer it shows changes.
- A new `LayerSet` makes every committed block stale from the lowest layer that changed. **Stale blocks are read again, one at a time and in order, and evaluated by tasks, several at once.** Only the layers a block is stale for are evaluated, and only on lines set in the layer below. The reading and evaluating are tasks of the same priorities as loading, so the two slow each other down.
- **A block with no line left by the layer below is never read.** Nor is one whose stale layers are empty or do not cover it: the bits they share or lack are known without the text. A change of the quick filter therefore reads only blocks that have lines passing the filter list.
- A result of a recheck made with layers that are no longer the newest is dropped. A `SetLayer` starts the scan from the first block again.
- A load goes on while blocks are rechecked, and so does a stream. The limit of a layer counts blocks, not lines, because a block's first line number is not known while blocks are parsed out of order, and a limit always falls between blocks.
- **A search is a snapshot.** Its limit is the number of blocks the log panel has taken when the engine takes the request. Blocks at or after it are never evaluated for layer 3, and the search panel finishes when it reaches it, while the load goes on. A change of a lower layer keeps the limit, so the search is run again over the same lines. Pressing Enter again sends a new `SetLayer`: a new limit, a new view.
- A panel says it has finished once nothing more can come: it has reached its limit, or it has taken every block and the load is over. A stream has no end, so its panel says so once it has caught up with the stream as it was, and goes on taking blocks after.
- A file that cannot be read again is reported once for each file with `PanelError`, and its remaining blocks count as checked without rows. A check that cannot be done at all, such as one whose filters do not compile, stops the rechecks with a `PanelError` without a file, until the next `SetLayer`.
- A failed load can still be checked again, and its rows fetched.

### 4.6 Reading rows

```
row -> file (per-file counts) -> block (running totals) -> line (set bits)
    -> 64-line group (LineIndex) -> read, skip, parse
```

Everything before the read is in memory.

- **Row reads take priority over loading.** They are high-priority tasks, so one waits only for a worker to finish its current task.
- One row read runs at a time per engine, and the newest request waits.
- Rows in the same 64-line group share one read.
- Nothing is read ahead, and the files are opened for each fetch. Rows of a block of a cache are decoded from its pack, and their text is a logcat line rebuilt from the fields; `RowReader` keeps the last two blocks it decoded.
- Rows are read from the original files. **Later, if measurements justify it,** matches may also be written to a temporary file while they are sparse (starting guess: under 5% of a file's lines), so scattered rows become adjacent.

### 4.7 Threads and cancellation

| Thread | Count | Does |
|---|---|---|
| UI | 1, the app's own | runs the app loop, only posts requests and drains events |
| Session (`LooperThread`) | 1 per engine | handles requests and worker results, one at a time. Sole owner of a run's state |
| Pool | 4 by default, shared between engines | one block read, parsing, rereads and rechecks, row reads. Later saving |
| `IngestThread` | 1 per stream | reads the device's log, appends it to the temporary file, reports the new size |
| `JournalWatcher` | 1 per run that follows a cache another engine writes | reads the new records of its journal every 200 ms, and takes the cache over if that engine is gone |
| Devices (`AdbDeviceService`) | 1, once devices are watched | follows the list of devices |

- **A replaced run is not stopped but detached:** its events and further tasks go to objects that drop them. Work already queued or running finishes and is wasted, at most one block per read buffer.
- A panel that starts again is not stopped either: the row reads it had under way finish, and their results are dropped, since they carry the view they were asked in.
- Tasks never wait for each other, so the pool cannot deadlock.
- The only locked objects are the looper's queue, the pool's queues and the event outbox.
- Tasks keep their engine's `Looper` alive, so closing one engine is safe while the pool runs on.
- A read already in progress cannot be interrupted, and the UI thread never waits for one.
- Threading sits behind `Executor` and `Looper`, so tests can run everything on one thread.

### 4.8 Live streaming

The details are in [features/adb-streaming/DESIGN.md](features/adb-streaming/DESIGN.md).

- A stream is written to one temporary file, `temp-live-run/logcat-<ns>.log`, and processed like file blocks as it grows.
- **Only whole lines are appended.** The unfinished end of what arrived is held until its newline comes, and written as it is only when the stream stops. Otherwise a half-received line would be read as a complete one.
- Nothing is dropped. If the disk fills up, the stream stops with a message and what was captured stays.
- The file stays when the stream ends. Files last written more than 3 days ago are deleted at app start. In a browser the file is in the origin's private file system.
- The ADB server's socket protocol is spoken directly. `adb` must still be installed to start the server.
- **With a cache store, a capture is cached as it arrives,** in `.iv_cache/<capture name>/<capture name>/` beside it, by the session that streams, which holds its lock for the whole stream. The capture is read as whole blocks, which end at the block size or a change of date and are encoded and written, and the **open tail** after them, which is read again from the text each time the capture grows. The tail is filtered and searched like any block, and replaces the panels' last block; it is the only block ever replaced, and only by one with the same lines and more, so no row moves. When the stream ends, the last block is written and the journal sealed. A capture deleted at app start takes its cache with it.

### 4.9 The cache

The requirements are in docs/upgrade/INTENT.md, section 6, and the design in [upgrade/04_cache/DESIGN.md](upgrade/04_cache/DESIGN.md).

- Each source has a folder `.iv_cache/<name>/<identity>/` beside it, or in the browser's private file system, with an append-only `blocks.pack`, a `journal` and `writer.lock`. The identity is a hash of what the file system says identifies the file (`FileSystem::identity`: for a file on disk, its size, time and first and last 1,000 bytes; for a capture, its name), so a changed file gets a new folder, and the old one is removed at the next open. A folder that cannot be written means the file is read as text, which is no error.
- A block of the cache is complete on its own, in three zstd frames: meta (dictionaries of PID, TID and tag, and the block's one date), filter columns (levels, numbers, time differences in ms, line lengths) and messages. A filter on the level, PID, TID or tag decodes only the first two.
- The journal has a header, a checksummed record per block, and a sealed record. It is read once at open, and only what is appended after. A record that is torn or fails its checksum ends what is trusted.
- **The check:** before a load, `CheckTask` looks at each file in turn and gives it a plan. Sealed: read the pack. Resumed: a writer stopped part way; the cache is cut to its last good block and built on from there. Built: there was none. Followed: another engine holds `writer.lock`; its blocks are read as its journal grows, and if it dies its lock is free, and this engine takes over. Text: no cache.
- A block built from text is **written before it is added**, one write at a time in block order, so no row is shown past the newest block of the cache. A block of text whose lines are of two dates is never made: text blocks of a file being cached end at a change of date.
- The locks are the operating system's: `flock` on macOS and Linux, a handle opened without sharing on Windows, an OPFS sync access handle in the browser. They end with their process. A sealed cache is read without any lock.
- `EngineSettings::useCache` turns it off; so does `--no-cache` in the command-line tool and the bench. The tests read `tests/data` without it, so no cache is written in the sources.
- The browser removes the caches no tab holds when the app starts. A request to remove caches by hand is later work.

## 5. App and UI

### 5.1 App layer (Elm Architecture)

```
wait for input or engine wake
turn both into Msg values -> apply them -> run Cmds
draw the frame
```

- **The Model holds UI state only.** The log stays in the engine, so updating the Model stays cheap.
- A **Cmd** describes an effect. `Runtime` executes it, usually by posting a request.
- Session events become `Msg` values, so the update functions are the only place state changes, and can be tested without a window or a device.
- File order is decided here: alphabetical by default, changeable by the user. A new order means opening the files again.
- Short-lived widget state, such as column widths during a drag, may stay inside ImGui.
- The scroll position is anchored to a `LineId`.
- Filters and bookmarks belong here, not in the engine. Storing them is not designed yet, and must go through an interface so this layer makes no OS calls.
- Bookmarks keep a copy of their rows, so they can be shown and judged without the engine.
- The runtime and the features are described in [features/app-layer/DESIGN.md](features/app-layer/DESIGN.md).
- The app redraws only when something happens, with a few extra frames for ImGui to settle. `Window::frame` does this: it waits for input or a wake, and while a text field has the cursor it also draws every 250 ms so that the cursor blinks. A view that waits for time to pass, as the quick filter does for typing to stop, asks for a frame with `Window::redrawWithin`.

### 5.2 UI (Dear ImGui)

- **Custom virtual scrolling is required.** ImGui scroll positions are `float`, which loses precision long before tens of millions of rows. The table draws a window of rows and drives its own scrollbar with a 64-bit row index.
- SDL3 and its 2D renderer, which draws with the system's own graphics: Metal on macOS, and later Direct3D on Windows and WebGL on web. OpenGL was used first and replaced, since it needed more memory (9.9).
- The log view and the search results use the same table component, which lives in `ui-kit` with the themes (5.4).
- A file list shows the load order and lets the user change it.
- The log panel is self-contained, ready for a layout shared with shell and scrcpy.

### 5.3 Scrolling

- The UI never reads the disk. The position moves at once, and rows not yet received are drawn as placeholders.
- The newest request wins. A fling does not queue the positions it passed.
- The UI asks for more than the screen, such as a page above and below, so most scrolling uses rows it already holds. The engine caches nothing.
- The scrollbar range is frozen while dragging.
- On a 1,000 pixel scrollbar with 75 million rows, one pixel is 75,000 rows, so wheel, keyboard, go to line and search results are needed for fine movement.

```
thumbHeight = max(MIN_HEIGHT, track * visible / total)
thumbTop    = (track - thumbHeight) * firstRow / (total - visible)
dragging:     firstRow = thumbTop / (track - thumbHeight) * (total - visible)
```

There is no scrollbar when `total <= visible`. ImGui's internal `ScrollbarEx` accepts 64-bit values, though internal functions can change between versions.

The rows on screen are fetched first, and the margin around them afterwards: a screen above and below, fetched again only when the view comes within half a screen of what is held. A fetch with the margin is three times the screen, and the cost grows with the rows (9.8).

### 5.3.1 The table

`VirtualTable` shows the log and the search results. **It holds no rows:** it asks for those in view, so its cost does not grow with the log. It is built: the arithmetic (`TableScroll`) and the selection (`TableSelect`), both in `ui-table`, and in the kit the drawing with its own scrollbar, column dragging, cut text (`TextCut`) and highlights.

```cpp
class TableSource {
 public:
  virtual uint64_t rowCount() const = 0;
  // Empty if the row has not arrived yet: it is drawn as a placeholder.
  virtual std::optional<RowStyle> style(uint64_t row) const = 0;
  virtual TableCell cell(const CellId& cell) const = 0;  // row and column
};
```

- A cell's highlights are byte ranges of its text, in order. Cut text that hides a highlight has its "…" highlighted.
- A click selects a row, and is told as `pressed`, also on a row selected already. Shift-click or dragging selects a range. Dragging above or below the rows scrolls them, by less than a screen a frame, so that every row passed is shown. While it scrolls, the table asks for further frames (`animating`). The arrows move the selection, or scroll when there is none. ⌘↑ and ⌘↓ go to the ends, and ⌘C asks to copy.
- A right-click asks for a menu (`menu`), after selecting the row alone if the selection does not have it. The menu is the view's, drawn with the kit's `ContextMenu`.
- `jumpTo`, given for one frame, brings a row to the middle if it is out of view, and stops following. Go-to-line by a line number is the app's: it asks the engine which row the line is.
- The kit defines `TableSource`; the gallery, and later the log view and the search results, implement it. It answers at once from memory, never reading the disk or waiting for the engine.
- The table takes the position, selection and column widths, and returns what changed, the rows in view, and any request to copy.
- A position is a 64-bit row and the part of it above the top edge. Dear ImGui's own scrolling is not used, since its `float` cannot tell rows apart in a large log.
- **Following:** a view moved to the last row stays there as rows are added, until moved away. Where every row fits, moving changes nothing.
- Rows are only appended during a load, so positions and selections keep their meaning. A new filter or file list changes it, and the app then finds the line again.
- While following a stream, the source counts only up to the newest row whose text has arrived, so that the bottom of the screen is not placeholders.
- The scrollbar's range is frozen while it is dragged. Dragging the thumb to the bottom goes to the newest row, and pressing the track brings the thumb there.
- **Wheel and trackpad** are told apart by their values, since neither Dear ImGui nor SDL says which sent them (`TableWheel`): a mouse wheel gives whole numbers and scrolls 3 rows a notch, and a gesture with a fraction in it is a trackpad's and follows the fingers. This holds for macOS only.
- What the widget remembers between frames, such as a drag, is kept by the caller in a `TableMemory`.
- Copying is the app's job, since a selection may hold rows never fetched. Reading the files to copy is highly discouraged, so each list keeps the text of the selected lines it has held, as the selection grows. At ⌘C only the lines never held are read, all in one `FetchCopy`, which a newer `FetchRows` does not replace. A copy is limited to 10,000 rows: of a longer selection the first 10,000 are copied. If some cannot be read, nothing is copied. A new filter or file list clears the selection and the lines kept with it.
- **Clicking a line stops following** (decided 2026-12-03), as dragging does.

### 5.4 UI kit

All views are built from one set of design tokens and components, in `iv_ui_kit`. All of this section is built (tasks 3.1 to 3.4); no view uses it yet.

**The rule:** a feature's views take every color, size, font and widget from the kit. They may call Dear ImGui directly for layout, such as placing items on one line, but give it no color or size of their own. A missing token or component is added to the kit, not made in the view. The build does not enforce this; it is checked in review.

**Tokens** are `constexpr` data in C++ (`Tokens.h`), with no file to load. Views name a purpose, never a color of their own.

| Tokens | Holds |
|---|---|
| `ColorToken` | 16 colors by purpose: table, panel, bar, raised, line, strong, hover, text, dim, faint, selected, focus, accent, on accent, hit, hit text |
| `MarkColor` | 10 colors for filters and levels. Errors are red, warnings yellow, success green |
| sizes | spacing steps, corner radius, row, control, bar and status heights, font and icon sizes |

- **Look (chosen 2026-12-03): Graphite.** Plain neutral greys, nearly square corners, and color only where it means something: warnings, errors, fatals and the user's filters. The web app's colors are not followed.
- A dark and a light theme give values to the same names. `Theme` returns them, and `Theme::apply` puts them into Dear ImGui's own style, so that what it draws by itself matches. Switching only redraws.
- Text and marks are checked for a contrast of at least 4.5 on what they are drawn on, in both themes (`ThemeTest`). `faint` is for disabled things only.
- Sizes are in logical units, multiplied by the display's scale, so no view assumes the Mac's.
- The kit knows nothing of logcat: `logcat/ui` maps log levels and filters to marks.
- A filter's color is one of the 10 marks, not any color, so it stays readable in both themes.
- The gallery starts with the system's mode and follows its changes until another is chosen. The chosen mode is not remembered after a restart until storing is designed (5.1).

**Components:**

| Group | Components |
|---|---|
| Layout | toolbar, side panel with section headers, splitter, status bar |
| Controls | button (text, icon, or both), toggle button (levels, match case), segmented control (filter kind), color swatch picker, checkbox, text field with an error state, tooltip |
| Composite | list row (filters, bookmarks, file order), dialog, progress, empty state |
| Data | `VirtualTable`: 64-bit scrolling, columns, row color, highlights, selection, placeholder rows |

A component takes values and returns what happened, such as a click or a changed text. It keeps no app state, so views can turn what happened into `Msg` values.

- Each is a class with a static `draw`, or `begin` and `end` around what it holds (dialog, toolbar, status bar, side panel). It is given a spec struct and a `Look`.
- It takes its place at Dear ImGui's cursor, so views lay components out with `SameLine` and child windows.
- What must last between frames of a drag, as for a splitter or the table, is kept by the caller in a memory struct.
- The text field is Dear ImGui's own underneath, so input methods work.

**Fonts and Korean text:**

- Inter for the interface and JetBrains Mono for log text, each in two weights, and Lucide for icons. All are in `assets/`, with their licences. `Fonts::load` adds them to Dear ImGui.
- Two fonts fill in the letters those lack, after the icons: Noto Sans CJK KR cut down to Hangul, kana and symbols (1.6 MB, made by `scripts/subset_hangul_font.py`; Chinese characters, Hanja included, are left out for size), and Noto Sans Arabic (0.14 MB). If the Hangul file is missing, the system's font is used: AppleGothic on macOS, Malgun Gothic on Windows.
- Each is sized so that its em matches the face's own: Dear ImGui sizes a file by its height, and these are taller than Inter and JetBrains Mono. The height is read from the file's `head` and `hhea` tables, so a system font is sized right too.
- Dear ImGui does no shaping and no right-to-left layout: Arabic letters show in their isolated forms, left to right. Shaping (HarfBuzz) would be work of its own.
- Dear ImGui sizes a font by its line height, not its em square, so `Fonts` converts each size.
- Icons come before other fonts in the order of looking up a character, since Inter and the system's font have characters of their own at the same codes.
- A font file is mapped into memory (`platform::MappedFile`), not copied: the app maps it, from `assets/` beside the program, and gives the kit the bytes, which must outlive the window. Mapping is not written for Windows yet.
- Dear ImGui 1.92 or later loads glyphs as they are first drawn, so the thousands of Hangul syllables need no list up front.
- A Hangul syllable is wider than a Latin letter, so widths are measured, never counted from characters, and text is cut between characters, not bytes.
- Typing Korean goes through the system's input method. On macOS neither SDL nor Dear ImGui shows the syllable being composed, so `Window` draws it, underlined, at the text cursor. It covers what is to the right of the cursor until it is finished.

**Gallery:** `apps/ui-gallery` has a page for the tokens, fonts and icons with Korean sample text, one for the table with 75 million made-up rows, and one for the other components, with a switch between the themes.

**Window:** the SDL3 window, its renderer and the Dear ImGui frame are in `iv_ui_window`, used by the gallery and later the viewer. It knows nothing of `Runtime`: `frame` takes a function that draws. Its header shows no SDL or Dear ImGui type but by name. `iv_ui_gallery --screenshot FILE.png [dark|light]` draws in a hidden window and saves the frame, which is also its test.

## 6. Bootstrap

Modules receive their dependencies through constructors. Each app has factories that create the objects, and its `Main.cpp` owns them. There is no service locator and no DI framework.

### 6.1 Rules

1. `Provider<T>::create(...)` is a factory. It takes dependencies as parameters and returns a `std::unique_ptr<T>`, or a `std::expected` of one where creating it can fail, as for a window.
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

// The concrete pool, because the app has to shut it down.
template <>
class Provider<platform::ThreadPool> {
 public:
  static std::unique_ptr<platform::ThreadPool> create();
};

template <>
class Provider<logcat::Engine> {
 public:
  static std::unique_ptr<logcat::Engine> create(const logcat::Ports i_ports,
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
  const auto pool = Provider<platform::ThreadPool>::create();

  // 3. Window and renderer
  const auto window = Provider<Window>::create(config);

  // 4. Shared services
  const auto adb = Provider<adb::Client>::create();
  const auto devices = Provider<ports::DeviceService>::create(*adb, *pool);

  // 5. Features, one set per panel
  auto engine = Provider<logcat::Engine>::create(
      logcat::Ports{*files, *spool, *devices, *pool}, window->waker());
  logcat::LogcatEffects effects(*engine, *host);
  logcat::EngineSource source(*engine);
  mvu::Runtime<logcat::AppUpdate> runtime({}, effects, {source},
                                          window->waker());

  // 6. Run, then shut down
  while (window->frame([&] {
    runtime.step();
    AppView::draw(runtime.state(), look, memory, runtime.dispatcher());
  })) {
  }
  engine.reset();  // stops the engine's thread, before the pool it uses
  pool->shutdown();
}  // objects are destroyed in reverse order
```

- Services are created through providers. Plain objects, such as `Config` and `Runtime`, are constructed directly.
- Each panel with its own filters has its own engine. Engines share the file system and the pool.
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
| Lifetime really shared: a `Looper` and a `Run` that tasks keep alive, a `FilteredBlock` that a row read needs | `std::shared_ptr<T>`, rarely |

| Situation | Use | Examples |
|---|---|---|
| Failure that is expected and the caller should handle | `std::expected<T, base::Error>` | file not found, read error, invalid regex |
| Failure that cannot reasonably be recovered locally | let the exception propagate | out of memory |
| A bug in our code | `assert`, then fix it | index out of range |

- Check a `std::expected` before using `*` or `->`: on an error they are undefined behaviour. `.value()` throws instead.
- `std::expected` does not catch exceptions. Code that must turn one into an error value catches it explicitly.
- **No exception may leave `main` or a thread's function**, because an escaping one calls `std::terminate`. `main` catches everything. `Task::run` and `Handler::handle` are `noexcept`: a task posts its failure as a result, and `Session` reports it as `EngineError`.

## 8. Files and folders: roles and responsibilities

### 8.1 Top level

| Path | Role |
|---|---|
| `CMakeLists.txt`, `CMakePresets.json` | build entry point, and the named debug, release and sanitizer builds |
| `cmake/` | shared build rules |
| `modules/` | all reusable code, one library per folder |
| `apps/` | executables: providers and `main`, kept thin |
| `tests/` | tests, mirroring `modules/`, with integration and boundary tests beside them |
| `bench/` | `iv_bench`: times a load of generated logs and row fetches, and checks the rows |
| `scripts/` | Python developer tools: the test log generator, and dropping files from the cache before a benchmark. `pyproject.toml` and `uv.lock` pin their environment |
| `assets/` | the bundled fonts and icons, and their licences |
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
├── include/iv/logcat/engine/    # public headers: only what another module includes
└── src/                         # implementation and internal headers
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
| **`modules/mvu`** | the Elm runtime, templates only | |
| `Runtime.h` | holds the state, applies messages, runs commands | exists |
| `Feature.h`, `Step.h`, `Compose.h` | what a feature is, what applying a message gives, and holding children | exists |
| `Dispatch.h`, `EffectRunner.h`, `Source.h` | sending messages, carrying out commands, bringing in news | exists |
| `Overloaded.h` | one branch per message type | exists |
| **`modules/ports`** | interfaces to the outside world | |
| `ByteSource.h` | random-access reading | exists |
| `FileSystem.h` | opens a `ByteSource` | exists |
| `TempFile.h`, `TempFileStore.h` | temporary files that are read as they grow, for streams | exists |
| `DeviceService.h`, `LiveSource.h`, `ServerLauncher.h` | the devices, a device's log, and starting the server they are reached through | exists |
| `Executor.h` | running work on threads | exists |
| **`modules/platform`** | OS implementations of the ports | |
| `StdFileSystem` | files through the standard library | exists |
| `ThreadPool` | `Executor` | exists |
| `MappedFile` | a file's bytes without copying them, such as a font's | exists, macOS only |
| `DiskTempFileStore` | `TempFileStore` on disk, and deleting old files | exists |
| `ExecutablePath` | the folder of the running program, which captures are written beside | exists, macOS only |
| `SocketTransport`, `ProcessServerLauncher`, `AdbLocator` | sockets for ADB, running `adb start-server`, and finding `adb` | exists, macOS only |
| **`modules/adb`** | the ADB protocol | |
| `Transport.h`, `Stream.h` | the way to the server, which others implement | exists |
| `Handshake`, `DeviceListDecoder`, `ServiceName` | the server's protocol, without I/O | exists |
| **`modules/device`** | devices, shared between features | |
| `AdbDeviceService` | `DeviceService` over ADB | exists |
| **`modules/ui-table`** | table logic without ImGui, for the kit and the app | |
| `TableTypes.h`, `TableScroll`, `TableSelect` | a table's position and selection, and the arithmetic of both | exists |
| **`modules/ui-kit`** | ImGui pieces not tied to logcat | |
| `Tokens.h`, `Theme` | design tokens, and the dark and light themes | exists |
| `Fonts`, `Icons.h` | the fonts, and the icons by name | exists |
| `TableSource.h`, `TableWheel`, `Look.h` | what a table asks for, wheel movements, and what a component is drawn with | exists |
| `VirtualTable`, `TextCut` | large table, and cutting text to a width | exists |
| `Button`, `ToggleButton`, `SegmentedControl`, `SwatchPicker`, `Checkbox`, `TextField`, `Tooltip` | controls | exists |
| `Text` | words in a view: ordinary, dim, wrong, wrapped | exists |
| `Dropdown` | one of several, listed under a button | exists |
| `ListRow`, `ContextMenu`, `Dialog`, `Progress`, `EmptyState` | composite pieces | exists |
| `Toolbar`, `StatusBar`, `SidePanel`, `Splitter` | layout | exists |
| `src/Draw` | private: what the components are drawn from | exists |
| **`modules/ui-window`** | window and renderer | |
| `Window` | the SDL3 window, its renderer, the Dear ImGui frame, the text being composed, the system's file chooser and the clipboard | exists |
| **`modules/logcat/core`** | pure logic: no I/O, no threads | |
| `LogLine.h` | one parsed line and `LogLevel` | exists |
| `LogLineParser` | parses `threadtime` | exists |
| `LineIndex` | finds a line within a block | exists |
| `LineBits` | one bit per line: set, count, find | exists |
| `Filter.h` | `Filter`, `FilterSet`, `Predicate` | exists |
| `TextMatch.h`, `TextMatcher` | a regular expression, compiled, and matching it | exists |
| `TextFinder` | where a pattern matched, to highlight it | exists |
| `LineAssembler` | whole lines out of pieces of a stream | exists |
| `FilterEvaluator` | visibility of a line, and which filters match it | exists |
| **`modules/logcat/api`** | what the app and an engine share: header-only | |
| `Engine.h` | the interface of an engine: post a request, drain the events | exists |
| `Request.h`, `Event.h` | what goes in and what comes out | exists |
| `LineId.h`, `Row.h`, `RowText.h` | line identity, a line sent to the app, and the text of its parts | exists |
| `RequestError.h` | why a request was rejected | exists |
| **`modules/logcat/engine`** | log state, jobs and threads. Public: `ThreadedEngine.h`, `Ports.h` and `EngineSettings.h`; the rest is in `src/` | |
| `ThreadedEngine` | the engine's front door: owns the looper, session, input and thread, and starts and stops the thread | exists |
| `Ports.h`, `EngineSettings.h` | what the engine needs from outside, and its sizes | exists, grows |
| `BlockReader` | reads a source in blocks ending on line boundaries | exists |
| `BlockProcessor`, `FilteredBlock.h`, `LayeredBlock` | work on one block (indexing it, evaluating its layers), what a panel keeps of it, and what a run keeps | exists |
| `LayerSet` | the filters, versions and limits of the layers | exists |
| `RowMap` | maps row numbers to lines and back, across files | exists |
| `ReadBuffer.h` | a read buffer with one compiled evaluator for each layer | exists |
| `Message.h`, `Handler.h` | what a looper carries, and what receives it | exists |
| `Looper`, `LooperThread` | the message queue and its loop, and a thread running it. Internal to the engine | exists |
| `InputManager` | accepts requests. Internal to the engine | exists |
| `BlockSource.h`, `FileSetReader`, `CaptureReader` | where a load gets its blocks: files one after another, or a capture as it grows | exists |
| `IngestThread`, `DeviceFeed`, `LiveInput.h`, `CaptureExtent.h` | writing a device's log to a file, and what reaches the session from the device threads | exists |
| `EventSink.h`, `EventOutbox` | where events go, and what holds them for the app | exists |
| `NullEventSink.h`, `NullExecutor.h` | what a replaced run is switched to | exists |
| `Session` | handles messages, replaces runs and holds the capture | exists |
| `Run`, `PanelState`, `WorkerResult.h`, `RunTasks` | one load, its two panels and the rechecks of blocks, with their tasks and results | exists |
| `RowReader` | reads the rows chosen for a fetch | exists |
| `RowView` | a list of rows and the fetches made of it: chooses what to read next | exists |
| `BlockRereader` | reads blocks of a load again, to evaluate layers on them | exists |
| **`modules/bridge/local`** | where an engine runs | |
| `LocalBridge` | gives the app a `ThreadedEngine` in its own process, as an `Engine`. Only `apps/` use it | exists |
| **`modules/logcat/app`** | Elm layer, no ImGui, one folder per feature | |
| `AppState`, `AppMsg`, `AppUpdate`, `Cmd` | the root: its state, messages, update and commands | exists |
| `Host.h`, `LogcatEffects`, `EngineSource` | what the system must do, carrying out commands, bringing in engine events | exists |
| `files/` | choosing, ordering, opening and closing files, and following their load | exists |
| `rows/` | the shared list of rows: scrolling, selection and which rows to fetch | exists |
| `log/` | the log's rows, and the selected line | exists |
| `filters/` | the user's filters, applying them, and a row's color | exists |
| `search/` | entering a pattern, following the search, its list of results | exists |
| `copy/` | putting selected lines on the clipboard | exists |
| `bookmarks/` | the bookmarked lines, and which of them the filters hide | exists |
| `stream/` | the devices, starting and stopping a stream, and following how it goes | exists |
| **`modules/logcat/ui`** | ImGui views | |
| `AppView` | lays out the window and keeps what is on screen only | exists |
| `TopBar` | two rows in four groups: opening files; the device; the quick filter with the level buttons, and the search; the theme | exists |
| `LogView`, `SearchPanel`, `DetailPanel` | the log, the search results and the selected line | exists |
| `FilterPanel`, `FilterDialog`, `FilesPanel` | the filters, editing one, the files and their order | exists |
| `BookmarkPanel`, `RowMenu` | the bookmarks, and the right-click menu of a list of rows | exists |
| `StatusLine` | what is open, how far it has got and what was copied | exists |
| `RowTable`, `RowSource`, `Highlighter`, `Format` | a list of rows as a table, what to mark in it, and wording | exists |
| `StreamControls`, `StreamPanel` | the device, Start, Stop and pause in the top bar's second group, and the stream's file | exists |

### 8.4 Apps and tests

| Path | Responsibility | State |
|---|---|---|
| `apps/cli/` | command-line tool: `Arguments` reads the command line, `DeviceCommands` does `devices` and `logcat`, `Report` prints what the engine says, `Main.cpp` and `Provider` wire it | exists |
| `apps/desktop/` | desktop viewer: `Main.cpp`, `Provider`, `DesktopHost` (chooser and clipboard) and `Options`. `ProviderWindows.cpp` comes with Windows | exists |
| `apps/common/` | what the apps with a window share: where their fonts come from | exists |
| `apps/ui-gallery/` | shows every UI kit component: `Gallery` draws, `Main.cpp` and `Provider` wire it | exists |
| `apps/web/` | web viewer | M6 |
| `tests/<module>/` | unit tests, one executable per module | exists |
| `tests/integration/` | the engine on its own thread, with the real pool and files, alone and under the app | exists |
| `tests/data/` | small sample logs, and a few kilobytes from the log generator | exists |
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

### 9.3 Fetching rows

Taken on 2026-11-30 on the same machine, with a throwaway program that did a fetch's steps with the real classes, before `Run` could fetch: find the rows, hand a task to the pool, open the file and read, post back. Rows at random places in a 900 MB file in the file cache.

| Rows | Median | 99th percentile |
|---|---|---|
| 60 | 0.15 to 0.17 ms | 0.36 ms |
| 200 | 0.29 to 0.39 ms | 0.75 to 0.81 ms |
| 1,000 | 0.89 to 1.05 ms | 1.3 to 1.5 ms |
| 60, while all 4 workers parse | 1.0 ms | 1.7 to 2.0 ms |

A raw 16 KB read from the SSD, about what 60 adjacent rows need, took 0.15 ms (median) and 0.7 ms (99th percentile).

### 9.4 Loading 10 GB (milestone M1)

Taken on 2026-11-30 on the same machine with `bench/iv_bench`, release build, mains power: 10.74 GB (10 GiB) in 100 files from `scripts/log_gen.py`, 80.5 million lines of 133 bytes on average. "From the SSD" means the files were dropped from the cache with `scripts/evict_cache.py` first. Settings then (the defaults until task 2.6): 4 workers, 5 buffers, 4 MB blocks. While loading, 60 rows at a random place were fetched about every 16 ms. Three runs each.

| What | Target | From the SSD | Already cached |
|---|---|---|---|
| First rows on screen | under 1 s | 6.7 to 8.3 ms | 5.3 to 6.1 ms |
| Whole load | at most 15 s | 3.56 to 3.69 s | 3.38 to 3.43 s |
| Peak memory footprint | under 500 MB | 45 MB | 45 MB |
| 60 rows during the load, median / 99th percentile | within a frame or two | 0.5 to 0.6 / 1.5 to 1.7 ms | 0.5 to 0.55 / 1.9 to 3.4 ms |
| 60 rows after the load, median / 99th percentile | | 0.06 to 0.11 / 0.11 to 0.48 ms | |

- Line and row counts matched the generator's in every run, and no fetched row was wrong, including 10,000 fetches (610,000 rows) in one run.
- `iv_cli` loaded the same 100 files in 3.77 s from the SSD, with the same counts.
- Fetches after the load come from the cache, since the load has just read the files.

Other settings, from the SSD, median of three runs:

| Workers | Buffers | Block | Load | First rows | 60 rows during the load, median / p99 | Memory |
|---|---|---|---|---|---|---|
| **4** | **5** | **4 MB** | **3.83 s** (3.33 to 3.91) | **6.7 ms** | **0.81 / 1.88 ms** | **45 MB** |
| 2 | 3 | 4 MB | 6.11 s | 10.4 ms | 0.81 / 3.02 ms | 36 MB |
| 3 | 4 | 4 MB | 4.39 s | 8.9 ms | 0.80 / 2.08 ms | 41 MB |
| 6 | 7 | 4 MB | 3.35 s | 7.8 ms | 0.21 / 0.65 ms | 49 MB |
| 8 | 9 | 4 MB | 3.35 s | 7.8 ms | 0.22 / 0.38 ms | 49 MB |
| 4 | 3 | 4 MB | 4.33 s | 7.9 ms | 0.20 / 0.36 ms | 36 MB |
| 4 | 8 | 4 MB | 3.59 s | 9.1 ms | 0.85 / 1.57 ms | 49 MB |
| 4 | 12 | 4 MB | 3.60 s | 9.4 ms | 0.86 / 1.62 ms | 49 MB |
| 4 | 5 | 1 MB | 3.75 s | 3.5 ms | 0.24 / 0.58 ms | 30 MB |
| 4 | 5 | 16 MB | 3.95 s | 23.3 ms | 1.33 / 6.14 ms | 107 MB |

- Fewer than 5 buffers for 4 workers leaves workers idle, and more than 5 gains nothing.
- 6 workers load about 10% faster than 4, which is close to the spread between runs. 8 gain nothing over 6.
- 1 MB blocks load as fast as 4 MB, with sooner first rows, quicker fetches and less memory. 16 MB is worse in every way.
- **The defaults were left unchanged then:** the targets were met with room to spare, and filters (M2) change the cost of a block. They were chosen again with filters in 9.8.

**External drive.** The same data and settings on an external SSD (APFS, USB, link speed 10 Gb/s), three runs each:

| What | From the external SSD | Already cached |
|---|---|---|
| The drive alone: reading the files one after another | 10.96 to 11.01 s (0.98 GB/s) | |
| Whole load | **11.13 to 11.15 s** (0.96 GB/s) | 2.79 to 3.01 s |
| First rows on screen | 11.6 to 21.3 ms | 5.3 to 5.7 ms |
| Peak memory footprint | 36 MB | 45 MB |
| 60 rows during the load, median / 99th percentile (rows already read, so cached) | 0.11 / 0.20 to 0.24 ms | 0.5 to 0.8 / 1.8 to 1.95 ms |

- **This drive needs 11 s just to read the files,** and the load takes about 1% longer than that. The target was 10 s at the time, and was raised to 15 s on 2026-12-01 for drives like this one.
- `iv_cli` also took 11.13 s, with the generator's line and row counts.
- A raw read straight from the drive, 500 of each size: 16 KB took 0.55 ms (median) and 0.73 ms (99th percentile), with one read of 44 ms; 64 KB took 0.65 and 0.86 ms.
- Cached loads vary by about 15% from one session to another (2.8 to 3.4 s), more than within a session.

Not measured: Windows, a hard disk or network drive, a real device's logs, and a row fetch through the engine that must go to the disk.

### 9.5 Matching filters

Taken on 2026-12-01 on the same machine, release build, throwaway programs: about 1 million generated lines held in memory, with 83 bytes of message each. Patterns share words with the logs and match nothing, so every filter is tried on every line: the worst case. Parsing alone is 73 ns per line.

**`TextMatcher` as built (RE2):**

| Per line | Nanoseconds |
|---|---|
| 1, 10 or 20 filters on the message, with or without case | 120 to 124 |
| 10 filters on the tag, case ignored | 25 |
| 20 filters on the message, tried only on errors (7% of lines) | 11 |

Time to parse and filter 10.74 GB at the measured rate, without reading it, case ignored, each thread with its own matcher:

| Filters on the message | 3 threads | 5 | 7 | 9 |
|---|---|---|---|---|
| none | 1.9 s | 1.4 s | 1.1 s | 1.0 s |
| 10 | 5.3 s | 3.8 s | 3.0 s | 2.8 s |
| 20 | 5.4 s | 4.1 s | 3.3 s | 2.8 s |

- A load has 3 parsing threads today, so 20 filters fit the target. A real load also reads the files, so these times are lower bounds.
- **Each thread needs its own copy.** With one RE2 set shared, 7 threads took 25.8 s for 20 filters instead of 3.9 s.
- A copy for 20 filters took under 1 MB. Patterns built to be costly used up to the 8 MB budget.

**Why RE2.** Compared on 20 filters on the message, case ignored:

| Engine and way of use | Per line | 10.74 GB, 3 threads |
|---|---|---|
| RE2, one set of patterns | 123 ns | 5.4 s |
| PCRE2 with JIT, patterns joined into one | 377 to 392 ns | 12.5 s |
| PCRE2 with JIT, one by one | 631 to 703 ns | 20.7 s |
| RE2, one by one | 1,379 ns | 41 s |
| ripgrep 16.0.0, whole 133-byte line, no parsing, for comparison | 190 ns | 6.1 s (reading cached files) |

- RE2 is slower than PCRE2 for a single filter (about 120 ns against 17 to 64), which does not matter at these rates.
- RE2 does not backtrack, so no pattern can hang the load. It has no look-arounds or back-references.

**`FilterEvaluator::isVisible`** (task 2.2), on the same data, filters on the message unless said otherwise, case ignored. Two runs, within 2% of each other. Times for 10.74 GB are parsing and filtering in memory, without reading.

| Filters | Per line | 3 threads | 7 threads |
|---|---|---|---|
| none | 4 ns | 2.0 s | 1.2 s |
| 20 negative, or 20 positive, none matching | 126 to 135 ns | 5.5 s | 3.2 s |
| 10 tag + 10 message, negative | 155 ns | 6.1 s | 3.6 s |
| 10 positive that often match + 10 negative | 193 ns | 7.4 s | 4.1 s |
| 10 negative + 10 positive, none matching | 257 ns | 9.1 s | 5.4 s |
| 20 negative, limited to errors | 39 ns | 3.3 s | 2.0 s |
| 8 negative and 6 positive with a level condition, and 6 plain negative | 294 ns | **13.0 s** | 6.1 s |

- **A mixed set like the last one takes 13.0 s on today's 3 parsing threads, without reading,** which leaves little under the 15 s target. More threads help. The number was chosen in task 2.6, with a real load: see 9.8.
- Asking every filter which pattern matched, as the first version did, cost 227 to 308 ns where the plain search now costs 126 to 155.

### 9.6 Searching 10 GB (task 2.5)

On the Apple M4, release build, 4 workers, 5 buffers (the settings before 9.8), no filters: 80,408,932 rows in 100 files, 10.74 GB, on an external USB SSD. Averages of 5 runs.

| Search | First hit received | Finished | Hits |
|---|---|---|---|
| `#a1f`, right after the load | 16 ms | 11.13 s | 19,659 |
| `#a1f`, files dropped from the cache | 28 ms | 11.14 s | 19,659 |
| `activity\|error` ignoring case, files dropped | 18 ms | 11.12 s | 26,107,494 |

- **The drive is the limit.** A plain read of the files took 11.16 s and the load 11.13 s. The number of hits made no difference.
- Searching right after the load was no faster than with the files dropped from the cache. Why they are not served from RAM has not been looked into.
- Peak memory of the process, through the load and three searches, was 65 to 69 MB.
- The counts agree with ripgrep's, apart from 16,176 lines that do not parse and so are never searched.
- Search time where the drive is not the limit is not measured.

### 9.7 Estimates

- A load with heavy text filters: see 9.5 for matching alone. A whole load with heavy filters is in 9.8: 9.1 s from the internal SSD and 11.2 s from the external one with the chosen settings.
- For about 80 million lines (10 GB), search hits will take about 10 MB, as visible bits do now.

### 9.8 Choosing the settings (task 2.6)

Taken on 2026-12-01 and 2026-12-02 with `bench/iv_bench`, release build, on a MacBook Air (M4 with 4 performance and 6 efficiency cores, 24 GB, **no fan**), mains power. 10.74 GB in 100 files, 80,408,932 rows, loaded from the internal SSD and from the external USB SSD of 9.4. The files were dropped from the cache before every run, and in every run the counts matched the generator's and no fetched row was wrong. The filter sets are in [bench/FilterSets.h](../bench/FilterSets.h): `plain` is 10 negative filters on the message that match nothing, `mixed` has 14 negative and 4 positive filters and 2 color filters and shows 64.3% of the rows, `sparse` has 10 positive filters and shows 0.24%.

**Chosen:** workers = the number of cores, at least 2 and at most 6; buffers = workers + 1; blocks of 1 MB. The tool (`iv_bench`) has the same defaults. Before, they were 4 workers, 5 buffers and 4 MB.

**Whole load with `mixed` filters, internal SSD**, 60 s without load between runs:

| Workers | Buffers | Block | Load | Memory |
|---|---|---|---|---|
| 4 (before) | 5 | 4 MB | 11.14 s | 47 MB |
| **6** | **7** | **1 MB** | **9.12 s** (8.90 to 9.15, 3 runs) | **35 MB** |
| 8 | 9 | 4 MB | 7.31 s | 65 MB |
| 10 | 11 | 4 MB | 6.44 s | 73 MB |
| 10 | 14 | 4 MB | 6.42 s | 86 MB |
| 10 | 11 | 1 MB | 6.21 s | 40 MB |

`plain` filters, 2 runs each: 4 workers, 5 buffers, 4 MB took 5.73 s and 6 workers, 7 buffers, 1 MB took 4.56 s. Without filters the load was 3.4 s with 4 workers and the same with 10, so the read limits it.

**External drive**, 40 s without load between runs. Reading the files takes 11.1 s, so more workers help little:

| Filters | 4 workers, 5 buffers, 4 MB | 6 workers, 7 buffers, 1 MB | 10 workers, 11 buffers, 4 MB |
|---|---|---|---|
| none | 11.13 and 12.39 s | not measured | 11.17 and 11.18 s |
| `mixed` | 12.98 and 14.41 s | 11.18 and 11.15 s | 11.16 and 11.16 s |

**Heat matters.** The Mac has no fan. With 4 workers and 5 buffers and `mixed` filters, three runs back to back took 13.33, 16.0 and 16.7 s, which misses the 15 s target, and 11.2 to 12.6 s after 4 minutes idle. In a back-to-back sweep (median of 3, buffers = workers + 1, 4 MB) the loads with `mixed` filters took 16.00 s with 4 workers, 12.53 with 6, 10.51 with 8 and 8.74 with 10. The 6 workers were not run hot with 1 MB blocks.

**Why 6 and not one per core.** 4 workers parse about 1 GB/s with `mixed` filters, so each does about 0.24 GB/s, and 6 keep up with a disk of 1.4 GB/s, the fastest measured on the Windows machine (1.1 to 1.4 GB/s). On a slow drive more workers add little, and on a developer's machine the cores are shared with the IDE, an emulator and builds. 8 workers took 7.3 s here, 1.8 s less than 6, and 10 took 6.4 s.

**1 MB blocks** were as fast as 4 MB or faster, with less memory (40 against 73 MB) and quicker fetches during a load (99th percentile 2.7 against 9.8 ms with 10 workers). **More than workers + 1 buffers** gained nothing.

**Searching 10 GB, internal SSD, after the load, no filters** (2 runs):

| Search | 4 workers, 5 buffers, 4 MB | 10 workers, 11 buffers, 1 MB |
|---|---|---|
| `#a1f` (19,659 hits) | 4.66 s, first hits 11 ms | 2.73 s, first hits 3 ms |
| `(?i)activity\|error` (26,107,494 hits) | 4.28 s, first hits 10 to 14 ms | 2.60 s, first hits 3 ms |

Matching costs 1.3 to 1.4 s of one thread per GB when every line is matched (measured on 512 MB held in memory), and almost nothing for the lines that are not shown, so a search that matches only the shown lines is never slower than one that matches everything. Search at 6 workers was not run with these settings. In the hot sweep, a search for the common pattern took 5.17 s with 4 workers, 4.33 with 6 and 3.29 with 10.

**A search that reads only the shown lines is slower than reading everything.** Reading 4 KB at the places of the shown lines, with the OS cache bypassed, took 2 to 10 times as long as the engine's sequential load when one read ran at a time (about 1.1 s per GB at 0.24% shown on the internal SSD, against 0.33 s per GB). With 8 reads at once it won only at 0.24% shown on the external drive (0.80 against 1.04 s per GB), and lost at 1% and over. Search therefore keeps reading whole blocks in order.

**Scrolling on the external drive.** The time from the end of a fling to the rows, with 60 or 100 rows to fetch, cold:

| Filters, rows | During the load: median / slowest | Over 300 ms | After the load: median / slowest |
|---|---|---|---|
| `sparse`, 60, 4 workers, 4 MB | 245 / 346 ms | 1 of 30 | 15 / 18 ms |
| `sparse`, 60, 10 workers, 1 MB | 233 / 359 ms | 1 of 30 | 15 / 19 ms |
| **`sparse`, 100, 10 workers, 1 MB** | **367 / 493 ms** | **21 of 26** | 20 / 23 ms |
| `mixed`, 60 or 100, 10 workers, 1 MB | 6 to 7 / 8 to 10 ms | none | 2 / 2 ms |

**Open: a screen of 100 rows with `sparse` filters during a load on the external drive takes over 300 ms to appear.** The settings do not change it, and 1 MB blocks barely helped, so waiting behind a block read is not the whole cause. Holding back the load's reads while rows are read might help, but is not tried. Whether it matters depends on how many rows the window shows, which is known in M3.

**Not known:**
- Windows, a hard disk and a network drive.
- Other machines. The cap of 6 is an estimate for faster disks, and is not measured there.
- How smooth the UI is during a load with 6 threads. To be checked in M3, with the parse and match threads at a lower priority from the operating system.
- Three of 12 external runs of the first benchmark (with different settings, including the old ones) took 1.3 to 1.7 s to show the first rows, over the target of 1 s. The cause is probably the drive waking after a pause, and is not confirmed. They are left out of the table above.

### 9.9 Memory of the window (task 3.1)

On the Apple M4, Retina display, a 1280 by 800 window (2560 by 1600 pixels), physical footprint.

- **With OpenGL and the font copied,** the debug gallery used 134 MB, 197 MB at its peak. About 96 MB was graphics memory, mostly buffers of the whole window, and 15 MB the Hangul font.
- **Compared in small release programs,** idle: OpenGL with the font copied 126 MB, SDL's renderer on Metal with the font mapped 74 MB. An empty window with nothing drawn took 17 MB.
- **After the change,** the debug gallery filling the screen (2940 by 1846 pixels) used 124 MB, 199 MB at its peak. 83 MB was four screen buffers of 20.7 MB each, and the program's own part about 40 MB.
- **At the starting size** (2560 by 1600 pixels) the debug gallery used 133 MB, 160 MB at its peak: about the same as with OpenGL (134 MB, 197 MB peak). The font is no longer copied, but graphics memory was higher than the small programs showed.
- Limiting Metal to two drawables instead of three was tried and removed: the gallery still held three buffers and used no less.
- The buffers grow with the window, so a large window needs more.
- **Accepted (2026-12-02):** roughly 130 MB as the cost of the window. Whether it stays there with real logs is checked in task 3.7.

## 10. Toolchain

- C++23, CMake with Ninja presets. Dependencies come through `FetchContent`, pinned by version and archive hash.
- `std::move_only_function` is missing from Apple Clang 17, Homebrew Clang 23 and Emscripten 6.0.6, so work is posted as `Task` objects.
- Checked by compiling on macOS with Apple Clang 17 and Emscripten 6.0.6: `std::print`, `std::expected`, ranges and `std::jthread` compile. `<stacktrace>` is missing from both; a library such as cpptrace can replace it if wanted. Windows has not been checked.
- Regex: RE2 2025-11-05 (BSD licence) with Abseil 20250814.2 (Apache 2.0), behind `TextMatcher`. Abseil is pinned to the long-term release of RE2's time: newer ones deprecate functions RE2 calls. Patterns are matched as UTF-8, and bytes that are not UTF-8 do not stop a match. Speed is in section 9.5. Neither has been built on Windows or for the web here.
- SIMD: plain C++ first. Per-CPU versions (NEON, SSE2, WASM SIMD128) are added only where a benchmark justifies them, behind the same interface, one source file per instruction set chosen by CMake. Each is tested against the plain version, also under AddressSanitizer. Plain-text search and line indexing are the candidates.
- UI: SDL3 3.4.22 (zlib licence) and Dear ImGui 1.93.1 (MIT), drawn with SDL's renderer. SDL is built as a static library without audio, camera, haptics and sensors. Dear ImGui has no build files, so `cmake/Dependencies.cmake` makes its library. Not built on Windows yet.
- Tests: Catch2 3.16.1. Benchmarks will run against generated 10 GB data.
- Sanitizers: the macOS ASan/UBSan and TSan builds use Homebrew LLVM, for SDL too. Its Objective-C needs `-fno-objc-msgsend-class-selector-stubs` to link with the Xcode linker. With Apple Clang 17 on macOS 26.5, a trivial program hangs under ASan and crashes under TSan.
- Style: STYLE.md, formatted by `.clang-format` (Google base). `.clang-tidy` checks part of the naming rules, and the rest is left to review.
- `int` appears only where the language or a library requires it.
- `main` is declared `int main(const int argc, const char* const argv[])`. The array form is for readability, so unlike other arguments `argv` itself is not `const`.
- Type aliases with `using` are allowed. `using namespace` and using-declarations are not.
- File offsets and line counts are `uint64_t`, because `size_t` is 32 bits on WASM.
