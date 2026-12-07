# Logcat engine upgrade: intent

What the refactoring must achieve, and why. It changes [../INTENT.md](../INTENT.md): behaviour not named here stays as written there. The reasoning behind it is in [USER-INTENT.md](USER-INTENT.md).

Items marked **(proposed)** or **(assumed)** have not been confirmed.

## 1. Why

The current engine reads logs at up to 1.1 GB/s on Windows, which is the disk's limit. Two problems remain:

| Problem | Detail |
|---|---|
| Large logs | At 20 GB, every filter change reads 20 GB again. Windows machines have about 256 GB of disk; development servers have 1.5 TB or more. |
| Code | Modules expose many headers with no line between public and internal ones. Filters, quick filter and search are coordinated by hand, which is error-prone. The app cannot swap its engine. An app holds exactly one engine, because of static state and lifecycle. |

## 2. Goals

1. Re-filtering a 20 GB log reads far less than 20 GB from disk, by keeping a compressed cache of each file.
2. The engine can run on a server, with the app showing its results over a network, as well as in the same process.
3. Filters and search use one model: numbered layers.
4. Each module has a small public interface.
5. Lines that are not logcat are kept and shown.
6. Timestamps are stored without loss and without guessing a year (§6.1). Guessing a year waits for a feature that needs real dates (§4.1).

## 3. Structure

### 3.1 Three parts

```
apps/                  the UI and the application
modules/
├── bridge/            how the app talks to an engine
│   ├── local/         in the same process, by direct calls
│   └── rpc/           over a network link
└── logcat/
    ├── core/          shared types and the filter matching rules
    └── engine/        reads, caches, filters and searches logs
```

- The app depends on the bridge interface only, never on the engine.
- The bridge interface is designed as if the engine were always remote:
  - every call is asynchronous;
  - rows travel in batches;
  - nothing returned points into engine memory (no pointers, spans or `string_view`s).
- `bridge/local` is a thin implementation of that interface. `bridge/rpc` is added later without changing the app.
- An app can hold any number of engines, and an engine has no static state.

### 3.2 Public and internal code

- `include/iv/<module>/` holds only what other modules use. Everything else lives in `src/`.
- CMake makes `src/` private to its module, so the build rejects outside use.
- The engine's front-door classes hide their internals behind a private implementation (pimpl).
- Small, frequently used value types (`LogLine`, rows) are plain structs, without pimpl.
- The filter matching rules live in `core` only. The engine and the app both use them, so they never disagree on a match.

## 4. Log input

