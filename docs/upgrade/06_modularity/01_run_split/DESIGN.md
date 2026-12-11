# Phase 6, step 1: split `Run` — design

**Status:** approved; implemented in sub-steps A to E (§5.1).

Step 1 of [../ARCHITECTURE.md §5](../ARCHITECTURE.md#5-order-of-work): rows 1
to 3 of its table. Only the engine's `src/` changes. The API, the wire, the
cache format and the UI stay as they are. The code below is pseudocode: it
fixes names and shapes, not every detail.

## 1. Summary

### 1.1 Why

| | As-is | To-be |
|---|---|---|
| `Run` | 51 fields, 859 lines: caches, reading, committing, rechecks, panels, captures | About 10 fields: it passes each result to the part it belongs to |
| Who changes the blocks | Any method of `Run` | `BlockList` only |
| A file's cache state | `state` (set once), `writes`, and a moved-from `writer` | One `std::variant`, changed only by `FileCache` |
| Cache or no cache | `m_usesCaches`, two paths in `start()` | A file starts as `Unchecked` or `Text`; one path |
| Stopping work | Pointers swapped to `NullExecutor` and `NullEventSink` | A gate that is closed |

### 1.2 Differences from ARCHITECTURE.md

| ARCHITECTURE.md says | This design | Reason |
|---|---|---|
| A cache store that keeps none, for "no cache" | A file with no store starts in `Text` | A null store would still post one check task per file, ask for each file's identity and publish `CacheChecking` |
| Five parts: pipeline, file caches, capture tail, recheck, panels | Two more: `BlockList` and `FileCaches` | The pipeline, the recheck and the panels all use the blocks, so they need an owner. The watcher and the folders belong to the set of files, not to one |
| `Building{Idle, Writing}` | A flat variant: `Idle` and `Writing` are two of its six states | One `std::visit` instead of two nested ones |
| `CaptureTail` is wired by `Run` | It is a member of `LoadPipeline` | Only reading asks it anything |

### 1.3 Philosophy

- A class has one reason to change.
- A state is a type.
- Every state change is a named method.
- Parts do not hold `Run`.
- Parts depend one way, without cycles.
- `Run` is the only owner of results.
- Events keep their order.
- Move code before changing it.

## 2. High-level design

### 2.1 The parts

An arrow means "calls".

```mermaid
flowchart TB
    Session --> Run
    Run --> FC["FileCaches<br/>one FileCache per file"]
    Run --> LP["LoadPipeline<br/>read, parse, write, in order"]
    Run --> BL["BlockList<br/>committed blocks"]
    Run --> RC["Recheck<br/>stale blocks"]
    Run --> PS["PanelSet<br/>rows, fetches"]

    LP --> FC
    RC --> BL
    RC --> PS
    PS --> BL
```

| Part | Reason to change | Takes these fields of `Run` |
|---|---|---|
| `FileCaches` | How a cache is checked, written, followed | `m_caches`, `m_fileCaches`, `m_watcher` |
| `LoadPipeline` | How a load reads and orders blocks | `m_reader`, `m_plans`, `m_waiting`, `m_planUpdates`, `m_freeBuffers`, `m_early`, the numbering, the capture's progress |
| `BlockList` | What a committed block records | `m_blocks`, `m_fileIndex`, `m_fileLines`, `m_lineCount`, `m_fileStarts`, `m_addedSize`, `m_lastIsTail` |
| `Recheck` | How stale blocks are evaluated again | `m_rereader`, `m_recheck*`, `m_failedFile` |
| `PanelSet` | What a panel shows and answers | `m_panels` |

### 2.2 A parsed block

```mermaid
sequenceDiagram
    participant W as Worker
    participant R as Run
    participant P as LoadPipeline
    participant B as BlockList
    participant C as Recheck
    participant S as PanelSet

    W-->>R: BlockParsed
    R->>P: parsed(result)
    loop while takeReady() gives a block
        R->>P: takeReady()
        Note over P: posts a WriteTask first, if its file's cache is Idle
        R->>B: commit(block)
        R->>S: blockAdded(change) or tailReplaced(change)
    end
    R->>C: next()
    R->>S: advance(outlook)
    R->>P: readNext()
```

### 2.3 A file's cache

```mermaid
stateDiagram-v2
    [*] --> Unchecked: there is a store
    [*] --> Text: no store
    [*] --> Idle: a new capture's cache
    Unchecked --> Sealed: whole cache found
    Unchecked --> Idle: none or part, lock taken
    Unchecked --> Following: another engine writes it
    Unchecked --> Text: cannot be kept
    Idle --> Writing: startWrite
    Writing --> Idle: written
    Writing --> Sealed: written and sealed
    Writing --> Text: write failed
    Idle --> Sealed: seal
    Idle --> Text: seal failed, or a block was not encoded
    Following --> Following: journal grew
    Following --> Sealed: writer sealed it
    Following --> Idle: writer gone, took over
    Following --> Text: could not take over
```

`CacheState` of the API stays: it is what the check found, and is published
once. The variant is what is true now, and never leaves the engine.

## 3. Low-level design

`std::variant` (C++17) is a tagged union: it holds exactly one of the listed
types, and `std::holds_alternative<T>` asks which.

```mermaid
classDiagram
    class Run {
        -RunContext m_context
        -GatedExecutor m_loadGate
        -GatedExecutor m_recheckGate
        -GatedExecutor m_rowGate
        +on(result)
        -addReady()
        -checkOrRead()
        -outlook() PanelOutlook
    }
    class RunContext {
        <<struct>>
        uint64_t number
        shared_ptr~Looper~ looper
        shared_ptr~LayerSet~ layers
        GatedEventSink events
    }
    class FileCaches {
        +nextUnchecked() optional~uint32_t~
        +checked(file, FileCheck) FilePlan
        +writerGone(file, lock)
        +seal(file, size)
        +at(file) FileCache
        +found() vector~CacheState~
        +folders() CacheFolders
    }
    class FileCache {
        -CacheStatus m_status
        +found(FileCheck)
        +isBuilding() bool
        +isIdle() bool
        +startWrite() CacheWriter
        +written(writer, sealed)
        +writeFailed()
        +seal(size, path)
        +giveUp()
        +grew(records, sealed)
        +takeOver(lock, folder, path)
    }
    class LoadPipeline {
        -optional~CaptureTail~ m_tail
        +readNext(owner)
        +unitRead(UnitRead)
        +parsed(BlockParsed)
        +written(BlockWritten)
        +takeReady(owner) optional~EarlyBlock~
        +grow(CaptureExtent)
        +isComplete() bool
        +isLoading(addedSize) bool
    }
    class CaptureTail {
        +grow(CaptureExtent)
        +step() CaptureStep
        +extend(UnitSource)
        +drained()
        +failed()
        +isCatchingUp(addedSize) bool
    }
    class BlockList {
        +commit(block, tail) BlockChange
        +replace(index, block) BlockChange
        +at(index) LayeredBlock
        +isCurrent(index, block) bool
        +lineCount() uint64_t
        +fileStart(file) uint64_t
    }
    class Recheck {
        +next(owner)
        +read(RecheckRead)
        +readFailed(RecheckReadFailed)
        +done(BlockRechecked)
        +fail(error)
        +restart()
        +rewindTo(index)
        +failed() bool
    }
    class PanelSet {
        +blockAdded(change)
        +tailReplaced(change)
        +blockRechecked(change)
        +restart(lowestChanged)
        +advance(owner, outlook)
        +fetch(owner, request, outlook)
        +copy(owner, request, outlook)
        +rowsRead(owner, result, outlook)
    }

    Run *-- RunContext
    Run *-- FileCaches
    Run *-- LoadPipeline
    Run *-- BlockList
    Run *-- Recheck
    Run *-- PanelSet
    FileCaches *-- FileCache
    LoadPipeline *-- CaptureTail
```

## 4. Pseudo code

### 4.1 The cache state

```cpp
struct CacheUnchecked {};  // CacheChecking is an event of the API
struct CacheSealed {};
struct CacheIdle { std::unique_ptr<CacheWriter> writer; };
struct CacheWriting {};  // a WriteTask has the writer
struct CacheFollowing {
  std::string identity;
  std::vector<BlockRecord> records;  // so far
};
struct CacheText {};

using CacheStatus = std::variant<CacheUnchecked, CacheSealed, CacheIdle,
                                 CacheWriting, CacheFollowing, CacheText>;

std::unique_ptr<CacheWriter> FileCache::startWrite() {
  auto writer = std::move(std::get<CacheIdle>(m_status).writer);
  m_status = CacheWriting{};
  return writer;
}

void FileCache::giveUp() {
  assert(!std::holds_alternative<CacheWriting>(m_status));
  if (std::holds_alternative<CacheIdle>(m_status)) {
    m_status = CacheText{};  // destroys the writer, which frees the lock
  }
}
```

### 4.2 One path to start

```cpp
// FileCaches: files start as CacheUnchecked if there is a store and the run is
// of files, else as CacheText.

void Run::checkOrRead() {
  if (const auto file = m_files.nextUnchecked()) {
    publish(CacheChecking{...});
    m_loadGate.post(CheckTask{...});
    return;
  }
  if (isRunOfFiles) {
    publish(CacheChecked{m_context.number, m_files.found()});
  }
  m_pipeline.readNext(shared_from_this());
}
```

`readNext` does nothing while `m_files.nextUnchecked()` gives a file.

### 4.3 Writing in order

```cpp
std::optional<EarlyBlock> LoadPipeline::takeReady(owner) {
  EarlyBlock* early = find(m_commitNumber);
  if (!early || early->writing) return nothing;

  FileCache& cache = m_files.at(early->fileIndex);
  if (early->encoded) {
    if (cache.isIdle()) {
      post(WriteTask{owner, cache.startWrite(), ...});
      early->writing = true;
      return nothing;
    }
    if (cache.isBuilding()) return nothing;  // writing a block before
    early->encoded.reset();                  // the cache was given up
  } else if (!early->block.packed && !early->tail) {
    cache.giveUp();  // a cache must have no gap
  }
  ++m_commitNumber;
  return extract(early);
}
```

### 4.4 `Run` wires

```cpp
void Run::on(BlockParsed i_result) {
  m_pipeline.parsed(std::move(i_result));
  addReady();
  m_recheck.next(shared_from_this());
  m_panels.advance(shared_from_this(), outlook());
  finishIfComplete();
  m_pipeline.readNext(shared_from_this());
}

void Run::addReady() {
  while (auto early = m_pipeline.takeReady(shared_from_this())) {
    const BlockChange change = m_blocks.commit(std::move(early->block),
                                               early->tail);
    if (change.before) {  // a capture's tail was replaced
      m_panels.tailReplaced(change);
      m_recheck.rewindTo(change.index);
      publishProgressIfLinesAdded(change, early->fileSize);
    } else {
      m_panels.blockAdded(change);
      publishProgress(early->fileSize);
    }
  }
}

// What a panel may still wait for.
PanelOutlook Run::outlook() const {
  return {.loading = !m_loadGate.stopped() &&
                     m_pipeline.isLoading(m_blocks.addedSize()),
          .rechecking = !m_recheckGate.stopped() && !m_recheck.failed()};
}
```

### 4.5 Gates

```cpp
class GatedExecutor final : public ports::Executor {
 public:
  void post(std::unique_ptr<ports::Task> i_task) override;  // drops if stopped
  void stop();
  bool stopped() const;
};
```

`detach()` stops the three executors and closes the event gate. `fail()` stops
the load's executor.

## 5. Files to change

All under `modules/logcat/engine/src/` unless said.

| File | Change |
|---|---|
| `GatedExecutor.h`, `GatedEventSink.h` | New |
| `NullExecutor.h`, `NullEventSink.h` | Deleted |
| `cache/FileCache.h/.cpp` | New: `CacheStatus`, `FileCache` |
| `cache/FileCaches.h/.cpp` | New: the files' caches, the folders, the watcher. `startCaptureCache` moves here |
| `BlockList.h/.cpp` | New: `commit`, `replaceLast`, `isCurrent`, the line counts |
| `PanelSet.h/.cpp` | New: `makePanel`, `advancePanels`, `fetchNext`, `readyLines`, `RowsRead` |
| `Recheck.h/.cpp` | New: `recheckNext`, `setUnread`, `failRechecks`, the three recheck results |
| `LoadPipeline.h/.cpp` | New: `readNext`, `commitReady`, `updatePlans`, `EarlyBlock` |
| `CaptureTail.h/.cpp` | New: `grow`, the asked and drained sizes |
| `RunContext.h` | New |
| `Run.h/.cpp` | Reduced to wiring |
| `../CMakeLists.txt` | The new sources |
| `tests/logcat/engine/` | `cache/FileCacheTest.cpp`, `BlockListTest.cpp`, `CaptureTailTest.cpp` |
| `tests/CMakeLists.txt` | The new tests |

`Session`, the tasks and `WorkerResult.h` do not change: results still come
back to `Run`. `BlockProcessor::excludeByLevels` stays where it is until
step 3.

### 5.1 Order

Each sub-step builds and passes every test before the next.

| | What |
|---|---|
| A | The gates |
| B | `FileCache`, `FileCaches` |
| C | `BlockList`, `PanelSet` |
| D | `Recheck` |
| E | `LoadPipeline`, `CaptureTail`; what is left of `Run` |

## 6. Verification

- The `Session*` tests and `SessionCacheTest` pass **without edits**: they check
  the events, so they show that behaviour is the same.
- New unit tests, with the fakes that exist (`MemoryCacheStore`,
  `ManualExecutor`):

  | Test | Checks |
  |---|---|
  | `FileCacheTest` | Each arrow of §2.3, and that the lock is free after leaving `Idle` |
  | `BlockListTest` | Line numbers across files; a replaced tail |
  | `CaptureTailTest` | Read, wait and done, as the capture grows and ends |

- `macos-debug`, `macos-release` and `web-release`, build and tests, at each
  sub-step. `macos-asan` and `macos-tsan` once, after E.

**One change in behaviour:** a cache given up because a block was not encoded
now frees its writer lock at once. Today the run holds it until it is replaced.
