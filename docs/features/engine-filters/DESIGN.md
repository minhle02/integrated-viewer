# Engine filters: design

This document describes how the engine evaluates the layers, keeps the panels, and checks blocks again when a layer changes. The rules are in [INTENT.md](INTENT.md). The search layer has its own speed work, in [engine-search](../engine-search/DESIGN.md).

## 1. Summary

This section gives the main design choices.

| Need | Design |
|---|---|
| One model for the list, the quick filter and the search | Three numbered layers, set with one request: `SetLayer` |
| A change of filters does not stop the load | No new run starts. The committed blocks become stale. A recheck evaluates them again, in place. |
| A change of the quick filter is cheap | The engine evaluates only the lines that passed the filter list. It does not read a block that has no such line. |
| A panel shows its own lines | A panel is a view over the bits of one layer. The log is layer 2. The search is layer 3. |
| Filters on a cached log are fast | The engine evaluates on the columns of a cached block. It makes a line only for the few lines that need one. |
| Colors never read the logs | The engine never sees a color filter. The app marks the rows it holds. |

### 1.1 Philosophy

This subsection lists the rules that the design follows.

- A layer is a list of positive and negative filters. It follows the rules in the intent.
- An empty layer lets every line through.
- A line passes a layer only if it passed every layer below.
- The engine evaluates a layer only on the lines that passed the layer below.
- A block with no line left by the layer below is never read for the layers above.
- A block is a part of a log. The engine reads and keeps each block as one unit.
- A change to a layer starts again only the panels that show it.
- A block records the versions of the layers that its bits come from. A stale block is one that uses an older version. The engine drops a stale result. It never commits one.
- The search is a snapshot. The quick filter is a live view.
- The `FilterEvaluator` class, in `core`, owns the rules of a filter.
- When in doubt, a block may pass.

## 2. High-level design

This section shows how the engine handles each kind of change.

### 2.1 Applying a filter change

This subsection shows what happens when the user applies a filter.

```mermaid
sequenceDiagram
    actor U as User
    participant A as App
    participant E as Engine
    participant W as Thread pool
    participant F as Files or cache

    U->>A: edit a filter, Apply or Enter
    A->>E: SetLayer (the layer, its filters)
    alt wrong in itself, such as a bad pattern
        E-->>A: RequestError
        A->>A: show it, keep the results
    else valid
        A->>A: view + 1 for each panel at or above the layer
        E->>E: new LayerSet, version + 1, new panels (view + 1)
        E-->>A: PanelProgress (0 rows)
        loop each stale block, in order
            alt no line passed the layer below, or the layer does not cover it
                E->>E: the bits are known, nothing is read
            else
                E->>W: RecheckReadTask
                W->>F: read the block again
                W->>W: RecheckTask: evaluate the stale layers
                W-->>E: BlockRechecked
            end
            E->>E: each panel takes the block, in order
            E-->>A: PanelProgress
        end
        E-->>A: PanelFinished
        A->>E: FetchRows (from the line in view)
        E-->>A: RowsReady
    end
```

- No new run starts. A load or a stream continues.
- A block that arrives during the recheck is evaluated with the current layers.
- A block parsed with older layers is checked again, like any stale block.
- A recheck result is dropped when its layers were replaced in the meantime. The scan of the newer layers reaches the block again.

### 2.2 A search during a load

This subsection shows how a search runs while a load continues.

```mermaid
sequenceDiagram
    participant A as App
    participant E as Engine
    participant P as Parse tasks
    participant R as Recheck tasks

    A->>E: SetLayer (SEARCH, pattern, LAYER_EXTENT_SHOWN)
    E->>E: limit = the blocks the log panel has now
    E->>E: version + 1, new search panel
    E->>R: recheck the blocks before the limit, layer 3 only
    P-->>E: BlockParsed (later blocks: layer 3 not evaluated)
    R-->>E: BlockRechecked
    E->>E: the search panel takes blocks in order, up to the limit
    E-->>A: PanelProgress (SEARCH) ... PanelFinished (SEARCH) at the limit
    Note over A,E: the load continues, the search panel does not move
    A->>E: Enter again: SetLayer (SEARCH, pattern, LAYER_EXTENT_SHOWN)
    Note over E: a new limit, a new view: the search catches up
```

