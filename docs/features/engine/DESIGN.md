# Engine: design

This file describes how the engine works as a whole. It covers the public API, the session loop, runs, tasks and threads. The steps of one load are in [engine-loading](../engine-loading/DESIGN.md). The cache is in [engine-cache](../engine-cache/DESIGN.md). The layers and panels are in [engine-filters](../engine-filters/DESIGN.md). Search is in [engine-search](../engine-search/DESIGN.md).

## 1. Summary

The app sees only the `Engine` interface and the plain types of `logcat/api`. The engine has one session thread, and that thread owns all state. A shared pool of workers does the slow work. The session thread and the workers talk only through messages. A **panel** is the list of lines that pass one layer. The log is one panel, and the search results are another.

| Need | Design |
|---|---|
| The UI never waits | `post` only checks the request and queues it. Events wait in an outbox. The app drains the outbox. |
| The session handles requests during a load | The session is a message loop. A load is a chain of messages. A request can come in between two blocks. |
| Rows keep their numbers | The reader numbers each block when it reads the block. The session adds blocks in number order. So rows are only added at the end. |
| Fast loads | One read happens at a time, in file order. One worker parses each block. Several workers parse blocks at the same time. |
| A new load or filter replaces the old one at once | A replaced run is not stopped. It is detached. Its later events and tasks are dropped. |
| The engine can run anywhere | `Engine` is an interface. A bridge gives the app an engine in the same process. Or it gives the app an engine on another machine. |

### 1.1 Philosophy

- The app sees the `Engine` interface and the api types. It sees nothing else.
- Only `apps/` choose a bridge and create an engine.
- Requests, events and rows are plain values. Each one owns its data.
- Only the session thread changes the state of a run. So that state needs no locks.
- A task never waits for another task.
- A task returns what it borrowed in its result. What a run holds shows what is in progress. So no flags are needed.
- A class has one reason to change. A state is a type.
- No mutable static state.
- Tests use fakes, not mocks. Tests can run everything on one thread.

## 2. High-level design

This section shows the modules, the queues and the main flows of the engine.

### 2.1 Modules

```mermaid
flowchart LR
    APPS["apps/<br/>desktop, web, cli, bench, engine"]
    APP["iv_logcat_app"]
    API["iv_logcat_api"]
    LOCAL["iv_bridge_local"]
    RPC["iv_bridge_rpc"]
    ENG["iv_logcat_engine"]
    CORE["iv_logcat_core"]

    APPS --> APP --> API
    APPS --> LOCAL --> ENG --> API
    APPS --> RPC --> API
    API --> CORE
    ENG --> CORE
```

- `iv_logcat_app` does not link the engine. It sees only `Engine`.
- `LocalBridge::connect` gives an engine in the same process. That engine is a `ThreadedEngine`.
- `RpcBridge` is an `Engine`. It sends the requests to an engine on another machine. The [remote engine](../remote-engine/DESIGN.md) feature describes it.

### 2.2 The queues

The diagram shows how messages move between threads.

```mermaid
flowchart LR
    UI["UI thread"]
    IM["InputManager<br/>check"]
    LOOPER[["Looper"]]
    S["Session (a Handler)<br/>and the current Run"]
    WORK[["Pool queues<br/>high: row reads<br/>normal: checks, reads, writes<br/>low: parse, decode, recheck"]]
    W["Thread pool"]
    OUT[["EventOutbox"]]
    FEED["GrowthFeed,<br/>JournalWatcher"]

    UI -->|request| IM
    IM -->|post| LOOPER
    IM -.->|RequestError| UI
    LOOPER -->|one message| S
    S -->|task| WORK
    WORK --> W
    W -->|result| LOOPER
    FEED -->|live input| LOOPER
    S -->|event| OUT
    OUT -->|wake, drain| UI
```

The looper carries three kinds of message:

| Message | From |
|---|---|
| `Request` | the app, through `InputManager` |
| `WorkerResult` | a task on the pool. Each task posts exactly one result. This is also true when the task fails. |
| `LiveInput` | `GrowthFeed` (a followed file grew), and `JournalWatcher` (a cache that another engine writes grew, or its writer is gone) |

### 2.3 Start, use and stop an engine

This section shows the steps from start to stop of an engine.

