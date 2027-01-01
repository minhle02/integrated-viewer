# Engine cache: design

This document says how the engine checks, builds, reads and follows the cache of each file. A **cache** is what the engine keeps for one file, in blocks. What the cache holds, and why, is in [INTENT.md](INTENT.md). The load around it is in [engine-loading](../engine-loading/DESIGN.md).

## 1. Summary

This section gives a short summary of the design. It uses these terms:

- A **block** is a group of parsed lines of one file. It holds its metadata, filter columns and messages.
- A **frame** is one compressed part of a block. Each block has three frames.
- The **pack** is the file that holds the frames.
- The **journal** is the file that holds one record for each block, and a sealed record at the end.
- A cache is **sealed** when its journal has the sealed record. A sealed cache never changes.
- The **identity** of a file is a string. It changes when the content of the file may have changed.

| Need | Design |
|---|---|
| Filtering 20 GB again reads less | A block in the cache has three frames. A filter on the level, PID, TID or tag decodes only the first two frames. Those two are about a quarter of what is stored. |
| A second open is fast | The check reads only the journal. Then the load decodes the blocks in the pack. |
| Rows never go past the cache | The engine writes a block from text to the cache before it adds the block. |
| Two engines on one file | One engine holds `writer.lock` and writes. The other engine follows the journal. |
| A crash loses little | The engine only adds to the pack and the journal. Each record has a checksum. |
| No cache is no error | Without a cache, the engine reads the file as text, by the same pipeline. |

### 1.1 Philosophy

This subsection lists the principles of the design.

- The cache is an optimization. With the cache off, every feature works from text.
- Each block holds all it needs alone: metadata, filter columns and messages.
- One worker handles one block at a time. The worker reads, decodes, evaluates or encodes the whole block.
- The engine only adds to the end of the pack and the journal.
- The engine reads the journal once, at open. After that, it reads only the records added since.
- The engine trusts a journal record only if its checksum is correct.
- The engine shows rows up to the newest block in the cache. It never shows rows past that block.
- Only the holder of `writer.lock` writes a cache. The operating system owns locks, so a lock ends when its holder ends.
- A sealed cache never changes. The engine reads it without a lock.
- Each state is a type. Each change of state is a named method.

## 2. High-level design

This section shows how the check and the load work together, step by step.

### 2.1 The check

This subsection shows how the engine checks each file.

```mermaid
sequenceDiagram
    participant App
    participant Run
    participant Chk as CheckTask
    participant FS as FileSystem
    participant Store as CacheStore

    App->>Run: OpenFiles
    loop for each file, one after another
        Run-->>App: CacheChecking (file, count)
        Run->>Chk: check this file
        Chk->>FS: identity
        Chk->>Store: open the folder, removeOthers
        Chk->>Store: tryLock, read the journal
        Chk-->>Run: FileChecked: how the file is read
    end
    Run-->>App: CacheChecked (a state for each file)
    Note over Run: then the load
```

| State found | When | The blocks come from |
|---|---|---|
| `CACHE_STATE_SEALED` | The journal is sealed, and the identity is the same. | All blocks come from the pack. |
| `CACHE_STATE_RESUMED` | The journal is not sealed. The writer is gone, so this engine takes `writer.lock`. | The good blocks come from the pack. The engine reads the text from where they end, encodes it and writes it. |
| `CACHE_STATE_BUILT` | There is no cache, or the cache has another format. This engine takes `writer.lock`. | The engine reads text, encodes it and writes it. |
| `CACHE_STATE_FOLLOWED` | Another engine holds `writer.lock`. | The blocks come from the pack, as the other engine adds to its journal. |
| `CACHE_STATE_TEXT` | The cache is off, or the store cannot keep a cache. | All blocks come from text. |

- The check asks the file system only for the identity of the file. It does not open the file, and it does not wait for it.
- A cache that holds the whole file stays resumed if it is not sealed. The check does not know the size of the file. The read finds the end of the file, and the read seals the cache.
- See [CacheCheck.h](../../../modules/logcat/engine/src/cache/CacheCheck.h).

