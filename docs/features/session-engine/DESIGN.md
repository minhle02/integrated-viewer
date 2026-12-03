# Session engine: design

How `Session` loads files while still taking requests (ROADMAP task 1.5). This file has the detail of threading, loading and fetching. The wider design is in [../../DESIGN.md](../../DESIGN.md).

**State:** built: loading and fetching rows (task 1.5), and `SetFilters` (task 2.3).

## 1. The idea

- **`Session` is a message loop**, like Android's Handler and Looper. Loading is a chain of messages, so requests are handled between blocks.
- **One read at a time, in file order.** Each block is numbered.
- **Each block is parsed by one worker**, several blocks at once.
- **Blocks are added in number order**, so rows are only ever appended.

| Android | Here |
|---|---|
| `Looper` and its `MessageQueue` | `Looper` |
| `Handler` | the `Handler` interface, implemented by `Session` |
| `HandlerThread` | `LooperThread` |

### 1.1 Looper and Handler

```cpp
using Message = std::variant<Request, WorkerResult>;

class Handler {
 public:
  virtual ~Handler() = default;
  virtual void handle(Message i_message) noexcept = 0;
};

class Looper {
 public:
  void post(Message i_message);       // any thread
  void loop(Handler& i_handler);      // returns after quit()
  bool loopOnce(Handler& i_handler);  // false if nothing was waiting
  void quit();                        // any thread, drops waiting messages
};

class Session final : public Handler {
 public:
  Session(const Ports i_ports, std::shared_ptr<Looper> i_looper,
          const SessionSettings& i_settings, std::function<void()> i_wake);
  void handle(Message i_message) noexcept override;
  std::vector<Event> drain();  // called by the UI thread
};

struct SessionSettings {  // tests use small blocks
  size_t blockSize = size_t{4} << 20U;
  uint32_t bufferCount = 5U;
};

class LooperThread {
 public:
  LooperThread(Looper& i_looper, Handler& i_handler);
  void start();     // runs the loop on its own thread
  void shutdown();  // quits the looper and joins the thread
};
```

- `Looper` knows nothing about `Session`: the handler is passed to `loop`. `InputManager` and `Session` can then both be given the looper, with no circular construction.
- `Session::handle` passes each message type to its own private function with `std::visit`.
- `Session` creates no thread. The app decides who runs the looper: a `LooperThread`, or, where there are no threads, a call to `loopOnce` from the app's own loop.
- `Message` holds only requests until `Session` adds the worker results.

## 2. Parts

| Part | Responsible for | Runs on |
|---|---|---|
| `InputManager` | rejecting invalid requests, posting valid ones to the looper | the UI thread |
| `Looper` | one first-in, first-out queue of requests and worker results, and the loop that empties it | posted to from any thread, loops on the session thread |
| `Handler` | the interface the looper calls, once per message | |
| `LooperThread` | running the loop on a thread of its own | the session thread |
| `Session` | implementing `Handler`, replacing the current run | session thread |
| `Run` | one load: block numbers, buffers, early results, filter set, its `RowView`, its search and outputs | session thread |
| `Search` | one search of a run: the same steps as a load over the blocks there were, with a `RowView` of the results (DESIGN.md 4.5) | session thread |
| `SearchReader` | reading blocks again for a search | one read task at a time |
| `RowView` | a list of rows: its `RowMap`, the waiting fetch, and which rows to read next. Posts nothing | session thread |
| `RowReader` | reading the rows chosen for one fetch, and finding the filters that match them | one row task at a time |
| `FileSetReader` | reading the files one after another, with a `BlockReader` for the current one | one read task at a time |
| Thread pool | row reads, block reads, parsing and matching. Created by the app, borrowed through `Ports` | pool threads |
| `EventSink`, `EventOutbox` | what the UI collects. The outbox keeps the newest progress and wakes the UI | shared, locked |
| `NullEventSink`, `NullExecutor` | what a detached run is switched to | |

### 2.1 Threads

| Thread | Count | Does |
|---|---|---|
| UI | 1, the app's own | draws, handles input, collects events |
| Session | 1 per engine | handles messages, one at a time |
| Pool | 4 by default, shared between engines | one reading, the others parsing; row reads when asked |

The pool size is a setting. In the test in section 6, 3 parsing threads were enough to keep up with the SSD. **Tasks in the pool never wait for other tasks**, so the pool cannot deadlock.

## 3. Flow diagrams