```mermaid
sequenceDiagram
    participant Main as apps/ Main
    participant Bridge as LocalBridge
    participant Eng as ThreadedEngine
    participant In as InputManager
    participant LT as LooperThread
    participant Ses as Session
    participant App as the app's runtime

    Main->>Bridge: connect(ports, settings, wake)
    Bridge->>Eng: new ThreadedEngine
    Eng->>LT: start the thread
    Bridge-->>Main: unique_ptr<Engine>
    Main->>App: give it the Engine

    Note over App,Ses: A request
    App->>Eng: post(request)
    Eng->>In: post(request)
    In->>In: RequestCheck
    In->>LT: queue the message
    In-->>App: ok, or RequestError
    LT->>Ses: handle(message)

    Note over App,Ses: Events
    Ses->>Main: wake()
    App->>Eng: drain()
    Eng->>Ses: drain()
    Ses-->>App: vector<Event>

    Note over Main,Ses: Stop
    Main->>Eng: destroy
    Eng->>LT: quit the looper, join the thread
    Eng->>Ses: destroy
    Main->>Main: shut the pool down
```

### 2.4 A load, and a row fetch during the load

This section shows one load, and a row fetch that arrives during it.

```mermaid
sequenceDiagram
    actor UI
    participant L as Looper
    participant S as Session
    participant R as Run
    participant W as Thread pool

    UI->>L: OpenFiles
    L->>S: handle
    S->>R: detach the old run, create and start a new one
    R->>W: check the cache of each file, then read a unit

    loop until all is read and added
        W->>L: UnitRead
        L->>S: handle
        S->>R: on(UnitRead)
        R->>W: parse or decode this unit, with its number
        R->>W: read the next unit, if a buffer is free
        W->>L: BlockParsed
        L->>S: handle
        S->>R: on(BlockParsed)
        R->>R: add the blocks that are next in number order
        R-->>UI: PanelProgress, LoadProgress
    end

    Note over UI,W: a request can arrive between any two messages
    UI->>L: FetchRows
    L->>S: handle
    S->>R: fetch
    R->>W: row read, before all other work
    W->>L: RowsRead
    L->>S: handle
    S->>R: on(RowsRead)
    R-->>UI: RowsReady
```

Several units are in progress at the same time. The loop shows the path of one unit.

## 3. Low-level design

This section shows the classes, and the rules of each part.

### 3.1 The front door

The front door is the public part of the engine.

```mermaid
classDiagram
    class Engine {
        <<interface>>
        +post(Request) expected~void, RequestError~
        +drain() vector~Event~
    }
    class ThreadedEngine {
        -unique_ptr~Impl~ m_impl
    }
    class Impl {
        shared_ptr~Looper~ looper
        Session session
        InputManager input
        LooperThread thread
    }
    class LocalBridge {
        +connect(Ports, EngineSettings, wake)$ unique_ptr~Engine~
    }
    class RpcBridge
    class InputManager {
        +post(Request) expected~void, RequestError~
    }
    class Looper {
        +post(Message)
        +loop(Handler)
        +loopOnce(Handler) bool
        +quit()
    }
    class LooperThread {
        +start()
        +shutdown()
    }
    class Handler {
        <<interface>>
        +handle(Message)
    }
    class Session {
        +handle(Message)
        +drain() vector~Event~
    }
    class EventOutbox {
        +publish(Event)
        +drain() vector~Event~
    }

    Engine <|.. ThreadedEngine
    Engine <|.. RpcBridge
    ThreadedEngine *-- Impl
    LocalBridge ..> ThreadedEngine : creates
    Impl *-- InputManager
    Impl *-- Session
    Impl *-- LooperThread
    InputManager ..> Looper : posts to
    LooperThread --> Looper : runs
    Looper ..> Handler : calls
    Handler <|.. Session
    Session *-- EventOutbox
```

- The members of `ThreadedEngine::Impl` are in this order on purpose. They are built from top to bottom, and destroyed from bottom to top. `~Impl` stops the thread before the session is destroyed. See [ThreadedEngine.cpp](../../../modules/logcat/engine/src/ThreadedEngine.cpp).
- `Looper` knows nothing about `Session`. The handler is given to `loop`. So `InputManager` and `Session` can both hold the looper, and no construction is circular.
- `Session` creates no thread. `ThreadedEngine` runs the looper on a `LooperThread`. Tests call `loopOnce` instead. Tests also run the pool tasks one at a time, in the order they choose.
- `InputManager` checks a request with `RequestCheck`, from `logcat/api`. The check needs only `core`. So `RpcBridge` does the same check on the client before it sends the request.

The public headers of the engine are only three: [ThreadedEngine.h](../../../modules/logcat/engine/include/iv/logcat/engine/ThreadedEngine.h), [Ports.h](../../../modules/logcat/engine/include/iv/logcat/engine/Ports.h) and [EngineSettings.h](../../../modules/logcat/engine/include/iv/logcat/engine/EngineSettings.h). The requests, events and rows are in [logcat/api](../../../modules/logcat/api/include/iv/logcat/api/).

