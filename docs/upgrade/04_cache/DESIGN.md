# Phase 4: the compressed cache — design

**Status:** approved; implemented in steps A to E.

Step 4 of [../INTENT.md §9](../INTENT.md#9-order-of-work): the cache of [../INTENT.md §6](../INTENT.md#6-the-cache), and the search and copy text of [§5.4](../INTENT.md#54-search-and-copy-text). The block format is the one the prototype measured ([../../../bench/proto/CacheProto.cpp](../../../bench/proto/CacheProto.cpp), [§8](../INTENT.md#8-performance)). The code below is pseudocode: it fixes names and shapes, not every detail.

The UI changes in one way: a dialog while the cache is checked. See [ui-mockup/index.html](ui-mockup/index.html).

## 1. Summary

### 1.1 Why

| | As-is | To-be |
|---|---|---|
| Where blocks come from | Text only: every load and every recheck reads the source files | The cache when there is a valid one, text otherwise; the text pipeline stays, for when the cache is off or cannot be kept |
| Re-filtering 20 GB | Reads 20 GB again | Reads about 1 GB of cache; filters on level, PID, TID and tag read only about a quarter of that |
| Opening a file a second time | Reads and parses it all again | Reads its journal, then decodes its blocks |
| First open | Rows appear as blocks are parsed | Rows appear as blocks are parsed, encoded and written: up to the newest cached block |
| A stream | Only its temporary text file | The text file, and its cache beside it; the open tail from the text |
| Two windows on one file | Each reads the text | One builds the cache, holding `writer.lock`; the other follows it |
| Search | Matches the line as written in the file | Matches the row as shown: fields joined by one space (§5.4) |
| Copy | The line as written | A logcat line rebuilt in `threadtime` layout (§5.4) |
| Opening files | No dialog | A dialog while the cache is checked, if that takes over 300 ms |

### 1.2 Philosophy

- The cache is an optimisation: with it off, every feature works from text.
- A block is complete on its own: metadata, filter columns and messages.
- One thread works on a block at a time: it reads, decodes, evaluates or encodes it whole.
- The pack and the journal are only ever appended to.
- The journal is read once at open; after that, only what is appended.
- A journal record is trusted only if its checksum is right.
- Rows are shown up to the newest block in the cache, never past it.
- Only the holder of `writer.lock` writes to a cache.
- Locks are the operating system's, so they end with their holder.
- A sealed cache never changes, and is read without a lock.
- A cache that cannot be kept is no error: the file is read as text.
- Search and copy build their text from the fields, the same way for both pipelines.
- The search row and the copy line are built in `core`, once.

## 2. High-level design

### 2.1 Opening files

```mermaid
sequenceDiagram
    participant App
    participant Ses as Session and Run
    participant Chk as CheckTask
    participant Store as CacheStore (port)
    participant Src as Files

    App->>Ses: OpenFiles(paths)
    App->>App: files phase Checking, dialog after 300 ms
    Ses->>Chk: check every file
    Chk->>Src: info (size, modified), first and last 1,000 bytes
    Chk->>Store: open folder name/identity, try writer.lock, read journal
    Chk-->>Ses: a plan per file: Sealed, Resume(n), Build, Follow or Text
    Ses-->>App: CacheChecked(run, per file)
    App->>App: files phase Loading, dialog closes
    Note over Ses: then the load of section 2.2
```

| Plan | When | Blocks come from |
|---|---|---|
| `Sealed` | The journal is sealed and the identity matches | The pack, all of them |
| `Resume(n)` | Unsealed, its writer gone, so `writer.lock` was taken | The pack for the first `n` good blocks, then text from where they end, encoded and written |
| `Build` | No cache, or one of another identity; `writer.lock` taken | Text, encoded and written |
| `Follow` | Another engine holds `writer.lock` | The pack, as the other engine's journal records appear |
| `Text` | The cache is off, or the folder cannot be written | Text, as today |

The check reads only the journal: about 100 small records for a file of 100 MB.

### 2.2 Loading a file through the cache

```mermaid
flowchart LR
    Src["UnitSource<br/>(one reader)"] -->|packed unit| D["DecodeTask<br/>(worker)"]
    Src -->|text unit| P["BuildTask<br/>(worker)<br/>parse, index, encode"]
    D --> E["evaluate layers"]
    P --> E
    E --> C{"from text and<br/>cache on?"}
    C -->|no| R["Run::commit<br/>in block order"]
    C -->|yes| W["WriteTask<br/>(one writer, in order)<br/>pack, then journal"]
    W --> R
    R --> PN["panels"]
```

- `UnitSource` replaces `BlockSource` as what a load reads. A **unit** is either the bytes of a packed block with its journal record, or the bytes of text, as `BlockReader` gives them.
- A block built from text is committed only after its journal record is written. So rows never go past the newest cached block.
- Writes are in block order, by one `WriteTask` at a time, as reads are by one `ReadTask`.

### 2.3 A stream

```mermaid
sequenceDiagram
    participant Ing as IngestThread
    participant Run
    participant BT as BuildTask
    participant WT as WriteTask

    Ing->>Run: CaptureGrew(size)
    Run->>BT: the tail: text from the end of the last block to size
    BT-->>Run: tail block, layers evaluated
    Run->>Run: replace the last block of the panels with the new tail
    Note over Run: the tail reached 1 MB, or a line of a new date came
    Run->>WT: encode and write the finished part as a block
    WT-->>Run: written
    Run->>Run: that part is now a cached block, the rest is the new tail
    Ing->>Run: IngestEnded
    Run->>WT: write the tail as the last block, seal the journal
```

The panels' last block is the only one that can be replaced, by one that covers at least the same lines. Rows before it never move.

### 2.4 Two engines on one source

```mermaid
sequenceDiagram
    participant A as Engine A
    participant L as writer.lock
    participant J as journal and pack
    participant B as Engine B

    A->>L: try lock: taken
    A->>J: append blocks, then records
    B->>L: try lock: held by A
    B->>J: read the records there are
    loop every 200 ms, until sealed or A is gone
        B->>J: read the records appended since
    end
    A->>J: sealed record
    A->>L: release
    Note over B: if A dies first, its lock is released by the OS: B takes it and resumes
```

## 3. Low-level design

### 3.1 Ports and platform

```mermaid
classDiagram
    class FileSystem {
        <<interface>>
        +open(path) ByteSource
        +info(path) FileInfo
    }
    class CacheStore {
        <<interface>>
        +open(source, identity) CacheFolder
        +removeOthers(source, identity)
    }
    class CacheFolder {
        <<interface>>
        +tryLock() WriterLock
        +read(CacheFile) ByteSource
        +append(CacheFile, keepBytes) AppendFile
        +remove()
    }
    class WriterLock {
        <<interface>>
    }
    class AppendFile {
        <<interface>>
        +append(bytes)
        +size() uint64_t
    }
    class DiskCacheStore
    class OpfsCacheStore
    CacheStore ..> CacheFolder
    CacheFolder ..> WriterLock
    CacheFolder ..> AppendFile
    CacheStore <|.. DiskCacheStore
    CacheStore <|.. OpfsCacheStore
```

| Type | Role |
|---|---|
| `ports::FileInfo` (new) | `size`, `modified` of a file |
| `FileSystem::info` (new) | Gives a file's `FileInfo`. `StdFileSystem` from `std::filesystem`, `BrowserFileSystem` from the picked `File`'s `size` and `lastModified`, the stores of captures from their own files. |
| `ports::CacheStore` (new) | Where caches live: `<folder of the source>/.iv_cache/<name>/<identity>/`, or the browser's private file system. `open` returns nothing, not an error, where caches cannot be kept: a folder that cannot be written, or a network share. |
| `ports::CacheFolder` (new) | One cache's three files: `CACHE_FILE_JOURNAL`, `CACHE_FILE_PACK`, and the lock. |
| `WriterLock` (new) | Held while it lives. `flock(LOCK_EX \| LOCK_NB)` on macOS and Linux; a handle opened with no sharing on Windows; an OPFS sync access handle in the browser. |
| `AppendFile` (new) | Appends to a cache file. `append(file, keepBytes)` first cuts the file to `keepBytes`, which drops a torn end when resuming. |
| `platform::DiskCacheStore`, `OpfsCacheStore` (new) | The two implementations. |

### 3.2 Engine

```mermaid
classDiagram
    class Run {
        +start()
        +on(CacheChecked)
        +on(UnitRead)
        +on(BlockBuilt)
        +on(BlockWritten)
        +on(JournalGrew)
        +on(CaptureGrew)
    }
    class UnitSource {
        <<interface>>
        +next(buffer) optional~Unit~
    }
    class PlanSource
    class CacheIdentity {
        +of(FileSystem, path)$ Identity
    }
    class Journal {
        +read(ByteSource, from)$ JournalRead
        +header(Identity)$ bytes
        +record(BlockRecord)$ bytes
        +sealed(count, sourceSize)$ bytes
    }
    class BlockCodec {
        +encode(lines, parsed, worker)$ EncodedBlock
        +decodeColumns(bytes, record, worker)$
        +decodeMessages(bytes, record, worker)$
    }
    class CacheWriter {
        -WriterLock lock
        -AppendFile pack
        -AppendFile journal
        +write(EncodedBlock) BlockRecord
        +seal(sourceSize)
    }
    class JournalWatcher {
        +thread polling a followed journal
    }
    UnitSource <|.. PlanSource
    Run --> UnitSource
    Run --> CacheWriter
    Run --> JournalWatcher
    PlanSource ..> Journal
    CacheWriter ..> Journal
```

| Class (in `modules/logcat/engine/src/cache/`) | Role |
|---|---|
| `CacheIdentity` | A hash of size, modified time, first and last 1,000 bytes. A capture's identity is its file name: it changes while it is written. |
| `BlockCodec` | The prototype's three frames, without `std::format`: encode from parsed lines; decode the meta and columns frames only, or the messages frame too. |
| `Journal` | The journal's records: header, one per block, sealed. Each is `[u32 length][u8 kind][payload][u32 crc32]`. Reading stops at the first record that is short or fails its checksum, and says where good data ends. |
| `BlockRecord` | Pack offset and the three frames' sizes, the block's first source offset, source byte count, line count, date, levels present, first and last time, and a 64-bit bloom of its tags. |
| `PlanSource` | A `UnitSource` that walks the files in order, each by its plan: packed units from the journal's records, then text units from where the last cached block ends. |
| `CacheWriter` | Holds the lock and both append files of one source. Writes a block's frames to the pack, then its record to the journal. |
| `JournalWatcher` | A thread for followed caches. It reads new records every `EngineSettings::followPeriod` (200 ms) and posts `JournalGrew`. When the writer's lock is free and the journal is not sealed, it takes the lock and posts `WriterGone` with it. Both are `LiveInput` messages with the run's number, so a replaced run never gets them. |
| `CacheCheck` | The check of one file (§4.1), run by a `CheckTask`, one file after another. |
| `LayeredBlock` | Gains `std::optional<BlockRecord> packed`: where a cached block is. A block from text has none. |
| `BlockRereader`, `RowReader` | Read a packed block from the pack, a text block from the source. `RowReader` keeps the last two decoded blocks, so a scroll does not decode the same block again. |
| `EngineSettings` | Gains `bool useCache = true`, and `followPeriod`. |

Block numbering stays one count across the run, as today. One `ReadTask` reads at a time, and one `WriteTask` writes at a time, each in block order. Each block is decoded, built or evaluated by one worker.

### 3.3 Core and api

| Type | Change |
|---|---|
| `ShownRow` (core, new) | `static void build(const LogLine&, std::string& o_out)`: the row as the table shows it, fields joined by one space; a line that is not logcat is its message. |
| `LogcatLine` (core, new) | `static void build(const LogLine&, std::string& o_out)`: `threadtime` layout, PID and TID right-aligned to 5, tag padded to 8, then `: `. |
| `FilterEvaluator` | A `line` condition matches `ShownRow`, built once per line and only if a rule needs it. |
| `LineIndex` | `static LineIndex fromLengths(std::span<const uint32_t>)`, for a block decoded from the cache |
| `Row` (api) | `line` is the line as written for a text block, and `LogcatLine` for a cached block. Its ranges point into it either way. |
| `RowText::logLine(Row)` (api, new) | The row's fields as a `LogLine`, for `ShownRow` and `LogcatLine` in the app |
| Event `CacheChecked` (api, new) | `run`, and for each file, what was found: `CACHE_STATE_SEALED`, `CACHE_STATE_RESUMED`, `CACHE_STATE_BUILT`, `CACHE_STATE_FOLLOWED`, `CACHE_STATE_TEXT` |
| Event `CacheChecking` (api, new) | `run`, `fileIndex`, `fileCount`: the dialog's progress |

## 4. Pseudocode

### 4.1 Checking

```cpp
// CheckTask::work, on a worker
for each file i:
  if (!settings.useCache) { plan[i] = Text; continue; }
  post CacheChecking{run, i, count}
  identity = CacheIdentity::of(files, path)            // info + 2 reads of 1,000 bytes
  folder = store.open(path, identity)
  if (!folder) { plan[i] = Text; continue; }           // cannot be kept here
  store.removeOthers(path, identity)                   // a changed file's old caches
  lock = folder->tryLock()
  read = Journal::read(*folder->read(JOURNAL), 0)      // stops at a bad record
  if (read.sealed && read.identity == identity) plan[i] = Sealed(read.records)
  else if (!lock) plan[i] = Follow(read.records, read.goodBytes)
  else if (read.identity == identity && !read.records.empty())
    plan[i] = Resume(read.records, std::move(lock))   // cut torn ends, go on
  else plan[i] = Build(std::move(lock))                // empty, or another format
return CacheChecked{plans}
```

### 4.2 Loading and building

```cpp
void Run::on(UnitRead r) {               // a ReadTask's result, in number order
  if (r.unit.packed) post DecodeTask(number, unit, layers)   // decode, evaluate
  else post BuildTask(number, unit, layers, encode = writerOf(file) != nullptr)
  readNext();
}

void Run::on(BlockBuilt r) {             // a worker's result, any order
  m_early[r.number] = r;
  while (m_early has m_commitNumber):
    if (block needs writing) { if (!m_writing) postWrite(m_commitNumber); break; }
    commit(take(m_commitNumber++));      // as today: blocks, panels, progress
}

void Run::on(BlockWritten r) {           // the WriteTask's result, in order
  m_early[r.number].packed = r.record;   // now a cached block
  m_writing = false;
  on(BlockBuilt{})                       // commit it, and post the next write
}
// After the last block of a file built from text: CacheWriter::seal.
```

A date change ends a block from text early: `BlockReader` gets the block's date from its first logcat line, and ends the block before the first line of another date. Lines that are not logcat never end a block.

### 4.3 Following and resuming

```cpp
void Run::on(JournalGrew r)   { append r.records to that file's plan; readNext(); }
void Run::on(WriterGone r) {             // the other engine died
  lock = folder.tryLock();
  if (lock) plan = Resume(records so far, lock); else keep following;
}
```

`Resume` cuts the pack and the journal to their last good byte with `append(file, keepBytes)`. Text is then read from the source offset where the last good block ends.

### 4.4 Streams

```cpp
void Run::on(CaptureGrew g) {
  tailEnd = g.size;
  post BuildTask(tail = [lastBlockEnd, tailEnd), encode = false);   // under 1 MB
}
void Run::on(BlockBuilt tail) {
  if (tail covers 1 MB, or holds a line of a new date):
    split: the full part is encoded and written as a block; the rest stays the tail
  replaceLast(panels, tail);     // the only block that may be replaced
}
void Run::on(IngestEnded) { write the tail as the last block; seal; }
```

The capture's cache is `.iv_cache/<capture name>/<capture name>/` beside the capture, in the same store as the capture. It is written by the session that streams, which holds its lock for the whole stream.

### 4.5 Search and copy text

```cpp
// FilterEvaluator, for a rule with a `line` condition:
if (!search.shownBuilt) { ShownRow::build(line, m_shown); search.shownBuilt = true; }
matcher.findAll(m_shown, ...)

// CopyUpdate: each row copied
LogcatLine::build(RowText::logLine(row), text);   // was: row.line

// Highlighter, for the search pattern: match ShownRow of the row, then map each
// match to the columns it falls in (time, PID, TID, level, tag, message).
```

### 4.6 Removal

- **At open:** `CacheStore::removeOthers` removes the source's caches of other identities whose writer lock is free. One in use is left, and removed at a later open.
- **In the browser:** `OpfsCacheStore::removeAll`, called when the page is hidden for good (`pagehide`), and at the start of the app. It removes every cache whose lock is free.
- A request to remove caches by hand is later work, with its UI.

## 5. Files to change

The work is in five steps. Each one builds, passes every test, and can be committed alone.

### Step A: search and copy text

| File | Change |
|---|---|
| `modules/logcat/core/include/iv/logcat/core/ShownRow.h`, `src/ShownRow.cpp` (new) | §3.3 |
| `modules/logcat/core/include/iv/logcat/core/LogcatLine.h`, `src/LogcatLine.cpp` (new) | §3.3 |
| `core/…/FilterEvaluator.h`, `src/FilterEvaluator.cpp` | `line` matches `ShownRow` (§4.5) |
| `api/…/RowText.h` | `logLine(Row)` |
| `app/src/copy/CopyUpdate.cpp` | Copies `LogcatLine` |
| `ui/src/Highlighter.cpp` | Search matches mapped from `ShownRow` to columns |
| `tests/CMakeLists.txt` | CLI search tests: patterns as shown, such as `D MNLD sample` |
| `docs/INTENT.md` §5.3 | Search matches the row as shown; copy gives a logcat line |

### Step B: ports and platform

| File | Change |
|---|---|
| `modules/ports/include/iv/ports/FileSystem.h` | `FileInfo`, `info()` |
| `modules/ports/include/iv/ports/CacheStore.h` (new) | `CacheStore`, `CacheFolder`, `CacheFile`, `WriterLock`, `AppendFile` |
| `modules/platform/…/StdFileSystem.*`, `BrowserFileSystem.*`, `DiskTempFileStore.*`, `OpfsTempFileStore.*` | `info()` |
| `modules/platform/…/DiskCacheStore.h`, `src/DiskCacheStore.cpp` (new) | Folders beside the source, `flock` or no-sharing handle; nothing for a folder that cannot be written |
| `modules/platform/…/OpfsCacheStore.h`, `src/OpfsCacheStore.cpp` (new), its JavaScript | OPFS folders, sync access handle locks, `removeAll` |
| `modules/logcat/engine/include/iv/logcat/engine/Ports.h` | `ports::CacheStore* caches = nullptr` |
| `apps/*/Provider.*` | Make the cache store, pass it in `Ports` |
| `tests/platform/…` | §6.2 |

### Step C: block codec and journal

| File | Change |
|---|---|
| `cmake/Dependencies.cmake` | zstd 1.5.7, as already added for the prototype |
| `modules/logcat/engine/CMakeLists.txt` | `src/cache/*.cpp`; `target_link_libraries(iv_logcat_engine PRIVATE libzstd_static)` |
| `engine/src/cache/BlockCodec.*`, `Journal.*`, `BlockRecord.h`, `CacheIdentity.*` (new) | §3.2, from the prototype |
| `core/…/LineIndex.h`, `src/LineIndex.cpp` | `fromLengths` |
| `tests/logcat/engine/cache/…` | §6.3 |

### Step D: the engine reads and builds caches

| File | Change |
|---|---|
| `engine/src/UnitSource.h`, `cache/PlanSource.*` (new); `BlockSource.h`, `FileSetReader.*` | Units in place of blocks; a file read from a source offset; a block ends at a date change |
| `engine/src/cache/CacheWriter.*`, `JournalWatcher.*` (new) | §3.2 |
| `engine/src/RunTasks.*`, `WorkerResult.h` | `CheckTask`, `DecodeTask`, `BuildTask` (was `ParseTask`), `WriteTask`; their results |
| `engine/src/Run.*`, `Session.*` | §4.1 to §4.3; `CacheChecking` and `CacheChecked` |
| `engine/src/LayeredBlock.h`, `BlockRereader.*`, `RowReader.*`, `BlockProcessor.*` | Packed blocks (§3.2) |
| `engine/include/iv/logcat/engine/EngineSettings.h` | `useCache` |
| `api/…/Event.h` | `CacheChecking`, `CacheChecked` |
| `app/…/files/*`, `AppUpdate.cpp` | `FilesState::checking` (the phase stays `FilesLoading`), with the check's progress; it ends at `CacheChecked`, or the load's first progress |
| `ui/src/…` (a `CacheCheckDialog`, drawn by the app view) | The dialog of the mockup |
| `apps/cli`, `bench` | Report `CacheChecked` (`cache: built, sealed`); `--no-cache`. The tests read `tests/data` with `--no-cache`, so no cache is written in the sources; one test reads a copy twice. The desktop app keeps no cache when it only takes a screenshot. `.iv_cache/` is in `.gitignore`. |

### Step E: streams

| File | Change |
|---|---|
| `engine/src/Run.*`, `Session.*` | §4.4 |
| `engine/src/RowMap.*`, `RowView.*` | Replace the last block by one covering at least its lines |
| `tests/…` | §6.4 |
| `docs/DESIGN.md` | The engine section: units, the cache, streams |

## 6. Verification

Unit tests use fakes: `MemoryFileSystem`, a new `MemoryCacheStore` (its files in memory, and a lock any test can hold), `ManualExecutor`, `FakeDevices`. Only the platform tests touch real files.

### 6.1 Search and copy (step A)

| Test | Checks |
|---|---|
| `ShownRowTest` | `2026-11-29 00:00:00.001 16320 16329 I WindowManager msg`; a line that is not logcat is its message |
| `LogcatLineTest` | Every line of `tests/data` sample logs in logcat's own layout rebuilds byte for byte; a PID of 6 digits and a tag of 12 characters are not cut |
| `FilterEvaluatorTest` | `line` matches `WindowManager msg`, not `WindowManager: msg` |
| `CopyUpdateTest` | Copied text is the rebuilt line |
| `HighlighterTest` | A search match across tag and message marks both columns |

### 6.2 Ports and platform (step B)

| Test | Checks |
|---|---|
| `DiskCacheStoreTest` | The folder is `<dir>/.iv_cache/<name>/<identity>/`; a second `tryLock` in the same process fails while the first is held, and works after; a read-only folder gives nothing; `removeOthers` leaves a locked folder |
| A lock across processes | A child process holds the lock and is killed; the parent's `tryLock` then works |
| `OpfsCacheStoreTest` (web, under Node with the fake OPFS) | The same, and `removeAll` |

### 6.3 Codec and journal (step C)

| Test | Checks |
|---|---|
| `BlockCodecTest` | Every field and source offset round-trips, on the AAOS sample and on lines that are not logcat; decoding columns alone gives the same columns |
| `JournalTest` | Records round-trip; a torn last record and a wrong checksum are dropped and `goodBytes` points before them; a sealed journal says so; a header of another format version is not trusted |
| `CacheIdentityTest` | Changing a byte in the first or last 1,000, the size, or the modified time changes it |

### 6.4 Engine (steps D and E)

| Test | Checks |
|---|---|
| Building, then reading | Open: plan `Build`, blocks written and sealed. Open again: plan `Sealed`, the source is read only for its identity; the rows are the same |
| Rows stop at the newest cached block | With the `WriteTask` held, no row of the unwritten block is shown |
| Resume | Cut the pack in the middle of a block: the next open resumes from the block before, and the rows are the same as a full build |
| Follow | Engine A holds the lock and writes blocks one by one; engine B shows rows up to each block A writes, and finishes when A seals |
| Writer gone | Release A's lock without sealing: B takes it and resumes |
| A changed file | Change the source: a new identity folder is built, the old one removed |
| Text plan | With `useCache` off, or no store, the existing session tests pass unchanged |
| Rechecks from the cache | A quick filter change reads only the pack, never the source |
| Blocks end at a date change | A file across midnight makes a block per date |
| Streams | The tail is searched and filtered before it is written; at 1 MB it becomes a cached block and the rows do not move; at the end the journal is sealed |
| Every existing test | Passes with the cache on, which is the default, and with it off |

### 6.5 By hand (you)

1. Desktop: open your 33 MB dump; the dialog flashes or does not show; `.iv_cache/` appears beside it. Close and open again: it opens faster. Change the quick filter: compare the time with the text pipeline (`--no-cache` in `iv_bench`).
2. Open the same file in two windows at once: the second follows the first.
3. Stream from the emulator, search during the stream, stop it, and check `.iv_cache/` beside the capture.
4. Web: the same in your browser, then reload the page: the browser caches are gone.
5. Windows: run `iv_cache_proto` on your dump (INTENT §10).
