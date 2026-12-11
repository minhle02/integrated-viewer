# Phase 6, step 3: which blocks may pass — design

**Status:** approved and implemented. Checked as §6 says.

Step 3 of [../ARCHITECTURE.md §5](../ARCHITECTURE.md#5-order-of-work): row 4
of its table.

**The goal:** core alone says which lines pass a layer, and so which blocks
need not be read. The engine and its cache only carry what is known of a block.

What passes, what is read and the bytes of the cache stay as they are. There is
no screen change, so there is no mockup. The code below is pseudocode.

## 1. Summary

### 1.1 Why

| | As-is | To-be |
|---|---|---|
| Rule for a line | `FilterEvaluator`, in core | The same |
| Rule for a whole block | `BlockProcessor::passesNothingByLevels`, in the engine | `FilterEvaluator::mayPass`, in core |
| What is known of a block | `BlockRecord::levels`, a field the engine reads | `BlockSummary`, in core, a member of `BlockRecord` |
| Skipping a layer | `rulesOf`, then `excludeByLevels` if the block is cached, in 3 places | `rulesOf`, which is given the summary |
| Name | `FilterEvaluator::mayPass(bool)`, private | `anyLinePossible(bool)`, so that `mayPass` means one thing |

### 1.2 Differences from ARCHITECTURE.md

| ARCHITECTURE.md says | This design | Reason |
|---|---|---|
| `FilterEvaluator::mayPass(BlockSummary)` | A static method, given the layer's filters | `Recheck` asks on the engine's thread, which compiles no pattern. Levels need none |

### 1.3 Philosophy

- One owner per rule.
- A summary holds only what a filter asks of it.
- When in doubt, a block may pass.
- The cache format does not know what the filters need.
- A caller cannot forget the check.
- No change of behaviour or of format.

## 2. High-level design

```mermaid
sequenceDiagram
    participant C as BlockCodec
    participant R as BlockRecord
    participant T as DecodeTask, Recheck, RecheckTask
    participant P as BlockProcessor
    participant F as FilterEvaluator (core)

    C->>R: summary of the block's lines, when it is cached
    T->>P: rulesOf(layers, block number, summary)
    loop each layer
        P->>F: mayPass(filters, summary)
        F-->>P: false: the layer does not cover the block
    end
    P-->>T: LayerRules
    Note over T: nothing to evaluate means nothing to read
```

A block that is not cached has no summary. Only the layer's limit decides for
it, as now.

## 3. Low-level design

```mermaid
classDiagram
    class BlockSummary {
        <<struct, core>>
        LevelMask levels
    }
    class FilterEvaluator {
        <<core>>
        +mayPass(layer, summary) bool$
        +isVisible(line) bool
        +evaluate(columns, alive, bits)
        -anyLinePossible(tables) bool
    }
    class BlockRecord {
        <<struct, engine>>
        BlockSummary summary
        uint32 lineCount
        ...
    }
    class LayeredBlocks {
        <<engine>>
        +summaryOf(block) BlockSummary*$
    }
    class BlockProcessor {
        <<engine>>
        +rulesOf(layers, index, summary) LayerRules$
    }

    BlockRecord *-- BlockSummary
    FilterEvaluator ..> BlockSummary
    BlockProcessor ..> FilterEvaluator
    BlockProcessor ..> BlockSummary
    LayeredBlocks ..> BlockRecord
```

## 4. Pseudo code

### 4.1 Core

```cpp
// BlockSummary.h: what is known of the lines of a block without reading them.
struct BlockSummary {
  LevelMask levels = 0U;  // a bit for each level its lines have
  bool operator==(const BlockSummary&) const = default;
};

// FilterEvaluator: false means that no line of such a block can pass the layer.
// The same rule as passesNothingByLevels, the other way round.
static bool mayPass(std::span<const Filter> i_layer,
                    const BlockSummary& i_summary) {
  bool anyPositive = false;
  for (const Filter& filter : i_layer) {
    if (!filter.enabled || filter.kind != FILTER_KIND_POSITIVE) {
      continue;
    }
    anyPositive = true;
    if (filter.when.levels == 0U ||
        (filter.when.levels & i_summary.levels) != 0U) {
      return true;
    }
  }
  return !anyPositive;
}
```

### 4.2 Engine

```cpp
// BlockRecord: `uint8_t levels` becomes `BlockSummary summary`.
// BlockCodec fills record.summary.levels.
// Journal writes and reads it as the same byte at the same place.

// i_summary is null for a block that has none.
LayerRules BlockProcessor::rulesOf(const LayerSet& i_layers, uint64_t i_block,
                                   const BlockSummary* i_summary) {
  for each layer:
    rules[layer].covers =
        LayerSets::covers(i_layers, layer, i_block) &&
        (i_summary == nullptr ||
         FilterEvaluator::mayPass(i_layers.filters[layer], *i_summary));
    rules[layer].isEmpty = ...;  // as now
}

// The summary of a block of the cache, or null.
const BlockSummary* LayeredBlocks::summaryOf(const LayeredBlock& i_block);
```

`rulesOf` has no default for `i_summary`. Its callers:

| Caller | Passes | Today |
|---|---|---|
| `DecodeTask` | `&record.summary` | Excludes by levels |
| `RecheckTask`, `Recheck::next` | `LayeredBlocks::summaryOf(block)` | Excludes if cached |
| `BuildTask` | null: it reads every line to cache it | Does not exclude |
| `Recheck::setUnread` | null: it clears the layers itself | Does not exclude |

`passesNothingByLevels` and `excludeByLevels` are removed.

## 5. Files to change

| File | What |
|---|---|
| `core/include/iv/logcat/core/BlockSummary.h` | New: `BlockSummary` |
| `core/.../FilterEvaluator.h`, `FilterEvaluator.cpp` | Add `mayPass`. Rename the private one to `anyLinePossible` |
| `engine/src/cache/BlockRecord.h` | `summary` replaces `levels` |
| `engine/src/cache/BlockCodec.cpp`, `Journal.cpp` | Follow the rename |
| `engine/src/BlockProcessor.h`, `.cpp` | `rulesOf` takes the summary. Remove the two functions |
| `engine/src/LayeredBlock.h`, `.cpp` | Add `summaryOf` |
| `engine/src/RunTasks.cpp`, `Recheck.cpp` | The callers in §4.2 |
| `tests/logcat/core/FilterEvaluatorTest.cpp` | The tests of §6 |
| `tests/logcat/engine/` | `ColumnEvaluatorTest`, `BlockProcessorTest`, `LayeredText.h`, `cache/BlockCodecTest`, `cache/JournalTest` |
| `docs/upgrade/06_modularity/ARCHITECTURE.md` | Say that step 3 is built, and that `mayPass` is static |

All code paths are under `modules/logcat/`. It is one change, with no
sub-steps.

## 6. Verification

| What | How |
|---|---|
| The rule | The cases of `ColumnEvaluatorTest` for `passesNothingByLevels` move to core, for `mayPass` |
| It never hides a line | New: random layers and lines. If `isVisible` lets any line through, `mayPass` is true for their levels |
| `rulesOf` | With no summary only the limit counts. With one, a layer on missing levels does not cover |
| The engine reads no more than before | The existing test "a block is not looked at for a level it lacks" |
| The cache format | The journal of one block is compared byte for byte before and after, once |
| Builds | `macos-debug`, `macos-release`, `web-release`, and clang-tidy on the changed files |

No browser check is needed.

## 7. Left out

| What | Why |
|---|---|
| `firstMs`, `lastMs`, `tagBloom` in `BlockSummary` | No filter can use them. They are written to the cache and nothing reads them back to filter |
| Skipping a block whose every level a negative filter hides | It would be new behaviour. It is a few lines in `mayPass` later |