### 2.2 Loading through the cache

This subsection shows how the load reads each file through its cache.

```mermaid
flowchart LR
    Src["PlanSource<br/>one reader"] -->|block of the pack| D["DecodeTask<br/>decode, evaluate"]
    Src -->|block of text| B["BuildTask<br/>parse, index, evaluate, encode"]
    D --> O["in number order"]
    B --> O
    O --> C{"its file's cache<br/>is written here?"}
    C -->|no| L["BlockList: commit"]
    C -->|yes| W["WriteTask<br/>one at a time, in order<br/>pack, then journal"]
    W --> L
```

- `PlanSource` reads the files in order. It follows the plan of each file. The plan lists the blocks of the cache first, then the text from where they end. A **unit** is either the bytes of one block of the pack, with its record, or one block from text.
- A `BuildTask` encodes a block only when this engine writes the cache of its file.
- The engine commits a block from text only after it writes the journal record of that block. So rows never go past the newest cached block.
- One `WriteTask` writes at a time, in number order. One `ReadTask` also reads at a time.
- The text of a file can give no block. This happens when the file is empty, or when the cache already holds all of it. Then `PlanSource` gives an end unit of no bytes, so the cache is sealed.

### 2.3 A stream

This subsection shows how the engine handles the file of a capture while it grows.

```mermaid
sequenceDiagram
    participant G as GrowthFeed
    participant Run
    participant BT as BuildTask
    participant WT as WriteTask

    G->>Run: FileGrew (size)
    Run->>BT: the tail: text from the end of the last block to the size
    BT-->>Run: tail block, layers evaluated
    Run->>Run: replace the last block of the panels with the new tail
    Note over Run: the tail reached 1 MB, or a line of a new date came
    Run->>WT: write the complete part as a block
    WT-->>Run: written
    G->>Run: FileGrew (ended)
    Run->>WT: write the tail as the last block, seal the journal
```

- The engine does not check the one file of a capture. It makes the cache at once, if the store can keep one. The engine writes the cache as the capture arrives.
- Only the last block of the panels can be replaced. A new block must cover at least the same lines. Rows before that block never move. A **panel** is the list of lines that pass one layer. The log is one panel, and the search results are another. See [engine-filters](../engine-filters/DESIGN.md).

### 2.4 Two engines on one file

This subsection shows two engines that read one file.

```mermaid
sequenceDiagram
    participant A as Engine A
    participant L as writer.lock
    participant J as journal and pack
    participant B as Engine B

    A->>L: tryLock: taken
    A->>J: add blocks, then records
    B->>L: tryLock: held by A
    B->>J: read the records there are
    loop every 200 ms, until sealed or A is gone
        B->>J: read the records added since
    end
    A->>J: sealed record
    A->>L: release
    Note over B: if A dies first, the OS frees its lock, and B takes it and continues
```

## 3. Low-level design

This section names the ports and the classes of the design.

### 3.1 Ports

This subsection lists the ports. A port is an interface that the engine calls.

```mermaid
classDiagram
    class CacheStore {
        <<interface>>
        +open(FileRef, identity) CacheFolder
        +removeOthers(FileRef, identity)
    }
    class CacheFolder {
        <<interface>>
        +tryLock() WriterLock
        +read(CacheFile) ByteSource
        +append(CacheFile, keepBytes) AppendFile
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
    class OpfsCacheStore {
        +removeAll()
    }
    CacheStore ..> CacheFolder
    CacheFolder ..> WriterLock
    CacheFolder ..> AppendFile
    CacheStore <|.. DiskCacheStore
    CacheStore <|.. OpfsCacheStore
```

