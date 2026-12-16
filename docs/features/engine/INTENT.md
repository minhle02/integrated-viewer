# Engine: intent

The engine reads log files, filters them, searches them, and serves their rows. The app is the engine's caller. This file says what the caller gets. The other `engine-` features say how the engine loads, caches, filters, and searches:

- [engine-loading](../engine-loading/INTENT.md): opening files and parsing their lines.
- [engine-cache](../engine-cache/INTENT.md): the compressed cache beside each log.
- [engine-filters](../engine-filters/INTENT.md): filter layers and panels.
- [engine-search](../engine-search/INTENT.md): search and copied text.

## 1. One interface, wherever the engine runs

This section says how the app talks to the engine.

- The caller uses one interface, `Engine`. It has two calls:
  - `post` sends a request.
  - `drain` takes the waiting events, oldest first.
- No call waits for the engine. The UI thread never waits for a file, a parse, or a search.
- The same interface serves an engine in the same process and an engine on another machine. The app does not know which engine it has.
- An app can run more than one engine at the same time. An engine keeps no mutable static state.
- The engine has no UI dependency. Any front end can use it.

## 2. Requests

This section lists the requests that the caller sends to the engine.

| Request | What it asks |
|---|---|
| `OpenFiles` | Close what is open. Load these files. The files are in time order, oldest first. |
| `CloseSession` | Close what is open. |
| `SetLayer` | Set the filters of one layer. The new filters apply from now on. |
| `FetchRows` | Send rows of a panel, from a row number or from a line. |
| `FetchCopy` | Send the rows of several stretches of a panel. The rows are for copying. |

- The engine never sorts the files. It loads them in the order given.
- The engine follows a file that the caller opens alone, while the file is still being written. It follows the file as it grows. A device stream is one example.
- The engine rejects a request that is wrong in itself. It rejects the request at once, and it says why. After a rejection, nothing changes. The engine rejects:
  - an `OpenFiles` with no files,
  - a `FetchRows` of no rows or of more than 10,000 rows,
  - a `FetchCopy` of no rows or of more than 10,000 rows, or with stretches that are not in order or that overlap,
  - a panel or a layer that does not exist,
  - a layer with a color filter, a pattern that does not compile, an enabled filter with no condition, or a search with an empty pattern.
- For a filter list, the error names the filter that is wrong.

## 3. Events

This section lists the events that the engine sends to the app.

| Event | What it tells |
|---|---|
| `CacheChecking`, `CacheChecked` | The engine checks the cache of each file before it reads the file. Then the engine says how it reads each file. |
| `LoadProgress` | How far the load is. |
| `LoadFinished` | The engine reads all files. The load is done. |
| `PanelProgress` | How many rows a panel has, and how much it checked. |
| `PanelFinished` | A panel checked all that it covers. |
| `RowsReady` | The answer to `FetchRows`. |
| `CopyReady` | The answer to `FetchCopy`. |
| `EngineError`, `PanelError` | Something failed. With a file, the load or the panel continues with the other files. Without a file, it stopped. |

- Events carry copies. An event never points into the memory of the engine.
- Each load has a **run number**, which starts at 1. Each `OpenFiles` and each `CloseSession` starts a new load. A change of filters starts no load. Each event carries its run number. The app can use that number to ignore events of an older load.
- Each panel has a **view number** within its run, which starts at 0. A `SetLayer` that changes what a panel shows gives that panel a higher view number. The app ignores events of an older view.
- The engine keeps only the newest event that the app did not collect. This applies to `LoadProgress`, and to `PanelProgress` for each panel.
- The engine wakes the app when an event arrives and no other event waits.

## 4. Rows

This section says how row numbers work and how row requests wait.

- A **row** is a line that passes the filters of its panel. Row numbers start at 0. They count across all files.
- The engine adds rows only at the end. So a row number means the same line for the whole load.
- A `FetchRows` for a row past the end gives the last page. The reason is that the count of rows grows while the files load.
- A `FetchRows` for a line that is not loaded yet waits. It waits until a row at or after that line is there.
- A newer `FetchRows` for a panel replaces a `FetchRows` that waits. Answers come in the order asked.
- A `FetchCopy` never waits. It leaves out rows that are not there.

## 5. Public and internal code

This section says how the code is split into public and internal parts.

- `include/iv/<module>/` holds only what other modules use. All other code is in `src/`.
- CMake makes `src/` private to its module. So the build rejects use from outside.
- The front-door classes of the engine hide their internals behind a private implementation, called pimpl.
- Small value types are plain structs, without pimpl. The caller uses them often. Rows are one example.
- The rules that match filters are in `core` only. The engine and the app both use these rules. So they always agree on a match.