```cpp
class Engine {
 public:
  virtual std::expected<void, RequestError> post(Request i_request) = 0;
  virtual std::vector<Event> drain() = 0;  // any thread
};

struct Ports {
  ports::FileSystem& files;
  ports::Executor& executor;              // the pool, shared between engines
  ports::GrowingFiles* growing = nullptr; // files still written: followed
  ports::CacheStore* caches = nullptr;    // without it, every file is text
};

struct EngineSettings {
  size_t blockSize = size_t{1} << 20U;    // bytes read at a time
  uint32_t bufferCount = 7U;              // blocks in memory, per load
  bool useCache = true;
  std::chrono::milliseconds followPeriod{200};  // see engine-cache
};
```

| Rule | Detail |
|---|---|
| `post` does not wait | `post` checks the request and queues it. It does not wait. |
| `drain` | Any thread can call `drain`. It returns the waiting events, oldest first. |
| `wake` | The caller passes `wake` to `connect`. An engine thread calls `wake` when an event arrives in an empty outbox. `wake` must not throw. |
| Nothing points into the engine | A `Row` owns its text. Events are values. |
| Lifetime | The objects that `Ports` refers to must live longer than the engine and the tasks of its pool. Destroy the engine first. Then stop the pool. |

### 3.2 Inside a session

This section shows the parts of a session. A part is one class, or a small group of classes.

```mermaid
classDiagram
    class Session {
        -shared_ptr~const LayerSet~ m_layers
        -shared_ptr~Run~ m_run
        -unique_ptr~GrowthFeed~ m_feed
        +handle(Message)
        +drain()
    }
    class Run {
        -RunContext m_context
        -GatedExecutor m_loadWorkers
        -GatedExecutor m_recheckWorkers
        -GatedExecutor m_rowWorkers
        +start()
        +detach()
        +fail(Error)
        +setLayer(LayerSet)
        +fetch(FetchRows)
        +copy(FetchCopy)
        +grow(FileExtent)
        +on(result)
    }
    class RunContext {
        <<struct>>
        number
        looper
        layers
        GatedEventSink events
    }
    class FileCaches {
        one FileCache per file
    }
    class LoadPipeline {
        read, parse or decode, write, in order
    }
    class BlockList {
        the committed blocks
    }
    class Recheck {
        stale blocks
    }
    class PanelSet {
        rows and fetches of each panel
    }

    Session *-- Run : the current one
    Run *-- RunContext
    Run *-- FileCaches
    Run *-- LoadPipeline
    Run *-- BlockList
    Run *-- Recheck
    Run *-- PanelSet
    LoadPipeline --> FileCaches
    Recheck --> BlockList
    Recheck --> PanelSet
    PanelSet --> BlockList
```

| Part | Reason to change |
|---|---|
| `Session` | Which run is current, which file is followed, and the layers kept across runs |
| `Run` | Passes each message to the part it is for, and from one part to the next |
| `FileCaches` | How a file's cache is checked, written and followed. See [engine-cache](../engine-cache/DESIGN.md). |
| `LoadPipeline` | How a load reads, parses and orders its blocks. See [engine-loading](../engine-loading/DESIGN.md). |
| `BlockList` | What a committed block records |
| `Recheck` | How stale blocks are checked again for newer layers. See [engine-filters](../engine-filters/DESIGN.md). |
| `PanelSet` | What each panel shows, and how it answers fetches |

The parts do not hold `Run`. They depend on each other in one direction only. `Run` is the only owner of results. See [Run.h](../../../modules/logcat/engine/src/Run.h).

## 4. Rules

This section lists the rules for runs, failures, row fetches and events.

### 4.1 Runs

- `Session` keeps one current `Run`. It is never null. "Nothing open" is a run with no files. So a fetch needs no special case.
- Each `OpenFiles` and each `CloseSession` makes a new run. The new run has the next run number. The new run publishes a row count of 0 at once, so the app learns the run number.
- A `SetLayer` does not make a new run. The run takes the new layers. The panels that show a changed layer start again with a new view. See [engine-filters](../engine-filters/DESIGN.md).
- `Session` keeps the layers across runs. A new run takes them, except the search layer. An open empties the search layer.
- A file that is opened alone, and that `GrowingFiles` knows, is followed. `GrowthFeed` posts its growth to the looper as `FileGrew`. The run keeps reading. Each follow has a number. Growth from an older follow is dropped.

