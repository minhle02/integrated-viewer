# Engine loading: design

This document describes how the engine reads files, parses their lines, and serves rows. The message loop, runs, and threads around loading are described in [engine](../engine/DESIGN.md).

## 1. Summary

This section lists each need of loading and the design that meets it. A **row** is a line that passes the filters of its panel.

| Need | Design |
|---|---|
| Fast loads from an SSD | The engine reads one block at a time, in file order. A block is a piece of a file's text, and the engine reads blocks of 1 MB. One worker parses each block, and several blocks are parsed at the same time. |
| Low memory | The engine never keeps the log text. It keeps only a line index and the bits of the lines that pass each layer. |
| Rows keep their numbers | The engine numbers each block when it is read. The engine adds blocks in number order. |
| Fast row reads during a load | Row reads have high priority. The line index finds any line with one short read. |
| Every line is shown | Parsing never fails. A line that is not logcat becomes a row with only a message. |

### 1.1 Philosophy

This section lists the principles behind the design.

- The engine reads with `read()`, in blocks that end on a line boundary. It does not map files into memory.
- One block goes to one worker, from parse to result.
- The engine keeps no text in memory. It reads the text again from the file, or from the cache, when a row is needed.
- Every line of a file is a row candidate. The engine never changes a line as written.
- A timestamp has two parts: a date and a clock time. The engine keeps them apart.

## 2. High-level design

This section shows how a load starts, how a block moves through the engine, and how the engine parses a line.

### 2.1 Opening files

This subsection shows the messages of a load, from the user's choice to the rows on screen.

```mermaid
sequenceDiagram
    actor U as User
    participant A as App
    participant E as Engine
    participant W as Thread pool
    participant F as FileSystem

    U->>A: choose files, set their order, Open
    A->>E: OpenFiles (files in order)
    E-->>A: PanelProgress (log, 0 rows)
    E->>W: check the cache of each file
    E-->>A: CacheChecking, then CacheChecked
    loop until all is read and added
        E->>W: read the next unit
        W->>F: read 1 MB
        F-->>W: bytes
        W-->>E: UnitRead
        E->>W: parse or decode the unit
        W-->>E: BlockParsed
        E->>E: add blocks in number order
        E-->>A: LoadProgress, PanelProgress (log)
    end
    E-->>A: LoadFinished, PanelFinished (log)
    A->>E: FetchRows (the visible rows)
    E-->>A: RowsReady
```

The app sends its first `FetchRows` as soon as there are rows. It does so long before the load ends.

### 2.2 A block on its way

This subsection shows the path of a block, from its read to the block list. Each step between the boxes goes through the looper and the session thread.

```mermaid
flowchart LR
    FREE[["Free buffers"]]
    READ["ReadTask<br/>one at a time"]
    PARSE["BuildTask or DecodeTask<br/>one block each<br/>several at once"]
    WRITE["WriteTask<br/>if the file's cache is written"]
    HOLD["Early blocks<br/>wait for their turn"]
    LIST["BlockList<br/>in number order"]

    FREE -->|buffer| READ
    READ -->|"unit, numbered"| PARSE
    PARSE -->|result| HOLD
    PARSE -->|buffer back| FREE
    HOLD -->|next number| WRITE
    WRITE --> LIST
    HOLD -->|next number, no cache to write| LIST
```

### 2.3 Parsing a line

This subsection shows how the engine parses one line of a block.

```mermaid
flowchart LR
    B["Block bytes"] --> P["LogLineParser::read<br/>never fails"]
    P -->|logcat| L1["LogLine<br/>all fields"]
    P -->|not logcat| L2["LogLine<br/>level unknown<br/>message = whole line"]
    L1 --> E["FilterEvaluator<br/>every layer"]
    L2 --> E
    E --> LB["LayeredBlock<br/>line index and bits"]
```

## 3. Low-level design

This section lists the classes of loading and how they work together. A **unit** is one block of text, or one block of a file's cache. A **capture** is the file that the app writes for one stream.

