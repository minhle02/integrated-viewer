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

- **Search matches the row as the user sees it**, not the line as written in the file (decided 2026-12-07). It is a convenience for finding rows, not an exact match of file lines.
  - The row's fields are joined by one space, in the order of the table: `2026-11-29 00:00:00.001 16320 16329 I WindowManager …`. There is no `:` after the tag, and no padding.
  - A row that is not logcat is its message.
  - The line number column is not part of it (confirmed 2026-12-07).
- **Copy gives a logcat line**, rebuilt from the fields in logcat's own `threadtime` layout: `date time  PID  TID L TAG     : message`. PID and TID are right-aligned to 5 characters, and the tag is padded to 8, then `: `. A line that is not logcat is its text. It is a real logcat line, but not necessarily the file's exact bytes. On both emulator dumps measured (§8), every line rebuilt byte for byte.
- This replaces "matched against the line as written in the file" in [../INTENT.md §5.3](../INTENT.md#53-search). A pattern copied from the file, such as `WindowManager: Start`, no longer matches; `WindowManager Start` does.
- Both pipelines, text and cache, build the searched row the same way, from the line's fields.
- The exact original line can always be read again while its source file exists, because the cache stores each line's byte position in the file.

## 6. The cache

The engine works from plain text and from the cache alike (decided 2026-12-07). Some machines cannot spare the disk space, and some users do not want files added beside their logs. So the cache can be switched off, and then the engine reads text as it does today. The cache is **on by default**. The setting to switch it off is later UI work, not part of phase 4.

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
| Desktop | `.iv_cache/name/<identity>/`, in the folder that holds the log file |
| Web | `.iv_cache/name/<identity>/`, in the browser's private file system (OPFS) |
| A stream | `.iv_cache/` beside its temporary file, laid out the same way |

- `<identity>` is a 16-hex-digit hash of the identity the file system gives the source. For a file on disk or picked in a browser, that is its size, last-modified time, first 1,000 bytes and last 1,000 bytes; for a capture, its name; for a file served by a host (phase 5), whatever the host says. A file that changes gets a new folder, so a window still reading the old cache is never broken. It avoids collisions; it does not detect tampering.
- **(proposed)** If the log's folder cannot be written to, the desktop falls back to a cache folder beside the program.

### 6.3 Files of a cache

Each cache folder holds three files. They replace the `blob-<number>.data` files and the `done.lock` of USER-INTENT.md (decided 2026-12-07).

| File | Holds |
|---|---|
| `blocks.pack` | Every block, one after another. Only ever appended to. |
| `journal` | A header (source identity, cache format version), then one record per block: where it is in the pack, its size, line count, date and summary. Each record carries its own checksum. A last **sealed** record says the cache is complete. Only ever appended to. |
| `writer.lock` | Held by whoever writes the cache (§6.6). |

- A reader reads the journal once, at open. From then on it only reads what is appended to it.
- From the journal, any block can be read directly from the pack, at its offset.
- A crash leaves at most a torn last record. It fails its checksum and is ignored, and the cache resumes from the last good block.
- Reading the journal of 20 GB of logs (about 20,000 records) takes well under a second.
- One pack per source file is enough: source files are about 100 MB. A long stream simply grows its pack.

### 6.4 Opening and building

- On opening a file, the app shows a loading popup while the engine checks the cache. The check must take **under 5 s for 20 GB**. It reads the journal and compares the source's identity and the format version; it never reads the blocks.
- With a sealed cache, rows come from the cache.
- Without one, or while it is being built (first open, or after the file changed), **rows are shown up to the latest block in the cache, and no further**. Each block is parsed, encoded and written, and only then added to what is shown. The load's progress is the build's progress.
- An unsealed cache whose writer is gone is resumed from its last good block, not built again from the start.

### 6.5 Streams

- A stream is written to its temporary text file as today, and is also cached as it arrives, beside that file (§6.2).
- A block is written to the cache when it reaches 1 MB, or when the date changes. Lines that are not logcat stay inline (§6.1); they do not end a block.
- The **open tail**, the lines not in a block yet, is read from the temporary text file. Filters and search cover it as well as the cached blocks. When the tail becomes a block, it is served from the cache.
- The journal is appended to block by block. It is sealed when the stream ends.

### 6.6 Locks and several engines

Two engines, in two windows or two tabs, may open the same source file.

- Whoever builds or appends to a cache holds `writer.lock`. The lock is an operating-system lock, so it is released when its holder exits or crashes:
  - `flock` on macOS and Linux;
  - an exclusive file handle on Windows;
  - an OPFS sync access handle in the browser, which is exclusive across tabs.
- **While another engine holds the lock, an engine must not write anything to that cache** (decided 2026-12-07). It follows the cache as it grows: it reads the journal's new records and the blocks they point to.
- A `writer.lock` file that exists but is not held belongs to a writer that is gone. The next engine takes the lock and resumes the cache.
- A sealed cache never changes, so it is read without any lock.
- **(proposed)** On a network share, OS locks are unreliable. There the cache is not used, and the engine reads text.

### 6.7 Removal

Only the cache of the file that is open is handled. A global registry of caches, in a central store also used for user preferences, is later work and not part of phase 4 (decided 2026-12-07).

- A cache is removed only:
  - when the user asks to remove it (the UI for that is later work);
  - when its source file has changed, so the cache is no longer valid.
- An old cache that another engine still has open is left, and removed at a later open.
- In the browser, caches are removed when the app closes. Browsers do not reliably run code when a tab closes, so leftovers are also removed at the next start, as old stream files are pruned today.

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

Measured with the block format prototype ([../../bench/proto/CacheProto.cpp](../../bench/proto/CacheProto.cpp)). Each block has three frames, each compressed with zstd level 3: metadata, filter columns and messages. Results on one Apple Silicon core, on 2026-12-07:

| Log | Ratio (whole text in zstd) | Parse | Encode | Build (parse + encode) | Decode columns | Decode and rebuild lines |
|---|---|---|---|---|---|---|
| AAOS emulator, 29.5 MiB, 33 blocks | 1:22.50 (1:16.93) | 2,925 MiB/s | 1,446 MiB/s | 968 MiB/s | 15,221 MiB/s | 571 MiB/s |
| AAOS emulator, 33.1 MiB, 37 blocks | 1:20.72 (1:16.11) | 2,821 MiB/s | 1,358 MiB/s | 917 MiB/s | 14,494 MiB/s | 560 MiB/s |

- Every line round-trips with the same fields and source offset.
- **Building the cache** runs at about the disk's speed on one core, so a few workers keep up with any disk.
- **Filtering on level, PID, TID or tag** reads only the metadata and column frames, which are about a quarter of what is stored. They decode about 15 times faster than the disk reads text.
- **Rebuilding lines as text** ran at about 560 MiB/s per core with a `std::format` call per line. Written with plain appends instead, it runs at **about 1.7 GiB/s**.
- **Searching rebuilt lines** (2026-12-07, `--search`):
  - **Same hits.** On both emulator dumps (about 400,000 lines), every line rebuilt **byte for byte** as written, so a search of the rebuilt lines finds exactly the lines a search of the file finds. That held for every pattern tried, including patterns on spacing.
  - **Only one case differs:** a file whose spacing is not logcat's own. `scripts/log_gen.py` writes two spaces before a 5-digit PID; logcat writes one. There, only a pattern about that spacing finds other lines. Patterns on content find the same.
  - **Speed:** about 470 to 640 MiB/s per core, decoding included, against about 700 for the text as written. The regular expression is now most of the cost, not the rebuilding. The text path also reads about 20 times more from disk.
  - **The messages frame alone** searches at about 860 MiB/s per core, with no rebuilding at all.
  - **Rows as the table shows them** (§5.4), fields joined by one space, search at about 490 to 555 MiB/s per core, decoding included. That is the same cost as rebuilt lines, about 1.7 times slower than messages alone.
- The Windows run is still to do (§10).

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

1. How fast are the conversion to the column format and the rebuilding of text on Windows? On macOS it has been measured (§8). Run `iv_cache_proto` on the Windows machine.
2. Which network transport and sign-in does the remote engine use?
3. What will layers 4 and 5 hold?

Answered on 2026-12-07: what the user sees while a cache is built (§6.4), streams (§6.5), removal (§6.7), and several engines on one file (§6.6).