### 4.2 Detaching, failing and gates

- **A replaced run is detached. It is not stopped.** `detach()` stops its three `GatedExecutor`s and closes its `GatedEventSink`. After that, its tasks are destroyed without running. Its events are dropped.
- The run handles late results with the same code as before. No code asks "was this cancelled?". The chain of reads ends on its own. The next task is never run.
- The work that is already queued or running finishes. That work is wasted. At most one block for each read buffer is wasted.
- Loading, rechecks and row reads each have their own gate. So a failed load still serves rows, and still rechecks blocks.
- An exception in a load task ends the whole load with `LoadFailed`. In practice, this exception means out of memory. A missing block would make every later line number wrong. The rows loaded so far stay, and the app can still fetch them. The `EngineError` of a failed load names no file. The load never reports `LoadFinished`.
- A panel that starts again is not stopped. Its row reads finish. Their results are dropped, because each result carries the view it was asked in.

### 4.3 Fetching rows

- **One row read at a time, for each panel.** So answers come in the order that they were asked.
- The `RowReader` goes to a row task. The task returns the `RowReader` with its result. A newer `FetchRows` replaces a waiting `FetchRows`. It never replaces a `FetchRows` that is being read.
- A `FetchCopy` replaces a waiting `FetchCopy`. A `FetchCopy` is read before the waiting `FetchRows`. A `FetchCopy` never waits. Rows that are not there are left out.
- The session thread finds where each row is. The task only reads. So the task needs no copy of the row map.
- Row tasks have high priority. So they run before all load work.

| Request | Answer |
|---|---|
| A row number in range | rows from that number |
| A row number past the end | the last page |
| Nothing open | no rows |
| A hidden line | rows from the next visible line |
| A line that has no visible line at or after it yet | waits until there is one |
| A line that never appears | the last page, once loading ends |
| A file that can no longer be read | `EngineError`, and the rows before the failure |

`RowView` decides what to read. `PanelSet` makes the read happen. So `RowView` can be tested alone. See [RowView.h](../../../modules/logcat/engine/src/RowView.h).

### 4.4 Events

- `EventOutbox` keeps each event until the app drains the events. For `LoadProgress`, and for `PanelProgress` of each panel, it keeps only the newest event. It keeps every other event.
- It calls `wake` when an event arrives in an empty outbox.

## 5. Threads

This section lists the threads, and the rules for tasks and shutdown.

| Thread | Count | Does |
|---|---|---|
| UI | 1, the app's own | posts requests and drains events |
| Session (`LooperThread`) | 1 for each engine | handles messages, one at a time. The only thread that touches `Session` and `Run`. |
| Pool | set by the app, shared between engines | cache checks, reads, parsing and decoding, cache writes, rechecks, row reads |
| `JournalWatcher` | 1 for each run that follows a cache that another engine writes | reads the new records of the journal. See [engine-cache](../engine-cache/DESIGN.md). |

- The apps make a pool with one thread for each core. The pool has from 2 to 6 threads. The apps set `bufferCount` to the number of workers plus 1.
- Tasks have three priorities:
  - High: row reads.
  - Normal: cache checks, reads, cache writes and recheck reads.
  - Low: parsing, decoding and rechecks.
- Tasks never wait for each other. So the pool cannot deadlock.
- Only three objects use locks: the queue of the looper, the queues of the pool, and the event outbox.
- Each task holds a `std::shared_ptr` to its looper. The pool is shared. So when an engine closes, its tasks can still run. The looper lives until the last task is gone. It drops what the tasks post after the looper quits.
- A read that is in progress cannot be interrupted. The UI thread never waits for one.
- Shutdown runs in this order. First, the engine quits the looper and joins the session thread. Then the app stops the pool.

## 6. Why one reader and one block for each worker

This section gives the measurements behind the read design. The results were measured on an Apple M4. The data came from the SSD, and the reads did not use the file cache. The logs were synthetic. A test program did its own reading. Each value is the best of 3 runs.

| Design | 16 files of 128 MB | One 2 GB file |
|---|---|---|
| 4 workers, one file each | 2.9 GB/s | 0.9 GB/s |
| 1 reader, then 4 workers parse one block in turn | 1.8 GB/s | 1.8 GB/s |
| 1 reader ahead, 4 workers parse parts of one block | 3.1 GB/s | 3.1 GB/s |
| **1 reader, one block for each worker, 3 workers** | **3.1 GB/s** | **3.1 GB/s** |

The chosen design is as fast as the best one. It is also simpler. One worker owns one block from start to end.