### 3.1 The queues

```mermaid
flowchart LR
    UI["UI thread"]
    IM["InputManager<br/>validate"]
    LOOPER[["Looper"]]
    S["Session (a Handler)<br/>and current Run"]
    WORK[["Work queue<br/>1. row reads<br/>2. block reads<br/>3. parsing"]]
    W["Thread pool"]
    OUT[["Event outbox"]]

    UI -->|request| IM
    IM -->|post| LOOPER
    IM -.->|error| UI
    LOOPER -->|handle, one message| S
    S -->|task| WORK
    WORK --> W
    W -->|post result| LOOPER
    S -->|event| OUT
    OUT -->|wake, drain| UI
```

### 3.2 A block's journey

Every step between the boxes goes through the looper and `Session`.

```mermaid
flowchart LR
    FREE[["Free buffers"]]
    READ["Read task<br/>one at a time"]
    PARSE["Parse tasks<br/>one block each<br/>several at once"]
    HOLD["Early results<br/>wait their turn"]
    MAP["RowMap<br/>in number order"]

    FREE -->|buffer| READ
    READ -->|"block, numbered by Session"| PARSE
    PARSE -->|result| HOLD
    HOLD -->|next number| MAP
    PARSE -->|buffer back| FREE
```

### 3.3 The session loop

```mermaid
flowchart TD
    TAKE["Looper takes the next message<br/>(sleeps while its queue is empty)<br/>and calls Session handle"]
    KIND{"Message type"}
    NEW["Detach the current run<br/>Create and start a new one"]
    CLOSE["Detach the current run<br/>Switch to an empty run"]
    FETCH["Current run:<br/>keep it as the waiting fetch<br/>start it if no rows are being read"]
    OWNER["Give it to the run it carries"]
    RESULT{"Result type"}
    LOADED["Number the block<br/>Queue its parsing<br/>Queue the next read"]
    PARSED["Take back the buffer<br/>Add blocks to RowMap in order<br/>Publish the row count<br/>Queue the next read"]
    FAILED["Publish EngineError<br/>Queue the next read"]
    DONE["Nothing left to read"]
    ROWS["Publish RowsReady"]
    STOP(["loop returns"])

    TAKE --> KIND
    KIND -->|"OpenFiles, SetFilters"| NEW
    KIND -->|CloseSession| CLOSE
    KIND -->|FetchRows| FETCH
    KIND -->|worker result| OWNER
    TAKE -->|quit| STOP
    OWNER --> RESULT
    RESULT -->|BlockLoaded| LOADED
    RESULT -->|BlockParsed| PARSED
    RESULT -->|ReadFailed| FAILED
    RESULT -->|ReadDone| DONE
    RESULT -->|RowsRead| ROWS
    NEW --> TAKE
    CLOSE --> TAKE
    FETCH --> TAKE
    LOADED --> TAKE
    PARSED --> TAKE
    FAILED --> TAKE
    DONE --> TAKE
    ROWS --> TAKE
```

Choosing by type is `std::visit` over `std::variant`.

### 3.4 States of a load

A `Run` has no state variable. Its state follows from which members hold something.

```mermaid
stateDiagram-v2
    state "Reading" as Reading
    state "Waiting for a buffer" as NoBuffer
    state "All read, still parsing" as AllRead
    state "Finished" as Finished
    state "Failed" as Failed

    [*] --> Reading: start
    [*] --> Finished: no files, nothing published

    Reading --> Reading: BlockLoaded, a buffer is free
    Reading --> Reading: ReadFailed, go on with the next file
    Reading --> Reading: BlockParsed, buffer back
    Reading --> NoBuffer: BlockLoaded, no buffer free
    NoBuffer --> Reading: BlockParsed, buffer back

    Reading --> AllRead: ReadDone, blocks still to add
    Reading --> Finished: ReadDone, all blocks added
    AllRead --> AllRead: BlockParsed, blocks still to add
    AllRead --> Finished: BlockParsed, the last one added

    Reading --> Failed: a task throws
    NoBuffer --> Failed: a task throws
    AllRead --> Failed: a task throws

    Finished --> [*]
    Failed --> [*]
```

| State | In the members |
|---|---|
| Reading | `m_reader` is null (a task has it), `m_blockCount` is empty |
| Waiting for a buffer | `m_reader` is held, `m_freeBuffers` is empty |
| All read, still parsing | `m_blockCount` is set and above `m_commitNumber` |
| Finished | `m_blockCount` equals `m_commitNumber`. Entering it publishes `LoadFinished` |
| Failed | `m_loadWorkers` is the null executor. Blocks already on their way may still be added |