| Type | Role |
|---|---|
| `FileSystem::identity` | A string that changes when the content of the file may have changed. Each file system makes its identity in its own way. |
| `CacheStore` | Where caches are kept. `open` gives nothing, and no error, where caches cannot be kept. See [CacheStore.h](../../../modules/ports/include/iv/ports/CacheStore.h). |
| `CacheFolder` | Holds the two files of one cache, `CACHE_FILE_JOURNAL` and `CACHE_FILE_PACK`, and the lock of the cache. |
| `WriterLock` | The engine holds it for as long as the object lives. It is an operating system lock. |
| `AppendFile` | Adds bytes to the end of a cache file. `append(file, keepBytes)` first cuts the file to `keepBytes`. The cut drops a torn end. Only the holder of the lock calls it. |
| `DiskCacheStore` | Keeps each cache in `<folder>/.iv_cache/<name>/<identity>/`, beside the file. |
| `OpfsCacheStore` | Keeps caches as folders in the private file system of the browser. It names a folder by the name of the file, so it cannot tell which caches are of older versions of the file. It keeps all caches until `removeAll`, which the web app runs at start. |

### 3.2 Engine

This subsection lists the classes of the engine.

```mermaid
classDiagram
    class FileCaches {
        +nextUnchecked() optional~uint32_t~
        +checked(file, FileCheck) FilePlan
        +writerGone(file, lock)
        +seal(file, size)
        +at(file) FileCache
        +found() vector~CacheState~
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
    class CacheCheck
    class Journal {
        +read(ByteSource, JournalRead)$
    }
    class BlockCodec {
        encode, decode
    }
    class CacheWriter {
        +write(EncodedBlock) BlockRecord
        +seal(sourceSize)
    }
    class JournalWatcher {
        a thread for followed caches
    }
    class PlanSource

    FileCaches *-- FileCache
    FileCaches *-- JournalWatcher
    FileCache o-- CacheWriter : while written here
    CacheCheck ..> Journal
    CacheWriter ..> Journal
    CacheWriter ..> BlockCodec
    PlanSource ..> Journal
```

The classes are in [modules/logcat/engine/src/cache/](../../../modules/logcat/engine/src/cache/).

| Class | Role |
|---|---|
| `CacheCheck` | The check of one file. A `CheckTask` runs it, one file after another. The folder name is 16 hex digits. It is a hash of the identity. |
| `BlockCodec` | Encodes a block from parsed lines into three frames. It decodes the meta and columns frames only, or it also decodes the messages. It decodes into one array for each column. So a filter looks only at what it needs. |
| `BlockRecord` | Holds where the three frames of a block are in the pack. It records which part of the file the block holds. It holds the line count, the date and the `BlockSummary`. It holds the earliest and the latest time of day of the lines. It holds a 64-bit bloom of the tags. |
| `Journal` | Holds the records of the journal: a header, one record for each block, and a sealed record. Each record has the form `[u32 length][u8 kind][payload][u32 crc32]`. A read stops at the first record that is not whole, or that fails its checksum. The read says where the good bytes end. The engine does not read a journal of another format. It builds that cache again. |
| `CacheWriter` | Holds the lock and both append files of one file. It writes the frames of a block to the pack. Then it writes the record of the block to the journal. |
| `FileCache` | The state of the cache of one file. The state is a `std::variant`, shown below. |
| `FileCaches` | The caches of the files of one load. It also holds their folders and the `JournalWatcher`. |
| `JournalWatcher` | A thread for the followed caches. Every `EngineSettings::followPeriod` (200 ms), it reads the new records, and then it posts `JournalGrew`. When the lock of the writer is free and the journal is not sealed, it takes the lock. Then it posts `WriterGone`, which carries the lock. Both messages carry the run number, so a replaced run never gets them. |

### 3.3 The state of a file's cache

This subsection shows the states of the cache of a file, and the changes between them.

```mermaid
stateDiagram-v2
    [*] --> Unchecked: there is a store
    [*] --> Text: no store
    [*] --> Idle: the cache of a capture
    Unchecked --> Sealed: all of it is found
    Unchecked --> Idle: none or a part, lock taken
    Unchecked --> Following: another engine writes it
    Unchecked --> Text: it cannot be kept
    Idle --> Writing: startWrite
    Writing --> Idle: written
    Writing --> Sealed: written and sealed
    Writing --> Text: the write failed
    Idle --> Sealed: seal
    Idle --> Text: giveUp
    Following --> Following: the journal grew
    Following --> Sealed: the writer sealed it
    Following --> Idle: the writer is gone, lock taken
    Following --> Text: it cannot be taken over
```