The same holds for a stream. A change of a lower layer keeps the limit of the search. The search runs again over the same lines, with the new filters.

### 2.3 A change of color, or of the order

This subsection shows that a change of color does not reach the engine.

```mermaid
sequenceDiagram
    actor U as User
    participant A as App
    participant V as Views

    U->>A: change a color, the order, or a color filter
    A->>A: the mark rules changed? Mark the held rows again
    V->>A: read the marks of the rows on screen
    Note over A: no request to the engine
```

## 3. Low-level design

This section names the types and classes, and what each one does.

### 3.1 Core and api

This subsection describes the types in `core` and in the API.

```mermaid
classDiagram
    class Filter {
        +FilterId id
        +FilterKind kind
        +bool enabled
        +Predicate when
    }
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
        +mayPass(span~Filter~, BlockSummary)$ bool
        +isVisible(LogLine) bool
        +evaluate(ColumnSource, alive, bits)
    }
    class FilterMarker {
        +create(span~Filter~)$ expected
        +matching(LogLine) vector~FilterId~
    }
    class BlockSummary {
        <<struct>>
        LevelMask levels
    }
    class SetLayer {
        +Layer layer
        +vector~Filter~ filters
        +LayerExtent extent
    }
    Filter *-- Predicate
    FilterEvaluator ..> Filter
    FilterEvaluator ..> BlockSummary
    FilterMarker ..> Filter
```

| Type | Role |
|---|---|
| `Layer` | The four layers: `LAYER_TIME`, `LAYER_FILTERS`, `LAYER_QUICK`, `LAYER_SEARCH`. See [Filter.h](../../../modules/logcat/core/include/iv/logcat/core/Filter.h). |
| `Predicate::line` | A pattern on the search line: the row as shown, with a `:` after the tag. The search uses this pattern. See [engine-search](../engine-search/DESIGN.md). |
| `FilterEvaluator` | The compiled filters of one layer. `create` fails on a repeated ID or on a pattern that is not valid. Filters that are off do not take part, and neither do color filters. Their patterns are not checked. One thread at a time can use it. See [FilterEvaluator.h](../../../modules/logcat/core/include/iv/logcat/core/FilterEvaluator.h). |
| `FilterEvaluator::mayPass` | It returns false when no line of a block with this summary can pass the layer. It needs no compiled pattern. |
| `FilterMarker` | It reports which of its filters match a line, in their order. The app uses it for colors. |
| `BlockSummary` | It holds what is known about a cached block without a read: the levels that the block has. |
| `Panel` | A panel is a filtered view of the log. Its values are `PANEL_LOG` and `PANEL_SEARCH`. `Panels::topLayer` gives the top layer of each panel. |
| `LayerExtent` | The lines that a layer applies to. `LAYER_EXTENT_ALL` covers every line, now and later. `LAYER_EXTENT_SHOWN` covers the lines that are in the log panel when the engine takes the request. It covers no later lines. |

### 3.2 Engine

This subsection describes the classes that the engine uses.

```mermaid
classDiagram
    class LayerSet {
        <<struct>>
        filters, one list for each layer
        versions
        limits, in blocks
    }
    class LayeredBlock {
        <<struct>>
        position
        lines
        passed, bits for each layer
        counts
        versions
        packed BlockRecord
    }
    class FilteredBlock {
        <<struct>>
        the bits of one layer, shared
    }
    class PanelSet {
        +blockAdded(change)
        +tailReplaced(change)
        +blockRechecked(change)
        +restart(lowestChanged)
        +advance(owner, outlook)
        +fetch(owner, request, outlook)
        +copy(owner, request, outlook)
    }
    class PanelState {
        <<struct>>
        view
        rows RowView
        added
        linesChecked
        linesToCheck
    }
    class Recheck {
        +next(owner)
        +done(BlockRechecked)
        +restart()
        +rewindTo(index)
    }
    class BlockProcessor {
        +rulesOf(layers, block, summary)$ LayerRules
        +evaluate()$ LayeredBlock
    }

    PanelSet *-- PanelState : one for each panel
    PanelState ..> FilteredBlock
    LayeredBlock ..> FilteredBlock : a panel takes the bits of its top layer
    Recheck ..> BlockProcessor
    BlockProcessor ..> LayerSet
```