Changes to [../INTENT.md §4](../INTENT.md#4-log-input):

| Item | Requirement |
|---|---|
| Volume | 20 GB and more, in files of about 100 MB. |
| Lines that do not parse | Kept and shown greyed out, with the whole text as the message and level unknown. Example: `--------- beginning of crash`. |
| Filtering lines that do not parse | **(proposed)** Only conditions on the message can match them. A filter with a tag, PID, TID or level condition does not. |
| Timestamp format | Consistent within one file, **(assumed)**. Files in one group may differ: some with a year, some without. |

### 4.1 Guessing the year (deferred)

**Deferred** (decided 2026-12-07). Nothing shows, sorts, filters or jumps by date today, and the cache stores times without a year (§6.1). So no year is guessed. When a feature needs real dates, such as merging files by time, filtering by time or jumping to a time, a year is worked out then from each block's date. The rule below is kept as the starting point for that.

A file whose timestamps have no year would get one by this rule. It need not be exact; it must be stable.

1. The anchor is the file's last-modified time, not today's date.
2. The file's last line takes the anchor's year. If that line's date is after the anchor's date by at most 2 days, it still takes the anchor's year: the logs come from Korea and are read in Vietnam. If it is later than that, it takes the year before.
3. Walking back through the file, the year goes down by one only where the date goes from January back to December.
4. Any other backwards jump is a clock change, not a new year. For example, a device that logs `01-01` at boot before its clock syncs.
5. A file whose timestamps carry a year uses them as written.

## 5. Filters and search

### 5.1 Layers

| Layer | Holds |
|---|---|
| 1 | The filter list: positive and negative filters |
| 2 | The quick filter |
| 3 | The search |
| 4, 5 | Reserved for later |

- A line passes a layer only if it passes every lower layer that is present. Within layer 1, the rules of [../INTENT.md §5.2](../INTENT.md#52-filters) for positive and negative filters still apply.
- An empty layer lets every line through.
- The engine keeps one visible-line bitset for each layer: about 20 MB per layer at 20 GB of logs.
- A change to a layer recomputes that layer and those above it. A layer is only evaluated on lines that passed the one below.

### 5.2 Panels

| Panel | Shows lines that pass |
|---|---|
| Log | layers 1 and 2 |
| Search | layers 1, 2 and 3 |

- Every line in the search panel is also in the log panel, so jumping from a search result always lands on a row.
- Typing a search only checks lines already in the log panel.
- One engine serves both panels. This replaces "another panel with other filters has its own engine" in [../INTENT.md §5.7](../INTENT.md#57-filters-and-bookmarks-belong-to-the-ui-client).

### 5.3 Colour belongs to the app

- The engine takes positive and negative filters only. It knows nothing of colour filters.
- Rows from the engine carry no list of matching filters.
- The app colours the rows on screen itself, using the matching rules in `core`. This covers colour filters and the colours of positive filters, in the order of [../INTENT.md §5.2](../INTENT.md#52-filters).
- Each panel decides whether to show colour.
- Changing a colour filter in any way only redraws. It never reads the logs again.

### 5.4 Search and copy text

- Search and copy work on a **rebuilt line**. That line has the same fields and message as the original, with spacing in one fixed format. It may differ from the file in spacing only.
- Search matches the rebuilt line. This replaces "matched against the line as written in the file" in [../INTENT.md §5.3](../INTENT.md#53-search).
- The exact original line can always be read again while its source file exists, because the cache stores each line's byte position in the file.

## 6. The cache

### 6.1 Format

- Each file is cut into blocks of about 1 MB of log, each ending at a line end.
- **A block holds lines of one date only.** A new block starts whenever the date changes:
  - at midnight;
  - at a clock jump, such as a device that logs `01-01` at boot before its clock syncs.

  Lines that do not parse have no date. They stay in the block where they fall, so line order is kept.
- Each block stores its date once, as written: `MM-DD` or `YYYY-MM-DD`. No year is guessed, and no calendar is needed: a timestamp is rebuilt as the block's date followed by the time of day.
- Each block stores its lines in columns:
  - time of day, in milliseconds, each a signed difference from the line before;
  - PID, TID and tag, as numbers into a dictionary held by the block;
  - level, in 3 bits; 0 (unknown) marks a line that does not parse, whose whole text is its message;
  - each line's byte position in the source file;
  - messages, compressed with zstd level 3.
- Each block can be read on its own, so blocks decode in parallel.
- Each block has a summary that lets a filter skip it without decompressing it: line count, date and time range, the levels present, and which tags are present.
- Lines that are a few milliseconds out of order around midnight can switch the date back and forth, which makes a few small blocks. That is accepted. A minimum block size can be added if a file ever makes too many.

### 6.2 Location

| Platform | Cache folder for a log file `name` |
|---|---|
| Desktop | `.iv_cache/name/`, in the folder that holds the log file |
| Web | `.iv_cache/name-<hash>/`, in the browser's private file system (OPFS) |

- The web hash is made from the file's size, its first 1,000 bytes and its last 1,000 bytes. It avoids name collisions; it does not detect tampering.
- Blocks are files named `blob-<number>.data`.
- **(proposed)** If the log's folder cannot be written to, the desktop falls back to a cache folder beside the program.

### 6.3 Manifest

- A cache is complete only when its manifest file exists. It replaces the `done.lock` of USER-INTENT.md.
- The manifest lists:
  - all blocks, in order;
  - the source file's size, last-modified time, and a hash of its first and last 1,000 bytes;
  - the cache format version.
- It is written to a temporary name and then renamed, so it is never seen half-written.
- While a cache is being built, a marker in its folder stops a second window from building it too.
- On opening a file, the engine uses the cache only if the manifest exists and the source file and format version still match. Otherwise it builds the cache again.

## 7. Remote engine

- The engine runs on a development server and reads logs there. The app shows the results over the network.
- The app still supports a local engine, for local work and compatibility.
- Scrolling stays within the agreed 300 ms delay. The app fetches rows ahead of the visible area.
- **(proposed)** A remote engine requires sign-in, and reads only from folders it is configured for.

## 8. Performance

Measured, with zstd level 3 on 1 MiB of logcat from an AAOS emulator, on one Apple Silicon core ([../../scripts/zstd_bench.py](../../scripts/zstd_bench.py)):

| Block size | Ratio | Compress | Decompress |
|---|---|---|---|
| 1 MiB | 1:10.45 | 1,342 MiB/s | 3,557 MiB/s |
| 256 KiB | 1:9.30 | 1,196 MiB/s | 3,073 MiB/s |

zstd is not the bottleneck: it is faster than the disk.

Targets (proposed):

| Item | Target |
|---|---|
| Cache size | about 1:20 of the log, with the column format |
| Building the cache | close to disk read speed |
| Re-filtering 20 GB with a complete cache | a few seconds, without touching the disk once the cache is in memory |
| First rows visible after opening, cache or not | under 1 s, as now |

## 9. Order of work

1. Shrink the public interfaces (§3.2), and define the bridge interface with `bridge/local` (§3.1). Behaviour does not change.
2. Filter layers, panels, and colour in the app (§5.1 to §5.3).
3. Parsing changes: lines that do not parse (§4). The year is deferred (§4.1).
4. The compressed cache (§6).
5. The remote engine (§7).

## 10. Open questions

1. How fast is the conversion to the column format, and the rebuilding of text? The earlier figure of under 100 ms per MB must be almost all conversion. Measure it before step 4, on macOS and on Windows.
2. While a cache is being built on first open, does the user see rows from the raw file as today?
3. How does the cache work for a live ADB stream, which never finishes?
4. When are old caches removed, on disk and in the browser's storage, whose space is limited?
5. Which network transport and sign-in does the remote engine use?
6. What will layers 4 and 5 hold?