- Transitions happen in `readNext`, which every handler that returns the reader or a buffer calls, and in `finishIfComplete`.
- "Waiting for a buffer" means parsing is behind reading.
- Detaching is not drawn: a replaced run is dropped whatever its state (section 5.2).

### 3.5 States of row fetching

This runs beside the load, and does not stop when the load finishes or fails.

```mermaid
stateDiagram-v2
    state "Idle" as Idle
    state "Waiting for a line" as Waiting
    state "Reading" as Reading
    state "Reading, one queued" as Queued

    [*] --> Idle

    Idle --> Reading: fetch, rows known
    Idle --> Waiting: fetch, line not loaded

    Waiting --> Waiting: newer fetch, line not loaded
    Waiting --> Reading: newer fetch, rows known
    Waiting --> Reading: its line is loaded, or loading ends

    Reading --> Queued: fetch
    Queued --> Queued: newer fetch replaces it

    Reading --> Idle: RowsRead
    Queued --> Reading: RowsRead, queued rows known
    Queued --> Waiting: RowsRead, queued line not loaded
```

| State | `RowView::m_reader` | `RowView::m_fetch` |
|---|---|---|
| Idle | held | empty |
| Waiting for a line | held | a request |
| Reading | null | empty |
| Reading, one queued | null | a request |

Every transition into "Reading" goes through `fetchNext`. **Anything that could let a waiting request start must call it:** `fetch`, `on(RowsRead)`, `on(BlockParsed)`, `on(ReadDone)` and `fail`. Nothing enforces this, so keep it in mind when adding a handler.

"Rows known" means the request is for a row number, or for a line that has a visible line at or after it, or no more blocks are coming (section 5.3).

## 4. Sequence diagrams

Events pass through the outbox. The diagrams draw them going straight to the UI.

### 4.1 Load, and fetch rows during the load

```mermaid
sequenceDiagram
    actor UI
    participant IM as InputManager
    participant L as Looper
    participant S as Session
    participant R as Run
    participant W as Thread pool

    UI->>IM: OpenFiles
    IM->>L: post
    L->>S: handle
    S->>R: create and start
    R->>W: read a block

    loop until everything is read and added
        W->>L: post BlockLoaded (run)
        L->>S: handle
        S->>R: on result
        R->>W: parse this block, with its number
        R->>W: read the next block, if a buffer is free
        W->>L: post BlockParsed (run)
        L->>S: handle
        S->>R: on result
        R->>R: add to RowMap in number order
        R-->>UI: RowCountChanged, LoadProgress
    end

    Note over UI,W: a request can arrive between any two messages
    UI->>IM: FetchRows
    IM->>L: post
    L->>S: handle
    S->>R: fetch
    R->>R: keep as the waiting fetch, find its rows
    R->>W: row read, ahead of everything else
    W->>W: read and parse
    W->>L: post RowsRead (run)
    L->>S: handle
    S->>R: on result
    R-->>UI: RowsReady
```

Several blocks are in flight at once. The loop shows the path of one.

### 4.2 A new filter during a load

```mermaid
sequenceDiagram
    actor UI
    participant IM as InputManager
    participant L as Looper
    participant S as Session
    participant A as Run A (old)
    participant B as Run B (new)
    participant W as Thread pool

    Note over A,W: run A is loading
    UI->>IM: SetFilters
    alt invalid, such as a bad regex
        IM-->>UI: error, run A carries on
    else valid
        IM->>L: post
        L->>S: handle
        S->>A: detach
        Note over A: its events and tasks now go nowhere
        S->>B: create with the new compiled filter, start
        B->>W: read the first block

        W->>L: post BlockParsed (run A), was already in progress
        L->>S: handle
        S->>A: on result
        A->>A: add to its own RowMap, nothing leaves
        Note over A: freed along with its last message

        W->>L: post BlockLoaded (run B)
        L->>S: handle
        S->>B: on result
        B->>W: parse, and read the next block
    end
```

## 5. Rules

### 5.1 Loading

Work is posted to the pool as a `Task` (`ports/Executor.h`), and each task states its own priority: row reads high, block reads normal, parsing low.