| Class | Role |
|---|---|
| `LayerSet` | The filters of each layer, a version for each layer, and a limit for each layer. It never changes. A `SetLayer` makes a new one, with the version of the layer one higher. Tasks share it. See [LayerSet.h](../../../modules/logcat/engine/src/LayerSet.h). |
| `LayeredBlock` | A loaded block. It holds which of its lines pass each layer. It never changes after it is published. A recheck makes a new one. See [LayeredBlock.h](../../../modules/logcat/engine/src/LayeredBlock.h). |
| `FilteredBlock` | What a panel keeps of a block: the bits of its top layer. The bits are shared, not copied. |
| `PanelSet`, `PanelState` | The panels of a run. Each panel takes the committed blocks in order. It takes only the blocks that are current for its layers. |
| `Recheck` | The blocks that are stale for newer layers. It reads them one at a time, in order. It has each one evaluated. |
| `BlockProcessor::rulesOf` | For each layer, it says whether the layer covers a block. It uses the limit, and `mayPass` on the summary of a cached block. It also says whether the layer is empty. |
| `RecheckReadTask`, `RecheckTask` | They read a stale block, then evaluate its stale layers. |
| `ReadBuffer` | It keeps one compiled `FilterEvaluator` for each layer, with its version. A filter compiles once for each buffer. |

## 4. Rules

This section gives the rules that the engine follows.

### 4.1 Layers and bits

This subsection describes how each block keeps the bits of its layers.

- Each block keeps one bitset for each layer, `passed[k]`. It marks the lines that pass the layers up to `k`.
- **An empty layer shares the bitset below it.** So it costs no memory. An empty time layer has no bitset at all. The filter list always gives one to the layers above it.
- Every line can pass. This includes a line that does not parse.
- The engine evaluates a layer only on the lines whose bits are set in the layer below.
- A block records the versions it was evaluated with. A block is **stale** from the lowest layer whose version is not the newest (`LayeredBlocks::firstStale`).
- `BuildTask` (a block of text) and `DecodeTask` (a block of a cache) evaluate all layers. They use the `LayerSet` that was current when the engine posted them.
- A filter that is one pattern, and nothing else, only has to answer "does any match?".
- The engine searches the negative filters together. It searches the positive filters together.
- A filter with more conditions checks the level first. Then it checks the PID, TID, tag and message. It stops at the first condition that fails.
- A condition on a field that the line leaves empty does not match.
- A filter with no condition would match every line. So the engine rejects a filter that is on and has no condition.

### 4.2 Rechecks

This subsection describes when the engine checks a block again, and how it reads the block.

- A new `LayerSet` makes every committed block stale. It is stale from the lowest layer that changed (`LayerSets::lowestChanged`).
- **The engine reads stale blocks again, one at a time, in order.** Tasks evaluate them, several at the same time. The engine evaluates only the stale layers, and only on the lines set in the layer below.
- A recheck read has the normal priority. Its evaluation has the low priority, as a load does. So a load and a recheck slow each other down.
- **The engine does not read a block when no line passed the layer below.** It also does not read a block when its stale layers are empty or do not cover it. The bits are then known without the text. The times of a block can also decide the time layer with no read: see the [time filter design](../logcat-time-filter/DESIGN.md).
- So a change of the quick filter reads only the blocks that have lines that pass the filter list.
- When a file cannot be read again, the engine gives one `PanelError` for each file. The remaining blocks of that file count as checked, with no rows.
- When a check cannot run at all, the engine stops the rechecks. It gives a `PanelError` without a file. The rechecks stay stopped until the next `SetLayer`.
- A failed load can still be checked again. Its rows can still be fetched.

### 4.3 Limits and panels

This subsection describes the limits, the views, and how a panel takes blocks.

