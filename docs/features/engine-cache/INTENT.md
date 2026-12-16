# Engine cache: intent

Logcat logs are structured. They also compress well. So the engine keeps a compressed cache beside each log file. A second open, and each new filter, reads much less from the disk.

## 1. On or off

This section tells when the engine uses the cache.

- The engine works from plain text and from the cache alike.
- The cache is **on by default**. Some machines do not have disk space to spare. Some users do not want extra files beside their logs. So the cache can be turned off. Then the engine reads text.
- If the cache cannot be kept, that is not an error. The engine then reads the file as text.
- **(proposed)** On a network share, operating-system locks are not reliable. On a network share, the engine does not use the cache. It reads text.

## 2. Format

This section tells how the engine stores the cache of one file.

- The engine cuts each file into blocks. A block holds about 1 MB of log. Each block ends at the end of a line.
- **A block holds the lines of one date only.** A new block starts when the date changes. The date changes in two cases:
  - at midnight,
  - at a clock jump. For example, a device logs `01-01` at boot, before its clock is set.
- A line that does not parse has no date. The engine keeps that line in the block where it falls. So the order of the lines stays the same.
- Each block stores its date once, as written. The date is `MM-DD` or `YYYY-MM-DD`. The engine does not guess the year. A timestamp has two parts: the date of its block, then the time of day.
- Each block stores its lines in these columns:
  - the time of day, in milliseconds. It is a signed difference from the line before.
  - PID, TID and tag. Each one is stored as a number that refers to a dictionary of the block.
  - the level. The unknown level marks a line that does not parse. For such a line, its whole text is its message.
  - the length of each line in the source file,
  - the messages, compressed with zstd level 3.
- The engine reads each block alone. So blocks decode in parallel.
- Each block has a summary. A filter can skip a block by using its summary. The filter does not decompress that block. The summary holds the line count, the date and time range, the levels in the block, and the tags in the block.
- Lines a few milliseconds out of order around midnight can switch the date back and forth. This makes a few small blocks. This is acceptable.

## 3. Location

This section tells where the engine puts the cache.

| Platform | Cache folder for a log file named `name` |
|---|---|
| Desktop | `.iv_cache/name/<identity>/`, in the folder of the log file |
| Web | a folder named `name` in the browser private file system (OPFS) |

- `<identity>` is a hash of the identity that the file system gives the file. The hash has 16 hex digits. For a file on disk, or a file picked in a browser, the identity has 4 items:
  - the size,
  - the last-modified time,
  - the first 1,000 bytes,
  - the last 1,000 bytes.
  A file served by a host has the identity that the host gives it.
- When a file changes, it gets a new folder. So a window that still reads the old cache does not break. The identity prevents collisions. It does not detect tampering.
- **(proposed)** If the folder of the log cannot be written, the desktop uses a cache folder beside the program.

## 4. Files of a cache

This section tells what each file in a cache holds.

| File | Holds |
|---|---|
| `blocks.pack` | Every block, one after another. The engine adds only to its end. |
| `journal` | A header, with the identity of the source and the version of the cache format. Then one record for each block. A record gives the position of the block in the pack. It also gives the size, line count, date and summary of the block. Each record has its own checksum. A **sealed** record, as the last record, says that the cache is complete. The engine adds only to its end. |
| `writer.lock` | Held by the engine that writes the cache |

- A reader reads the journal once, when the cache is opened. After that, the reader reads only the records added to it.
- The engine uses the journal to read any block from the pack, at its offset.
- A crash leaves at most one torn (partly written) last record. The checksum of that record fails. The engine ignores it. The cache continues from the last good block.
- One pack for each source file is enough, because source files are about 100 MB. A long stream makes its pack grow.

## 5. Opening and building

This section tells what the engine does when the user opens files.

- When the user opens files, the engine checks the cache of each file first. While the check takes long, the app shows a dialog. The check must take **less than 5 s for 20 GB**. The check reads the journal. It compares the identity of the source and the version of the format. It never reads the blocks.
- With a sealed cache, the rows come from the cache.
- Without a sealed cache, or while the cache is built, **rows are shown up to the newest block in the cache, and no further**. The engine parses, encodes and writes each block. Only after that, the engine adds the block to the shown rows. The progress of the load is the progress of the build.
- An unsealed cache whose writer stopped continues from its last good block. The engine does not build it again from the start.

## 6. Streams

This section tells how the engine caches a stream.

- A stream is written to its file. The engine also caches the stream as it arrives. The cache is beside that file.
- A block goes to the cache when it reaches 1 MB, or when the date changes. Lines that do not parse do not end a block.
- The **open tail** is the lines that are not in a block yet. The engine reads the open tail from the file of the stream. Filters and search cover the open tail in the same way as the cached blocks. When the open tail becomes a block, the block comes from the cache.
- The journal grows one block at a time. The journal is sealed when the stream ends.

## 7. Locks and several engines

This section tells how several engines share one cache. Two engines, in two windows or two tabs, can open the same source file.

- The engine that builds a cache, or adds to it, holds `writer.lock`. The lock is an operating-system lock. It ends when its holder stops or crashes. The lock uses one of these:
  - `flock` on macOS and Linux,
  - a file handle opened without sharing on Windows,
  - an OPFS sync access handle in the browser. This handle is exclusive across tabs.
- **While another engine holds the lock, an engine must not write to that cache.** An engine without the lock follows the cache as it grows. It reads the new records of the journal. It also reads the blocks that those records point to.
- A `writer.lock` that is not held belongs to a writer that stopped. The next engine takes the lock. Then it continues the cache.
- A sealed cache never changes. So the engine reads it without a lock.

## 8. Removal

This section tells when the engine removes a cache.

- The engine removes a cache only:
  - when the user asks for it. The UI for that is later work.
  - when its source file changed. The cache is then no longer valid.
- An old cache that another engine still writes is left alone. The engine removes it at a later open.
- In the browser, the app removes the caches that no tab holds when it starts. Browsers do not reliably run code when a tab closes.
- A global list of caches is later work. The list goes in a central store. That store is also used for user preferences.

## 9. Targets

This section lists the targets for the cache.

| Item | Target |
|---|---|
| Cache size | about 1:20 of the log |
| Building the cache | close to the read speed of the disk |
| Filtering 20 GB again with a complete cache | a few seconds, without the disk once the cache is in memory |
| First rows visible after opening, with or without a cache | less than 1 s |
| The cache check for 20 GB | less than 5 s |