```cpp
void Run::readNext() {
  if (!m_reader || m_freeBuffers.empty()) {
    return;  // a read is under way or all is read, or no buffer is free
  }
  m_workers->post(std::make_unique<ReadTask>(..., std::move(m_reader), takeBuffer()));
}

void Run::on(BlockLoaded i_result) {
  m_reader = std::move(i_result.reader);
  m_workers->post(std::make_unique<ParseTask>(..., m_nextNumber++, std::move(i_result)));
  readNext();
}

void Run::on(BlockParsed i_result) {
  m_freeBuffers.push_back(std::move(i_result.buffer));  // results hold no text
  m_early.emplace(i_result.number, EarlyBlock{std::move(i_result.block), ...});
  while (m_early.contains(m_commitNumber)) {
    commit(std::move(m_early.extract(m_commitNumber).mapped()));
    ++m_commitNumber;
  }
  finishIfComplete();
  readNext();
}
```

- **Ownership shows what is under way.** The reader is handed to a read task and comes back with its result, so two reads cannot run at once. A buffer is handed on the same way. No flag records either.
- **Numbers are given when a block arrives**, not when its read is queued, so a read that yields no block leaves no gap. Reads run one at a time, so blocks arrive in file order.
- **Numbers run across all files**, and start at 0 in each run.
- **`commit` sets the first line number** of the block, which is unknown until the blocks before it are counted. It restarts at 0 for each file.
- **Memory is bounded** by the number of read buffers: workers plus 1, of 1 MB each (7 buffers with the 6 workers of the apps). A very long line makes a buffer grow.
- The load is complete when there is nothing left to read and every numbered block is added. `ReadDone` sets a `std::optional<uint64_t>` to the number of blocks, and the load is complete when the number added equals it.
- A file that cannot be opened or read reports `EngineError`, and reading goes on with the next one. Blocks already added stay.
- An exception in a task, in practice out of memory, ends the whole load (`LoadFailed`). Leaving one block out would make every later line number wrong.
- A new run publishes a row count of 0 at once, so the UI learns its number.
- A finished load frees its read buffers.
- A failed load drops its further tasks but keeps publishing, and the rows loaded so far stay. When a task failed, it never reports `LoadFinished`. Its `EngineError` names no file.
- The tasks (`ReadTask`, `ParseTask`) run on worker threads and never call into their `Run`: they only carry it back with their result.
- Every task posts exactly one result, also when it fails. A lost result would hold back all the blocks after it.
- Files load strictly in order. A file cannot be loaded first because the user is looking for it.

### 5.2 Cancelling

Detaching a run swaps its two outputs for ones that do nothing (the Null Object pattern):

```cpp
void Run::detach() {
  m_events = &m_nullEvents;    // accepts events and drops them
  m_workers = &m_nullWorkers;  // accepts tasks and drops them
}
```

- The run handles late results with the same code as before. Nothing asks "was this cancelled?".
- Its chain of reads ends by itself, because the next task goes nowhere.
- Work already queued or running finishes and is wasted: at most one block per buffer.
- Each run has its own filter set and its own buffers, so old and new filters never mix.
- **A compiled filter is for one thread at a time,** so it travels with a read buffer (`ReadBuffer`): read task, parse task, and back to the run. The parse task that first gets a buffer compiles into it, on the pool, and later blocks reuse it. Nothing is locked. A finished load frees the filters with the buffers.
- "Nothing open" is an empty run with no files, so a fetch needs no special case.

### 5.3 Fetching rows

**One row read at a time**, so answers come in the order asked. Reading several at once would let an older answer arrive after a newer one.

```cpp
std::optional<RowJob> RowView::next(const RowGrowth i_growth) {
  if (!m_reader || !m_fetch) {
    return std::nullopt;  // rows are being read, or none are asked for
  }
  std::optional<RowSelection> selection = select(*m_fetch, i_growth);
  if (!selection) {
    return std::nullopt;  // the line asked for is still to be added
  }
  m_fetch.reset();
  return RowJob{std::move(m_reader), std::move(*selection)};
}

void Run::fetchNext() {
  std::optional<RowJob> job =
      m_view.next(isLoading() ? ROW_GROWTH_OPEN : ROW_GROWTH_DONE);
  if (job) {
    m_rowWorkers->post(std::make_unique<RowTask>(..., std::move(job->reader), ...));
  }
}
```

- `RowView` posts nothing. It says what to read, and `Run` has it done, so the view can be tested alone. Whether more rows may come is passed in, so it keeps no state about the load.