```mermaid
classDiagram
    class LoadPipeline {
        +readNext(owner) bool
        +unitRead(UnitRead)
        +parsed(BlockParsed)
        +written(BlockWritten)
        +takeReady(owner) optional~EarlyBlock~
        +grow(FileExtent)
        +isComplete() bool
    }
    class UnitSource {
        <<interface>>
        one unit at a time
    }
    class PlanSource {
        files by their plans
    }
    class CaptureReader {
        one file that grows
    }
    class BlockReader {
        +BlockReader(ByteSource)
    }
    class CaptureTail
    class BlockProcessor {
        +index()$ LayeredBlock
        +evaluate()$ LayeredBlock
    }
    class LogLineParser {
        +parse(string_view)$ optional~LogLine~
        +read(string_view)$ LogLine
    }
    class LineIndex {
        start of every 64th line
    }
    class LayeredBlock {
        <<struct>>
        position
        lines LineIndex
        passed bits per layer
        versions per layer
    }
    class BlockList {
        +commit(block, tail) BlockChange
        +lineCount() uint64_t
    }
    class RowMap {
        +add(FilteredBlock)
        +find(row) RowLocation
        +rowOf(LineId) uint64_t
    }
    class RowReader {
        +read(locations) RowBatch
    }

    LoadPipeline o-- UnitSource : lends to ReadTask
    UnitSource <|.. PlanSource
    UnitSource <|.. CaptureReader
    PlanSource *-- BlockReader
    LoadPipeline *-- CaptureTail : for a capture
    LoadPipeline ..> BlockProcessor : tasks use
    BlockProcessor ..> LogLineParser
    BlockProcessor ..> LayeredBlock : creates
    LayeredBlock *-- LineIndex
    LoadPipeline ..> BlockList : gives blocks in order
    RowMap ..> LayeredBlock : the bits of one layer
    RowReader ..> LogLineParser
```

- `PlanSource` reads a list of files, one after another. Each file has a plan: first the blocks of its cache, then its text from where they end. A file without a cache is all text. A unit never holds parts of two files. See [PlanSource.h](../../../modules/logcat/engine/src/cache/PlanSource.h).
- `CaptureReader` reads a capture. `CaptureTail` keeps the open tail of the capture. See [adb-streaming](../adb-streaming/DESIGN.md).
- `LoadPipeline` holds the reader, the free buffers, and the early blocks. A **buffer** holds the bytes of one block. An **early block** is a parsed block that waits for the blocks before it. `LoadPipeline` gives the blocks in number order. See [LoadPipeline.h](../../../modules/logcat/engine/src/LoadPipeline.h).

## 4. Reading

This section describes how the engine reads the files.

- **The engine reads files with `read()` in blocks of 1 MB** (`EngineSettings::blockSize`). An unfinished last line moves to the next block, so each block ends on a line boundary. A line longer than a block is still read whole. The buffer grows.
- A block of text also ends before a line of another date. So the logcat lines of each block have one date, as the cache keeps them.
- **The engine reads one unit at a time, in file order.** The reader runs a `ReadTask` and receives its result. So two reads cannot run at the same time.
- **Each unit is parsed or decoded by one worker.** A `BuildTask` parses text. A `DecodeTask` decodes a block of the cache.
- **The engine gives numbers when a unit arrives,** not when its read is queued. A read that gives no unit leaves no gap. The numbers count across all files. They start at 0 in each run.
- **The engine adds blocks in number order.** Early blocks wait until the blocks before them are added. Rows are only added at the end. The engine replaces only the open tail of a capture, with a block that has the same lines and more.
- When a file's cache is written, the engine writes each block of text to the cache first. It writes one block at a time, in number order. So no row is shown past the newest block of the cache. See [engine-cache](../engine-cache/DESIGN.md).
- `BlockList::commit` sets the number of the first line of the block. That number is not known until the blocks before it are counted. Line numbers start again at 0 in each file. `BlockList` holds the blocks in number order.
- **Memory is limited by the read buffers.** The engine has workers plus 1 buffers, and each buffer is 1 MB. With the 6 workers of the apps, that is 7 buffers. A filter compiles for one thread at a time. Its compiled copy moves with a read buffer, from task to task. Nothing is locked.
- The load is complete when the engine has nothing left to read, and every numbered block is added. A complete load frees its read buffers.
- A file that cannot be opened or read gives an `EngineError` with its index. The load continues with the next file. Blocks already added stay.