- The app sends `LAYER_EXTENT_SHOWN` for the search, and `LAYER_EXTENT_ALL` for the other layers.
- The engine turns `LAYER_EXTENT_SHOWN` into a **limit**. The limit is the number of blocks that the log panel has taken, counted from the first block of the run (`Run::shownBlocks`). The engine does this itself, because the counts of the app always come after those of the engine.
- A limit counts blocks, not lines. The reason is that the first line number of a block is not known while blocks are parsed out of order.
- A limit always falls between two blocks.
- The lines of a block at or after the limit of a layer fail that layer. The engine never evaluates them. An empty layer has no limit.
- A change of a lower layer keeps the limit of the search.
- A new `LayerSet` for a new load drops the search and every limit (`LayerSets::forNewLoad`).
- Each `SetLayer` adds 1 to the view of each panel whose top layer is at or above the layer. This happens also when no panel is open.
- A panel takes a block only when the block is current for its top layer, and only in order.
- A panel says it finished when nothing more can come. That happens when it reaches its limit. It also happens when it takes every block and the load is over.
- A stream has no end. So the panel of a stream says it finished when it caught up with the stream. Then it continues to take blocks.
- The last block of a capture is its open tail. It is the only block that can be replaced. The panels then replace their last block (`tailReplaced`). The recheck goes back to that block (`rewindTo`).

### 4.4 Evaluation on the columns of a cached block

This subsection describes how the engine evaluates filters on the columns of a cached block.

The engine decodes a cached block into one array for each column. It does not decode the block into one struct for each line. The type is `ColumnBlock`. See [engine-cache](../engine-cache/DESIGN.md). `FilterEvaluator::evaluate` gives the same answer as `isVisible` for each line. It works from the columns.

```mermaid
flowchart LR
    Pack["frames in the pack"] --> Dec["BlockCodec: decode the columns"]
    Dec --> CB["ColumnBlock<br/>levels, numbers, dictionaries,<br/>messages and clocks when needed"]
    CB --> Ev["FilterEvaluator::evaluate"]
    Below["bits of the layer below"] --> Ev
    Ev -->|"lines that need text"| Mat["make one LogLine"]
    Mat --> Ev
    Ev --> Bits["bits of the layer"]
```

```text
alive = bits of the layer below
for each field in {pid, tid, tag} with a pattern:
    for each text of the field's dictionary:
        find which patterns are in it                  // once for each text
for each rule:
    bits = alive
    if the rule has levels: bits &= levelOk[level of the line]
    for each field in {pid, tid, tag} with a pattern:
        bits &= found[number of the line's text]       // a table look-up
    for each field in {message, search line} with a pattern:
        for each line still in bits: search its text   // once for each field and line
result = alive & ~(OR of negative rules) & (OR of positive rules, if any)
```

- The engine runs a pattern on the PID, TID or tag once for each text in the dictionary of the block. A line then looks up its answer by number.
- A block has a few hundred such texts. It has tens of thousands of lines.
- The engine makes a `LogLine` only for a line that reaches a pattern on the whole row.
- A field that is empty for a line gives no match. A line that does not parse has only a message.
- `DecodeTask` and `RecheckTask` use this path. `BuildTask` parses a block of text into lines. So it uses `isVisible`.
- The loops are plain C++ with no intrinsics. So a compiler can vectorize them.
- Tests compare `evaluate` with `isVisible` on random blocks and random filter sets.

### 4.5 Skipping a block by its levels

This subsection describes when the engine skips a block by its levels.

- `FilterEvaluator::mayPass(filters, summary)` returns false when the layer has positive filters that are on. Each of these filters names levels, and the block has no line at any of those levels.
- `BlockProcessor::rulesOf` calls `mayPass` for each layer, with the summary of a cached block. If the answer is false, the layer does not cover the block. A block with no layer to evaluate is not read.
- A block that is not cached has no summary. For such a block, only the limit decides.
- `BuildTask` passes no summary, because it reads every line to cache it.

### 4.6 In the app

This subsection describes the parts of the app that handle the filters.

- `FilterLayers` turns the filters of the user into three layers.
- The list has the positive and negative filters that are on.
- The quick filter is one positive filter, or none.
- The search is one positive filter on the search line.
- The app counts the views of each panel as the engine does. It drops events of an older view.
- After any change of filters, the app compares its `MarkRules`. The `MarkRules` are the color filters that are on, then the positive filters that are applied, in order.
- If the `MarkRules` change, the app marks the held rows again (`RowsMarked`).
- A `FilterMarker` compiles once for each answer of the engine, and once for each edit. It never compiles for each frame.
- The color of a row is the first color filter that matches, in the order of the user (`RowColor`).
- If no color filter matches, the color is the first positive filter that matches.
- The status line shows one "Loading, N%" bar (`LoadBar`).
- During a load, N is the part of the files that is loaded.
- During a recheck, N is `linesChecked / linesToCheck`.
- When both run, N is the product.