- The `RowReader` is handed to a row task and comes back with its result, as the `FileSetReader` is for blocks.
- A newer request replaces the waiting one. It never replaces one being read.
- The session thread finds where each row is (`RowSelection`). The task only reads, so it needs no copy of the `RowMap`.
- Rows are only appended, so a row number means the same line for the whole run.
- The row number across all files is filled in from the number of lines before each file. A file that could not be read counts for the lines that were read.
- Load tasks and row tasks are switched off separately: a failed load still serves rows.
- Search results are fetched by the same rules, through `FetchResults` and `ResultsReady`.
- Every worker result names its owner, a `Run` or a `Search`, and `Session` hands it back to it.

| Request | Answer |
|---|---|
| Row number within range | rows from there |
| Row number past the end | the last page |
| Nothing loaded or open | no rows |
| Hidden line | from the next visible line |
| Line with no visible line at or after it yet | waits until there is one |
| Line that never appears | the last page, once loading ends |
| A file that can no longer be read | `EngineError`, and the rows before the failure |
| More than 10,000 rows, or none | rejected by `InputManager` |
| `FetchCopy` | the rows of its stretches, in order, read before a waiting fetch. It never waits: rows not there are left out |

### 5.4 Threads and shutdown

- Only the session thread touches `Session` and `Run`, so they need no locks.
- The looper's queue, the work queue and the event outbox are the only locked objects.
- `InputManager` does not throttle. Waiting requests rarely build up, because the looper empties its queue almost at once.
- A progress event replaces one of the same kind that the UI has not collected yet.
- Shutdown, in order: `LooperThread::shutdown()` quits the looper and joins the session thread, then the app shuts the pool down. A result posted after the quit is never handled.
- **Each task holds a `std::shared_ptr<Looper>`.** The pool is shared, so closing one engine leaves its tasks running. The looper lasts until the last of them is gone, and drops what they post after the quit.
- Tests call `loopOnce` and run pool tasks one step at a time, with no threads, in any order they choose.

## 6. Why this design

Measured on the Apple M4 from the SSD, bypassing the file cache, with synthetic logs and a throwaway program that did its own reading. Best of 3.

| Design | 16 files of 128 MB | One 2 GB file |
|---|---|---|
| 4 workers, one file each | 2.9 GB/s | 0.9 GB/s |
| 1 reader, then 4 parse one block, taking turns | 1.8 GB/s | 1.8 GB/s |
| 1 reader ahead, 4 parse parts of one block | 3.1 GB/s | 3.1 GB/s |
| **1 reader, one block per worker, 3 workers** | **3.1 GB/s** | **3.1 GB/s** |

## 7. Measured in task 1.6, and what is left

With the real classes, 10.74 GB loads from the SSD in 3.6 s with 4 workers. The figures, and a comparison of worker counts, buffer counts and block sizes, are in [../../DESIGN.md](../../DESIGN.md), section 9.4.

Left for filters (M2):

- Choosing the pool size, number of buffers and block size again, since filters add work. Done in task 2.6: 6 workers at most, workers + 1 buffers, 1 MB blocks (DESIGN.md, 9.8).
- Fetching a screen of rows that are far apart. Estimated up to about 9 ms from the SSD for 60 rows, not measured. Reading them on several workers would help.

## 8. Without threads, and the web

`Session` creates no thread, and no task waits for another, so the engine also runs without threads. The app then calls `loopOnce` and runs one waiting task, a few times per frame, as the tests do.

- A task is then the longest the app waits: about 1 ms for a 1 MB block natively, worked out from 1.0 GB/s (4 ms for the 4 MB blocks used before task 2.6). WASM is likely slower, and unmeasured.
- Loading gets only part of each frame, so it takes longer.

**Known risk: reading files in a browser.** `ByteSource::read` returns the bytes at once, but a browser's main thread can only read a user's file asynchronously. Loading everything into memory first is not possible for 10 GB. Either:

| Option | What changes | Cost |
|---|---|---|
| Asynchronous reads | the result is posted when the data arrives, which fits the message loop | `ByteSource` changes, for blocks and rows |
| The engine in one Web Worker, where reading at once is allowed | `ByteSource` stays | without shared memory, requests and events are copied between the UI and the worker |

With pthreads neither is needed, but the page must be served with cross-origin isolation headers. To decide in M6.