## 5. Parsing

This section describes how a line becomes a `LogLine`, and how a `LayeredBlock` holds the result of the filters.

- `LogLineParser::read` never fails. The engine, the app, and the command-line tool use it. `parse` says whether a line is logcat. See [LogLineParser.h](../../../modules/logcat/core/include/iv/logcat/core/LogLineParser.h).
- A `LogLine` holds views into the block. It makes no allocation. Its fields are `date`, `clockTime`, `pid`, `tid`, `level`, `levelText`, `tag`, `message`, and `text`. The `text` field is the whole line, without its line ending.
- A timestamp has two fields: `date` (`MM-DD` or `YYYY-MM-DD`, as written) and `clockTime` (`HH:MM:SS.mmm`). `RowText::time` gives both as one, for showing. PID and TID must be digits. The engine never converts them.
- A line that is not logcat has level `LOG_LEVEL_UNKNOWN`. Its whole text is the `message` and the `text`. Every other field is empty. A condition on an empty field never matches. A level condition never names the unknown level. So the filter rules need no special case. The table draws the row in the faint color.
- The engine makes one `LayeredBlock` from each block. The `LayeredBlock` never changes after the engine commits it. It holds the line index of the block. For each layer, it holds the bits of the lines that pass that layer and every layer below it. A **layer** is one stage of filtering. The filter list, the quick filter and the search are layers. See [engine-filters](../engine-filters/DESIGN.md).
- `LineId` names a line: `(segment, line)`. A **segment** is the place of a file in the list of files. Rows are in segment order, then line order.

## 6. Reading rows

This section describes how the engine finds the text of a row.

```
row -> file (counts of each file) -> block (running totals) -> line (set bits)
    -> 64-line group (LineIndex) -> read, skip, parse
```

All steps before the read use only memory.

- `LineIndex` keeps the offset of every 64th line of a block. To reach a line, the engine reads from the nearest one and skips at most 63 lines. `locate` gives where the group starts and ends, so one read takes the full group.
- Rows in the same 64-line group share one read.
- The engine does not read ahead. It opens the files again for each request of rows.
- The engine decodes the rows of a cache block from the cache. The text of each row is the logcat line, built again from its fields. `RowReader` keeps the last two blocks it decoded, because a scroll asks for the same blocks again. See [RowReader.h](../../../modules/logcat/engine/src/RowReader.h).
- Row reads have high priority. So a row read waits only for a worker to finish its current task.

## 7. Results

This section gives the measured results, and the settings used for them.

Measured on an Apple M4 MacBook Air (4 performance and 6 efficiency cores, 24 GB, no fan), release build, with `bench/iv_bench`. The logs are 10.74 GB in 100 files from `scripts/log_gen.py`. They hold 80.4 million lines of 133 bytes on average. The files were removed from the file cache before each run. Each run gave the line and row counts of the generator. All rows that the engine sent were correct.

### 7.1 The settings

This subsection gives the chosen settings and the measurements behind them.

**Chosen:** one worker for each core, from 2 to 6 workers. The buffers are workers + 1. The blocks are 1 MB. The apps and `iv_bench` use these settings.

- 4 workers parse about 1 GB/s with the `mixed` filters, so each worker does about 0.24 GB/s. 6 workers are fast enough for a disk of 1.4 GB/s, the fastest disk measured on the Windows machine.
- More workers help little on a slow drive. On a developer's machine the cores are also used by the IDE, an emulator, and builds. So the limit is 6, not one worker for each core.
- More than workers + 1 buffers gave nothing.
- 1 MB blocks were as fast as 4 MB blocks or faster, with less memory and faster fetches during a load. 16 MB blocks were worse in every way.

### 7.2 Loading 10 GB

This subsection gives the load times for each filter set. The filter sets are in [bench/FilterSets.h](../../../bench/FilterSets.h).

- `plain`: 10 negative filters on the message. They match nothing.
- `mixed`: 14 negative, 4 positive, and 2 color filters. It lets 64.3% of the rows through.
- `sparse`: 10 positive filters. It lets 0.24% of the rows through.

