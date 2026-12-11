# Phase 2: filter layers, panels and colour in the app — design

**Status:** draft, awaiting review.

Step 2 of [../INTENT.md §9](../INTENT.md#9-order-of-work): filter layers (§5.1), the two panels (§5.2), and colour handled by the app (§5.3). Search still matches the line as written in the file; the rebuilt line (§5.4) comes with the cache in phase 4. The code below is pseudocode: it fixes names and shapes, not every detail.

There is no new UI. While the log is being filtered again, the status line shows the same "Loading, N%" bar it shows today when filters change. So there is no mockup.

## 1. Summary

### 1.1 Why

| | As-is | To-be |
|---|---|---|
| Filter model | A `FilterSet` (list + quick filter) and a separate search, each with its own requests and events | Three numbered layers, set with one request: `SetLayer` |
| Engine pipelines | Two: `Run` loads and filters; `Search` reads again and searches | One: `Run` loads, and one recheck pipeline re-evaluates layers on blocks already loaded |
| Changing the quick filter | Starts a new load: every file is read and indexed again | Rechecks only blocks with lines that pass layer 1, and only those lines |
| Changing the filter list | Starts a new load; a stream is read again from its start | Rechecks every block in place; the load or stream goes on |
| Search after a filter change | Dropped, with its results | Run again on the new rows |
| Search while loading or streaming | Covers the rows there were when Enter was pressed | The same: a snapshot up to the newest line in the log panel at Enter. Lines loaded later are ignored until Enter is pressed again. |
| What a panel is | The log is the run's rows; results belong to a `Search` object | A panel is a view over one layer's bits: log = layer 2, search = layer 3 |
| Event numbering | `run`, plus `search` for searches only | `run`, plus a `view` number for each panel |
| Colour | Engine reports matching colour and positive filters on every row | Rows carry no filter list; the app marks rows it holds |
| Changing a colour filter | Needs Apply, and reads the files again | Takes effect at once, without the engine |

### 1.2 Philosophy

- A layer is a list of positive and negative filters, with the rules of INTENT §5.2.
- An empty layer lets every line through.
- A line passes a layer only if it passed every layer below.
- A layer may end at a line. Lines after it fail the layer, and are never evaluated.
- Search is a stable snapshot. The quick filter is the live view.
- A panel shows the lines that pass its top layer.
- The engine never sees a colour filter.
- A layer is evaluated only on lines that passed the layer below.
- A block with no line left by the layer below is never read for the layers above.
- Changing a layer rebuilds only the panels above it.
- Blocks record which layer versions their bits were computed with.
- A stale result is dropped, never committed.
- The app counts each panel's views as the engine does.
- Colour marks are computed in update functions, never in views.
- Loading files and streams is untouched.

## 2. High-level design

### 2.1 Layers and panels

| Layer | Holds | Panel whose top it is |
|---|---|---|
| `LAYER_FILTERS` (1) | The enabled positive and negative filters of the list | |
| `LAYER_QUICK` (2) | The quick filter, as one positive filter | `PANEL_LOG` |
| `LAYER_SEARCH` (3) | The search, as one positive filter on the whole line | `PANEL_SEARCH` |

Each block keeps one bitset per layer, `passed[k]`: the lines that pass layers 1 to k. When layer k is empty, `passed[k]` is the same shared bitset as `passed[k-1]`, so it costs no memory.

### 2.2 Changing the quick filter, after the load

```mermaid
sequenceDiagram
    participant App as App (Filters, Log)
    participant Eng as Engine (Run)
    participant RC as Recheck tasks
    participant Disk as Files

    App->>Eng: SetLayer(QUICK, filters)
    App->>App: views[LOG]++, views[SEARCH]++, log RowsReload, search restarted
    Eng->>Eng: layer version++, new log and search panels (view++)
    Note over Eng: every block is now stale from layer 2
    Eng->>Eng: block with no layer-1 line: bits computed without reading
    Eng->>RC: block with layer-1 lines: read and evaluate layers 2 and 3
    RC->>Disk: read block
    RC-->>Eng: BlockRechecked(index, bits)
    Eng->>Eng: versions still current? commit, add to panels in order
    Eng-->>App: PanelProgress(LOG), PanelProgress(SEARCH)
    Eng-->>App: PanelFinished(LOG), PanelFinished(SEARCH)
```

### 2.3 Searching while the files load

```mermaid
sequenceDiagram
    participant App as App (Search)
    participant Eng as Engine (Run)
    participant PT as Parse tasks
    participant RC as Recheck tasks

    App->>Eng: SetLayer(SEARCH, filters, LAYER_EXTENT_SHOWN)
    Eng->>Eng: limit = line after the last block the log panel has taken
    Eng->>Eng: layer 3 version++, new search panel
    Note over Eng: blocks before the limit are stale from layer 3
    Eng->>RC: recheck those blocks, layer 3 only, lines before the limit
    PT-->>Eng: BlockParsed (later blocks: layer 3 empty, nothing evaluated)
    RC-->>Eng: BlockRechecked
    Eng->>Eng: search panel takes blocks in order, up to the limit
    Eng-->>App: PanelProgress(SEARCH) ... PanelFinished(SEARCH) at the limit
    Note over App,Eng: the load goes on, the search panel does not move
    App->>Eng: Enter again: SetLayer(SEARCH, filters, LAYER_EXTENT_SHOWN)
    Note over Eng: a new limit, a new view: it catches up
```

The same holds for a stream. A filter change keeps the search's limit: the search is run again over the same lines, under the new filters. A block posted for parsing before the change comes back stale, and the recheck pipeline treats it like any other stale block.

### 2.4 Changing a colour filter

```mermaid
sequenceDiagram
    participant User
    participant App as App (AppUpdate)
    participant View as RowSource

    User->>App: FilterChanged(colour filter)
    App->>App: mark rules changed?
    App->>App: RowMarks of held rows, for log and search lists
    View->>App: reads marks of rows on screen
    Note over App: no request to the engine
```

## 3. Low-level design

### 3.1 Core and api

```mermaid
classDiagram
    class Predicate {
        +LevelMask levels
        +optional~TextMatch~ pid
        +optional~TextMatch~ tid
        +optional~TextMatch~ tag
        +optional~TextMatch~ message
        +optional~TextMatch~ line
    }
    class FilterEvaluator {
        +create(span~Filter~)$ expected
        +isVisible(LogLine) bool
    }
    class FilterMarker {
        +create(span~Filter~)$ expected
        +matching(LogLine) vector~FilterId~
    }
    class SetLayer {
        +Layer layer
        +vector~Filter~ filters
        +LayerExtent extent
    }
    class PanelProgress {
        +run
        +Panel panel
        +view
        +rowCount
        +linesChecked
        +linesToCheck
    }
    FilterEvaluator ..> Predicate
    FilterMarker ..> Predicate
```

| Type | Change |
|---|---|
| `Layer` (core, `Filter.h`) | New enum: `LAYER_FILTERS`, `LAYER_QUICK`, `LAYER_SEARCH`, `LAYER_MAX`. Layers 4 and 5 are added when needed. |
| `Predicate` | New field `line`: a pattern on the whole line, as written, without its line ending |
| `LogLine` | New field `text`: the whole line. Set by `LogLineParser`. |
| `FilterEvaluator` | Takes one layer's filters. Loses the quick filter and `matchingFilters`. |
| `FilterMarker` (core, new) | Says which of its filters match a line, in their order. Takes the `matchingFilters` code out of `FilterEvaluator`. |
| `FilterSet` | Unchanged: the user's whole set (list + quick), used by the app only |
| `Panel` (api, new) | `PANEL_LOG`, `PANEL_SEARCH`, `PANEL_MAX`; `Panels::topLayer(panel)` |
| `LayerExtent` (api, new) | `LAYER_EXTENT_ALL`: the layer covers every line, now and later. `LAYER_EXTENT_SHOWN`: it covers the lines the log panel has when the engine takes the request, and no later ones. |
| Requests | `SetFilters`, `StartSearch`, `ClearSearch`, `FetchResults` → `SetLayer`. `FetchRows` and `FetchCopy` take a `Panel`; `CopySource` goes. |
| Events | `RowCountChanged`, `SearchProgress` → `PanelProgress`. `SearchFinished` → `PanelFinished`. `SearchError` → `PanelError`. `ResultsReady` → `RowsReady` with a panel. Each carries `panel` and `view`. `LoadProgress`, `LoadFinished`, `EngineError`, `CopyReady`, `DeviceList` and `StreamChanged` are unchanged. |
| `Row` | Loses `matchingFilters` |

Rules of `SetLayer`, checked by `InputManager`:
- the layer is below `LAYER_MAX`;
- no filter is `FILTER_KIND_COLOR`;
- every enabled filter has a condition, and the set compiles, as today.

The app sends `LAYER_EXTENT_ALL` for layers 1 and 2, and `LAYER_EXTENT_SHOWN` for the search. The engine turns `SHOWN` into a line number, the **limit**: the line after the last block the log panel has taken. It resolves it, not the app, because the app's counts always trail the engine by the events still on their way. The app does not know the line number where the log panel ends anyway. A limit is kept when a lower layer changes, so a filter change searches the same lines again under the new filters.

Each `SetLayer` the engine takes adds 1 to the view number of every panel whose top layer is at or above it. This happens even with nothing open. `OpenFiles`, `CloseSession` and `StartStream` start a new run, and views start again at 0. Layer filters are kept across runs, as filters are today.

### 3.2 Engine

```mermaid
classDiagram
    class Run {
        -shared_ptr~LayerSet~ m_layers
        -vector~LayeredBlock~ m_blocks
        -array~Panel~ m_panels
        -size_t m_recheckNext
        +setLayer(SetLayer)
        +fetch(FetchRows)
        +copy(FetchCopy)
        +on(BlockParsed)
        +on(BlockRechecked)
    }
    class LayerSet {
        +array filters
        +array versions
        +array limits
    }
    class LayeredBlock {
        +BlockPosition position
        +uint64_t byteCount
        +uint64_t fileSize
        +shared_ptr~LineIndex~ lines
        +array passed
        +array versions
    }
    class Panel {
        +uint64_t view
        +RowView rows
        +size_t added
        +uint64_t linesChecked
        +uint64_t linesToCheck
    }
    class BlockProcessor {
        +index(position, bytes)$ LayeredBlock
        +evaluate(block, bytes, from, evaluators)$ array
    }
    class RecheckReadTask
    class RecheckTask
    class ParseTask

    Run *-- Panel
    Run o-- LayeredBlock
    Run --> LayerSet
    Run ..> RecheckReadTask : posts
    Run ..> ParseTask : posts
    RecheckReadTask ..> RecheckTask : result posts
    RecheckTask ..> BlockProcessor
    ParseTask ..> BlockProcessor
```

| Class | Role |
|---|---|
| `LayerSet` (new) | The filters of each layer, their version numbers, and each layer's limit (`UINT64_MAX` for none). Never changes; replaced on `SetLayer`. Shared with tasks. |
| `LayeredBlock` (new) | A loaded block: where it is, its line index, `passed[k]` per layer, and the `LayerSet` versions they were computed with. Never changes; replaced when rechecked. |
| `FilteredBlock` | Unchanged role (what `RowMap` holds), but `visibleBits` becomes `std::shared_ptr<const std::vector<uint64_t>> visible`, so a panel shares a block's bits instead of copying them |
| `Panel` (new) | A view of the run: view number, its `RowView`, how many blocks it has taken, and progress counts |
| `Run` | Loads as today. Holds the committed blocks, the layers, both panels, and the recheck pipeline |
| `BlockProcessor` | `filterBlock` → `index` (line index only) and `evaluate` (layers from k up, on lines set in `passed[k-1]`). `searchBlock` goes. `readRows` no longer marks filters. |
| `BlockRereader` | `SearchReader`, renamed: reads a block of a loaded file again |
| `RecheckReadTask`, `RecheckTask` | Replace `SearchReadTask` and `MatchTask`: read a stale block, then evaluate its stale layers |
| `ReadBuffer` | Caches one compiled `FilterEvaluator` per layer, with the version it was compiled from. `SearchBuffer` goes: rechecks use `ReadBuffer`. |
| `RowReader` | No longer takes filters |
| `Search`, `SearchPlan`, `SearchTasks` | Removed |

## 4. Pseudocode

### 4.1 Core

```cpp
// Filter.h
enum Layer : uint8_t { LAYER_FILTERS = 0, LAYER_QUICK, LAYER_SEARCH, LAYER_MAX };

// FilterEvaluator: one layer. Same rules as today: a negative match hides the
// line; if there are positives, one must match. Disabled filters take no part.
static std::expected<FilterEvaluator, FilterError> create(
    std::span<const Filter> i_layer);
bool isVisible(const LogLine& i_line);  // fields now include line.text

// FilterMarker: which of its filters match, in order. Kinds do not matter.
static std::expected<FilterMarker, FilterError> create(
    std::span<const Filter> i_filters);
std::vector<FilterId> matching(const LogLine& i_line);
```

### 4.2 Engine: setting a layer

```cpp
// Session::handleRequest
SetLayer: limit = extent == LAYER_EXTENT_SHOWN ? m_run->shownEnd() : UINT64_MAX;
          m_layers = m_layers.with(layer, filters, limit); // version + 1
          m_run->setLayer(m_layers);

// The line after the last block the log panel has taken, counted across files.
uint64_t Run::shownEnd() const;

void Run::setLayer(std::shared_ptr<const LayerSet> i_layers) {
  const Layer changed = lowest layer whose version differs from m_layers;
  m_layers = i_layers;
  for (Panel& panel : m_panels) {
    if (Panels::topLayer(panel) >= changed) {
      panel.detach();                                  // its events stop
      panel = Panel{panel.view + 1, new RowView(...)}; // starts empty
      publish PanelProgress{run, panel, view, 0, 0, linesToCheck(panel)};
    }
  }
  m_recheckNext = 0;     // look at every block again
  recheckNext();
  advancePanels();
}
```

### 4.3 Engine: blocks and panels

```cpp
// A block is current for layer k if its versions of layers 0..k match m_layers.
Layer firstStale(const LayeredBlock& b) -> lowest k with b.versions[k] != m_layers.versions[k], or LAYER_MAX

void Run::on(BlockParsed r) {        // as today, then:
  commit in number order into m_blocks;  // as m_view.add today
  recheckNext();
  advancePanels();
}

void Run::recheckNext() {
  while (free recheck buffer && m_recheckNext < m_blocks.size()) {
    const auto& block = m_blocks[m_recheckNext];
    const Layer from = firstStale(*block);
    if (from == LAYER_MAX) { ++m_recheckNext; continue; }
    if (no bit set in passed[from - 1] || layers from.. are all empty ||
        the block starts at or after the limit of every layer from..) {
      // nothing to read: the layers above share the bits below
      m_blocks[m_recheckNext] = block->withSharedBits(from, m_layers);
      ++m_recheckNext; continue;
    }
    post RecheckReadTask(m_recheckNext, block, m_layers, buffer);
    ++m_recheckNext;
  }
}

void Run::on(BlockRechecked r) {
  if (r.layers->versions != m_layers->versions for layers >= r.from) {
    // a newer SetLayer came meanwhile: drop it; the scan will come back
  } else {
    m_blocks[r.index] = r.block;
  }
  return the buffer; recheckNext(); advancePanels();
}

void Run::advancePanels() {
  for (Panel& panel : m_panels) {
    const Layer top = Panels::topLayer(panel);
    // A panel takes no block that starts at or after its top layer's limit.
    while (panel.added < m_blocks.size() &&
           m_blocks[panel.added] starts before m_layers->limits[top] &&
           firstStale(*m_blocks[panel.added]) > top) {
      panel.rows.add(FilteredBlock::of(*m_blocks[panel.added], top));
      panel.linesChecked += lines of passed[top - 1] in that block;
      ++panel.added;
      publish PanelProgress{run, panel, view, rowCount, linesChecked, linesToCheck};
    }
    // Done once nothing more can come: the load is over, or the limit is reached.
    if (!panel.finished &&
        ((panel.added == m_blocks.size() && load is complete) ||
         every block before the limit has been taken)) {
      panel.finished = true;
      publish PanelFinished{run, panel, view};
    }
    fetchNext(panel);   // a waiting fetch may now be served
  }
}
```

`ParseTask` gets the `LayerSet` current when it is posted, and evaluates all three layers. `BlockProcessor::evaluate` treats a line at or after a layer's limit as failing that layer, without evaluating it. A block that starts after the search's limit therefore costs nothing for layer 3. A limit is a line number counted across files, as `Row::lineNumber` is. A recheck that cannot read its block marks its stale layers as having no rows, and publishes `PanelError` for each panel being rebuilt. This is what `Search` does today.

### 4.4 App: filters and search

```cpp
// FilterLayers (app, new): the user's set as layers.
static std::vector<Filter> filtersLayer(const FilterSet&);  // enabled, not colour
static std::vector<Filter> quickLayer(const Predicate&);    // {} or one positive
static std::vector<Filter> searchLayer(const TextMatch&);   // one positive on .line

// FiltersOut
struct FiltersSubmitted { Layer layer; std::vector<Filter> filters; };
// FiltersApplying remembers which layer and the FilterSet it makes applied.

// Apply/Enter on the list  -> FiltersSubmitted{LAYER_FILTERS, filtersLayer(set)}
// Quick apply, level, clear -> FiltersSubmitted{LAYER_QUICK, quickLayer(quick)}
// List and quick send LAYER_EXTENT_ALL.
// Search Enter             -> SetLayer{LAYER_SEARCH, searchLayer(pattern),
//                                      LAYER_EXTENT_SHOWN}
//   Enter again with the same pattern catches up: a new limit, a new view.
// Search clear             -> SetLayer{LAYER_SEARCH, {}, LAYER_EXTENT_ALL}

// AppUpdate::onReply, filters origin, accepted:
//   for each panel whose top >= the layer: ++views[panel]
//   log: RowsReload (keep place), building = {0, 0}
//   search, if not idle: SearchRestarted (clear results, phase Starting)
//   copy dropped for both; bookmarks: BookmarksFiltered(applied)
// No new run, no FilesReloading, no StreamReloading.

// AppUpdate::onEvent: drop if run < state.run, or, for a panel event,
// view < state.views[panel]. Route by panel:
//   PanelProgress(LOG)    -> RowsCounted, log.building
//   PanelProgress(SEARCH) -> SearchProgressed
//   PanelFinished(LOG)    -> log.building = nullopt
//   PanelFinished(SEARCH) -> SearchEnded
//   PanelError(LOG)       -> FilesErrored;  PanelError(SEARCH) -> SearchErrored
//   RowsReady(panel)      -> marks = RowMarks::of(state.marking, rows); then
//                            RowsArrived{..., marks} to log or results
```

Clearing the search on a filter change, instead of running it again, is an app choice. The engine stays the same. If a setting asks for it, the app sends `SetLayer{LAYER_SEARCH, {}}` **before** the filter layer, and puts the search back to idle (`SearchReset`) instead of `SearchRestarted`. Sent in that order, the recheck has no search to run. The default is to run the search again. The setting itself is UI work, with its own mockup, and is not part of this phase.

### 4.5 App: colour marks

```cpp
// RowMarks (app/rows, new)
struct MarkRules {          // compared to tell whether marks must be redone
  std::vector<Filter> filters;  // enabled colour filters of items, then the
};                              // positive filters of applied, in set order
static MarkRules rulesOf(const FiltersState&);
// Compiles a FilterMarker once per call, parses each row's line.
static std::vector<std::vector<FilterId>> of(const MarkRules&, std::span<const Row>);

// RowListState: std::vector<std::vector<FilterId>> marks;  // one per held row
// RowsArrived gets marks; RowListUpdate keeps them beside held, as it keeps held.
// New RowListMsg RowsMarked{marks}: replaces the marks of the held rows.

// AppUpdate, after any message to filters:
if (RowMarks::rulesOf(state.filters) != state.marking) {
  state.marking = RowMarks::rulesOf(state.filters);
  toLog(RowsMarked{RowMarks::of(state.marking, state.log.rows.held)});
  toSearch(SearchRows{RowsMarked{RowMarks::of(state.marking, state.search.results.held)}});
}

// RowSource::style: RowColor::of(m_filters, RowList::marksAt(m_list, row))
```

Compiling a `FilterMarker` costs about as much as compiling a filter set. That happens once per fetch answer and once per filter edit, never per frame. `BookmarksUpdate` already compiles filters per update.

### 4.6 Status line

The status line shows one "Loading, N%" bar, whose N `LoadBar` of the app gives. While the files load it is the share of them loaded. While `log.building` is set it is `linesChecked / linesToCheck`. While both, it is the product, so that new filters start the bar again also during a load. Text, bar and place are the same as today's reload.

## 5. Files to change

The work is in two steps. Each step builds, passes every test, and can be committed alone.

### Step A: colour moves to the app

| File | Change |
|---|---|
| `modules/logcat/core/include/iv/logcat/core/FilterMarker.h`, `src/FilterMarker.cpp` (new) | §4.1; the code of `FilterEvaluator::matchingFilters` moves here |
| `core/…/FilterEvaluator.h`, `src/FilterEvaluator.cpp` | Remove `matchingFilters`, `m_matching`, `m_matchingRules`. Colour filters are ignored. |
| `core/CMakeLists.txt` | Add `src/FilterMarker.cpp` |
| `api/…/Row.h` | Remove `matchingFilters` |
| `engine/src/BlockProcessor.*`, `RowReader.*` | `readRows` no longer marks; `RowReader` no longer takes filters |
| `engine/src/InputManager.cpp` | Reject `FILTER_KIND_COLOR` in a set |
| `app/…/filters/FilterChanges.*` | `setOf` leaves colour filters out; `listNeedsReading` ignores them entirely |
| `app/…/rows/RowMarks.h`, `src/rows/RowMarks.cpp` (new) | §4.5 |
| `app/…/rows/RowListState.h`, `RowListMsg.h`, `src/rows/RowListUpdate.cpp`, `RowList.*` | `marks`, `RowsArrived::marks`, `RowsMarked`, `RowList::marksAt` |
| `app/…/AppState.h`, `src/AppUpdate.cpp` | `marking`; marks on `RowsReady` and `ResultsReady`; re-mark after filter messages |
| `ui/src/RowSource.cpp` | Read marks from the list |
| `apps/cli/Report.cpp` | Marks printed rows with a `FilterMarker` built from its filters; output unchanged |
| Tests | `FilterMarkerTest` (new, from the `matchingFilters` cases of `FilterEvaluatorTest`); `RowMarksTest` (new); `RowListUpdateTest`, `AppUpdateTest`, `FiltersUpdateTest`; engine tests drop `matchingFilters` checks; `InputManagerTest` rejects colour |

### Step B: layers and panels

| File | Change |
|---|---|
| `core/…/Filter.h` | `Layer`; `Predicate::line` |
| `core/…/LogLine.h`, `src/LogLineParser.cpp` | `LogLine::text` |
| `core/…/FilterEvaluator.*` | `create(std::span<const Filter>)`; quick filter removed; `line` is a fifth field |
| `api/…/Panel.h` (new) | `Panel`, `Panels::topLayer` |
| `api/…/Request.h` | `SetLayer`; `FetchRows::panel`; `FetchCopy::from` is a `Panel`; remove `SetFilters`, `StartSearch`, `ClearSearch`, `FetchResults`, `CopySource` |
| `api/…/Event.h` | `PanelProgress`, `PanelFinished`, `PanelError`; `RowsReady` gets `panel` and `view`; remove `RowCountChanged`, `SearchProgress`, `SearchFinished`, `ResultsReady`, `SearchError` |
| `engine/src/LayerSet.h`, `LayeredBlock.h`, `Panel.h` (new) | §3.2 |
| `engine/src/FilteredBlock.h` | `visible` as shared bits; `FilteredBlock::of(LayeredBlock, Layer)` |
| `engine/src/BlockProcessor.*` | `index` and `evaluate`; remove `filterBlock`, `searchBlock` |
| `engine/src/Run.*` | §4.2–4.3: blocks, panels, recheck; `search`, `clearSearch`, `fetchResults` go |
| `engine/src/RunTasks.*` | `ParseTask` takes a `LayerSet`; new `RecheckReadTask`, `RecheckTask` |
| `engine/src/WorkerResult.h` | `RecheckRead`, `RecheckReadFailed`, `BlockRechecked`; `RowsRead` for both panels; search results removed |
| `engine/src/SearchReader.*` → `BlockRereader.*` | Renamed |
| `engine/src/ReadBuffer.h` | Per-layer compiled evaluators with versions; `SearchBuffer` removed |
| `engine/src/RowMap.*`, `RowView.*`, `RowReader.*` | Shared `visible` bits |
| `engine/src/Search.*`, `SearchTasks.*` | Removed |
| `engine/src/Session.*` | Keeps a `LayerSet` across runs; routes `SetLayer` |
| `engine/src/InputManager.*` | Checks `SetLayer` (§3.1) |
| `engine/CMakeLists.txt` | Sources above |
| `app/…/filters/FilterLayers.*` (new) | §4.4 |
| `app/…/filters/FiltersOut.h`, `FiltersState.h`, `src/filters/FiltersUpdate.cpp` | `FiltersSubmitted{layer, filters}`; `FiltersApplying` keeps the layer |
| `app/…/search/SearchMsg.h`, `SearchOut.h`, `src/search/SearchUpdate.cpp` | `SearchRestarted`; outs send `SetLayer` |
| `app/…/log/LogState.h` | `building` |
| `app/…/AppState.h` | `views` replaces `searchNumber` |
| `app/…/Cmd.h`, `AppMsg.h`, `src/LogcatEffects.cpp` | `startsLoad` and `startedLoad` go: only `SetFilters` used them |
| `app/…/files/FilesMsg.h`, `src/files/FilesUpdate.cpp` | `FilesReloading` goes |
| `app/…/stream/StreamMsg.h`, `src/stream/StreamUpdate.cpp` | `StreamReloading` goes |
| `app/…/copy/*` | `CopySource` → `Panel` |
| `app/…/bookmarks/*`, `src/bookmarks/BookmarksUpdate.cpp` | Visible = passes layer 1 and layer 2, each with its own `FilterEvaluator` |
| `app/src/AppUpdate.cpp` | §4.4 |
| `ui/src/StatusLine.cpp` | §4.6 |
| `ui/src/*` using `CopySource` or `FetchResults` | Use `Panel` |
| `apps/cli/Report.*`, `Main.cpp`, `bench/LoadBench.cpp` | `SetLayer` for filters, quick and search; `FetchRows{PANEL_SEARCH}` for results; new event names |
| `tests/…` | §6 |
| `docs/INTENT.md` | §5.2 and §5.3: the behaviour changes of §1.1 |
| `docs/DESIGN.md` | Engine section: `Run` with panels and rechecks; `Search` gone |

## 6. Verification

Unit tests use the existing fakes: `MemoryFileSystem`, `ManualExecutor`, `FakeDevices`, `SessionHarness`. To count reads, `MemoryFileSystem` gains a read counter if it has none.

### 6.1 Core

| Test | Checks |
|---|---|
| `FilterEvaluatorTest` | One layer: negatives hide, positives keep, empty passes all; `line` field matches the whole line; existing random agreement test kept, per layer |
| `FilterMarkerTest` | The `matchingFilters` cases, moved; order follows the set |
| `LogLineParserTest` | `text` is the whole line without `\r` |

### 6.2 Engine

| Test | Checks |
|---|---|
| Quick change rereads only layer-1 blocks | 3 blocks, one with no line passing layer 1: changing the quick filter reads 2 blocks, not 3 |
| Quick change does not start a run | No `LoadProgress` of a new run; `run` unchanged; log `view` is 1 |
| Search survives a filter change | Search, then change layer 1: search panel rebuilt (view + 1) with the hits among the new rows |
| Search is a snapshot while loading | Search after block 1 of 3 is in the log panel: results hold only hits of block 1, `PanelFinished(SEARCH)` comes while the load goes on, and blocks 2 and 3 are never searched |
| Searching again catches up | After the load, the same search again: results hold hits of all 3 blocks, under a new view |
| A filter change keeps the limit | Snapshot search, then change layer 1: the search is redone over block 1 only |
| A stream search is a snapshot | Search during a stream: results stop at the limit while lines keep arriving |
| Stale recheck is dropped | `ManualExecutor`: change the quick filter twice before rechecks run; only the second's rows appear |
| A block parsed with old layers is rechecked | Change a layer while a parse task waits; that block ends up current |
| Empty layers share bits | With layers 2 and 3 empty, `passed[2]` is the same pointer as `passed[0]` |
| Colour filter refused | `SetLayer` with a colour filter returns a `RequestError` |
| Stream goes on through a filter change | Change layer 1 while streaming: no new run; the stream's lines keep arriving |
| Existing Session tests | Same checks, through the new requests and events |

### 6.3 App

| Test | Checks |
|---|---|
| `FiltersUpdateTest` | List apply sends layer 1; quick apply, level and clear send layer 2; colour-only edits send nothing |
| `SearchUpdateTest` | `SearchRestarted` clears results and keeps the pattern; idle stays idle |
| `AppUpdateTest` | Views counted per panel; stale panel events dropped; filter reply does not start a run; marks redone on a colour edit, not on a list reorder |
| `RowMarksTest`, `RowListUpdateTest` | Marks follow held rows through arrivals and scrolling |
| `BookmarksUpdateTest` | Hidden by layer 1 or layer 2, as before |

### 6.4 Whole program

- All four presets as in phase 1 (`macos-debug`, `macos-asan`, `macos-tsan`, `web-release`), and clang-tidy on changed files.
- CLI tests: same output. They now go through `SetLayer`.
- `iv_bench`: load time unchanged. Time a quick filter change on a large file before and after. It should be much faster when layer 1 hides most lines.

### 6.5 By hand (you)

1. Desktop:
   - open several files and apply a filter list, then a quick filter;
   - check that the quick filter change shows "Loading" and finishes faster;
   - search, then change the quick filter: the search results refill;
   - add and edit a colour filter: rows change colour at once, no "Loading";
   - stream from the emulator and change the filters while it runs: it keeps going.
2. Web: the same, in your browser.