```cpp
struct CacheUnchecked {};
struct CacheSealed {};
struct CacheIdle { std::unique_ptr<CacheWriter> writer; };  // holds the lock
struct CacheWriting {};  // a WriteTask has the writer
struct CacheFollowing { std::string identity; std::vector<BlockRecord> records; };
struct CacheText {};

using CacheStatus = std::variant<CacheUnchecked, CacheSealed, CacheIdle,
                                 CacheWriting, CacheFollowing, CacheText>;
```

- When `CacheIdle` changes to any state except `CacheWriting`, the writer is destroyed. The destroyed writer frees the lock.
- `CacheState` in the API is what the check found. The engine publishes it once. `CacheStatus` is what is true now. It never leaves the engine. See [FileCache.h](../../../modules/logcat/engine/src/cache/FileCache.h).
- A cache must have no gap. If the engine does not encode a block of a file whose cache this engine writes, the engine gives up the cache.

## 4. Rules

This section lists the rules that the cache follows.

- In a file that is cached, a block from text ends before a line of another date. `BlockReader` finds the date of the block from its first logcat line. A line that does not parse never ends a block.
- To resume, the engine cuts the pack and the journal to their last good byte, with `append(file, keepBytes)`. Then the engine reads text from where the last good block ends in the file.
- At open, `CacheStore::removeOthers` removes the caches of other identities of the file whose lock is free. It leaves a cache in use. That cache is removed at a later open.
- `EngineSettings::useCache` turns the cache off. So does `--no-cache`, in the command-line tool and in `iv_bench`. The tests read `tests/data` without a cache. So no cache is written in the source tree.
- The engine decodes rows of a cached block from the pack. It makes the text of each row again as a logcat line, from the fields. See [engine-search](../engine-search/DESIGN.md) for how search and copy build their text.

## 5. Results

This section gives the measured results.

These results use zstd level 3, on 1 MiB of logcat from an AAOS emulator. The run used one Apple Silicon core. The measurement script is [scripts/zstd_bench.py](../../../scripts/zstd_bench.py).

| Block size | Ratio | Compress | Decompress |
|---|---|---|---|
| 1 MiB | 1:10.45 | 1,342 MiB/s | 3,557 MiB/s |
| 256 KiB | 1:9.30 | 1,196 MiB/s | 3,073 MiB/s |

zstd is faster than the disk. So zstd is not the limit.

The prototype [bench/proto/CacheProto.cpp](../../../bench/proto/CacheProto.cpp) measured the block format on one Apple Silicon core. Each block has three frames. Each frame is compressed with zstd level 3.

| Log | Ratio (whole text in zstd) | Parse | Encode | Build (parse and encode) | Decode columns | Decode and make lines again |
|---|---|---|---|---|---|---|
| AAOS emulator, 29.5 MiB, 33 blocks | 1:22.50 (1:16.93) | 2,925 MiB/s | 1,446 MiB/s | 968 MiB/s | 15,221 MiB/s | 571 MiB/s |
| AAOS emulator, 33.1 MiB, 37 blocks | 1:20.72 (1:16.11) | 2,821 MiB/s | 1,358 MiB/s | 917 MiB/s | 14,494 MiB/s | 560 MiB/s |

- Every line comes back with the same fields and the same source offset.
- **Building the cache** runs at about the speed of the disk on one core. So a few workers keep up with any disk.
- **A filter on the level, PID, TID or tag** reads only the metadata and column frames. Those frames are about a quarter of what is stored. They decode about 15 times faster than the disk reads text.
- **Lines made again as text:** about 560 MiB/s for each core, with a `std::format` call for each line. With plain appends, the rate is about **1.7 GiB/s**. The engine uses plain appends.
- Not measured: the speed of the format on Windows.