| What | Target | Internal SSD | External USB SSD |
|---|---|---|---|
| Whole load, no filters | 15 s at most | 3.4 s | 11.1 s |
| Whole load, `plain` filters | 15 s at most | 4.56 s | |
| Whole load, `mixed` filters | 15 s at most | 9.12 s (8.90 to 9.15) | 11.15 to 11.18 s |
| First rows on screen | less than 1 s | 3.5 ms (4 workers) | 11.6 to 21.3 ms (4 workers, 4 MB blocks) |
| Peak memory | less than 500 MB | 35 MB | 36 MB |

- The external drive needs 11 s only to read the files. The load takes about 1% longer than that.
- Without filters, 4 workers and 10 workers load in the same time. The read is the limit.
- **Heat matters.** The Mac has no fan. With 4 workers and `mixed` filters, three runs one after another took 13.3, 16.0, and 16.7 s, which misses the target. After 4 minutes with no work, the same load took 11.2 to 12.6 s. 6 workers with 1 MB blocks were not measured in this condition.

### 7.3 Rows

This subsection gives the time to read rows, during a load and after it.

| What | Median | 99th percentile |
|---|---|---|
| 60 rows during a load, internal SSD (6 workers, 4 MB blocks) | 0.21 ms | 0.65 ms |
| 60 rows after the load | 0.06 to 0.11 ms | 0.11 to 0.48 ms |
| 60 rows at random places, with the file in the file cache | 0.15 to 0.17 ms | 0.36 ms |
| 1,000 rows at random places, with the file in the file cache | 0.89 to 1.05 ms | 1.3 to 1.5 ms |

This table gives the time from the end of a fling to the rows. The external drive was used, with nothing in the file cache.

| Filters, rows | During the load: median / slowest | More than 300 ms | After the load: median / slowest |
|---|---|---|---|
| `sparse`, 60 | 233 / 359 ms | 1 of 30 | 15 / 19 ms |
| `sparse`, 100 | 367 / 493 ms | 21 of 26 | 20 / 23 ms |
| `mixed`, 60 or 100 | 6 to 7 / 8 to 10 ms | none | 2 / 2 ms |

### 7.4 Baseline

This subsection gives the baseline measurements from a test program.

Measured on an Apple M4 (macOS 26.5, 24 GB), with a test program. The input was 2 GB of synthetic logs. Each line was about 135 bytes. Most values are single runs:

| What | Result |
|---|---|
| Read from the SSD with `read()`, 4 MB blocks | 2.9 GB/s (1 thread), 3.5 GB/s (4) |
| Read and parse, one file for each worker | 1.1 GB/s (1 thread), 3.5 GB/s (4) |
| The same with memory mapping | 0.6 GB/s (1 thread), 2.2 GB/s (4) |
| Parse, data already in memory | 1.6 GB/s (1 thread), 10 GB/s (10) |
| 60 scattered reads, idle disk | 5.5 ms (1 reader), 1.2 ms (8) |
| 60 scattered reads during a scan, with no priority | 220 ms (1 reader), 31 ms (8) |
| 60 scattered reads during a scan, with the scan paused for the fetch | 10 ms (1 reader), 4.9 ms (8) |
| Line endings, in memory, 1 thread | `memchr` 10.9 GB/s, NEON 20.3 GB/s |

- Memory mapping was slower than `read()`, so the engine uses `read()`.
- **ripgrep was compared, and is not used.** It counts matches 2 to 9 times faster than a parse of every line. It was slower when it had to report many lines. It does not know log fields. It is a separate Rust program. It cannot run in the web build.

### 7.5 Known limits

This subsection lists the known limits of the results.

- **A screen of 100 rows with `sparse` filters takes more than 300 ms during a load on the external drive.** The settings do not change this. 1 MB blocks helped only a little. So the wait behind a block read is not the whole cause. A pause of the load's reads while rows are read might help. Nobody tried it.
- Not measured: Windows, a hard disk, a network drive, and logs from a real device.
- Three of 12 runs on the external drive took 1.3 to 1.7 s before the first rows came. The probable cause is that the drive woke after a pause. Nobody confirmed this.