## 5. Results

This section gives the measured speed of the matching and of the quick filter.

### 5.1 Matching

This subsection gives the speed of the matching on generated lines.

The data is about 1 million generated lines in memory, with 83 bytes of message each. The test ran on an Apple M4, with a release build. The patterns match nothing. So the engine tries each filter on each line. This is the worst case. Parsing alone takes 73 ns for each line.

| Engine and way of use, 20 filters on the message, case ignored | For each line | 10.74 GB, 3 threads |
|---|---|---|
| **RE2, one set of patterns** | **123 ns** | **5.4 s** |
| PCRE2 with JIT, patterns joined into one | 377 to 392 ns | 12.5 s |
| PCRE2 with JIT, one at a time | 631 to 703 ns | 20.7 s |
| RE2, one at a time | 1,379 ns | 41 s |

- For a single filter, RE2 is slower than PCRE2. It takes about 120 ns, against 17 to 64 ns. This does not matter at these rates.
- RE2 does not backtrack. So no pattern can make the load hang.
- **Each thread needs its own compiled copy.** With one RE2 set shared, 7 threads took 25.8 s for 20 filters. With a copy for each thread, they took 3.9 s.
- A copy for 20 filters took less than 1 MB.

This table gives the speed of `FilterEvaluator::isVisible`, on the same data, with case ignored:

| Filters | For each line |
|---|---|
| none | 4 ns |
| 20 negative, or 20 positive, none matching | 126 to 135 ns |
| 10 negative + 10 positive, none matching | 257 ns |
| 20 negative, limited to errors | 39 ns |
| 8 negative and 6 positive with a level condition, and 6 plain negative | 294 ns |

### 5.2 The quick filter on a cached log

This subsection gives the speed of the quick filter on a cached log.

The test ran `iv_bench` with `--quick-tag`, `--quick-pid`, `--quick-tid`, `--quick-levels` and `--quick-repeat`. It ran on a MacBook Air M4, with a release build, 6 workers, 7 buffers and 1 MB blocks. The data is 2.15 GB in 20 files, from `scripts/log_gen.py`. It has 16.1 million lines. The test used sealed caches. The times are medians of 11 changes.

| Quick filter | Plain path | On the columns |
|---|---|---|
| a level that no block has (Silent) | 95 ms | **0.85 ms** |
| level Error | 179 ms | **94 ms** |
| level Fatal | 182 ms | **95 ms** |
| tag `ActivityManager` | 292 ms | **98 ms** |
| PID `16320` | 267 ms | **128 ms** |
| tag and Error | 226 ms | **104 ms** |

| Load of the same set, caches sealed | Time |
|---|---|
| no filters | 0.12 s (17.9 GB/s) |
| `plain` filters | 0.75 s |
| `mixed` filters | 1.55 s |

- **Now, zstd takes about half of the time of a level filter.** The columns frame holds the numbers and the times, with the levels. A frame for the levels alone would make a level button cost the same as the reads. This would change the cache format. It is not done.
- The generator makes many PIDs. So a block has a thousand PID texts or more. The PID table costs nearly as much as one call for each line.
- Real logs have far fewer PIDs in a block. Nobody measured this on real logs.
- The skip by levels does nothing for the generator's logs. The reason is that each 1 MB block has every level except Silent.
- The skip by levels helps where a level is rare enough to miss whole blocks. That is the case for Fatal and Error lines in a real log.
- The [engine-search](../engine-search/DESIGN.md) work handles the message box.

### 5.3 Open

This subsection lists what is not done yet.

- `BlockRecord::tagBloom` is implemented. Nothing reads it.
- It holds whole tags. So it cannot answer a pattern found anywhere in a tag. The tag box does answer that kind of pattern.
- It could serve a later filter on an exact tag.
