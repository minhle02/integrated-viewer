# Filtering on the columns of a cached block: design

**Status:** draft. Step 0, the measurement, is done (2026-12-09, section 2.1) and says to go on, for the level, PID, TID and tag boxes. Steps 1 to 3 are built (sections 2.2 and 2.3): the quick filter on a cached log is 2 to 3 times faster for the level, PID and tag boxes, a level no line of a block has costs nothing, and a cached load decodes only the columns it needs. Step 4 and later are not built. ASan and TSan are for the end of the feature. The speed-ups are estimates from that profile, not measurements.

## 1. What the user gets

Typing in the **quick filter** (PID, TID, tag, message boxes) and toggling the **level buttons** become much cheaper to apply on a log that is cached, which is every log opened twice and every capture. The same goes for the filter list when a cached log is loaded again. Nothing changes on screen: every filter keeps its meaning, and the tests prove it by comparing the new evaluation with the old on the same blocks.

Not in this change:

- **Search.** It is a positive filter on the whole row as shown, which needs the row built for each line. It stays as it is. Its speed comes from more threads, which is a separate step (section 6, step 5).
- **SIMD by hand, Bloom filters of text, a faster message matcher.** They are the next layer of work, after this one shows where the time is. The loops below are written so a compiler can vectorize them.
- **A new cache format.** Blocks on disk stay as they are.

## 2. Where the time goes now

A change of the quick filter is a **recheck** of every block of what is loaded, from the quick layer up:

1. `RecheckReadTask` reads the block's frames from the pack.
2. `RecheckTask` decodes them with `BlockCodec::decode`, which fills one `LogLine` per line: seven `string_view`s, with a dictionary lookup for PID, TID and tag, and the time of day written out as text, `HH:MM:SS.mmm`, for **every line**, whether or not a filter looks at it.
3. `BlockProcessor::evaluateLines` then calls `FilterEvaluator::isVisible(LogLine)` for each line that passed the layer below.

A filter on the level, PID, TID or tag needs none of the `LogLine` but those fields, yet all of it is built. [INTENT §8](../../upgrade/INTENT.md) measured the decode of the columns alone at about 15 GB/s of source text per core, which is about 10 ns a line; what the engine pays today for the whole fill and the per-line call has not been measured. That is step 0.

Two things already in the code are not used:

- `BlockRecord::levels`, a bit for each level the block has, is written but never read.
- `BlockRecord::tagBloom` is written but never read. It is of whole tags, so it could not answer a pattern that finds a tag anywhere in it, which is what the quick filter's tag box does. This design does not use it.

### 2.1 What step 0 measured

`bench/LoadBench.cpp` now takes `--quick-tag`, `--quick-pid`, `--quick-tid`, `--quick-levels` (a mask: 1 << level, Error is 32, Fatal 64) and `--quick-repeat N` (apply the filter N times, off between, and report the fastest and median), beside `--quick` for the message. Release build, MacBook Air M4 (4 performance and 6 efficiency cores, no fan), 6 workers, 7 buffers, 1 MB blocks. The set is `scripts/log_gen.py build/logs --size 2G --files 20`: 16,146,050 lines, 2.15 GB, cached by a first run (464 MB of caches, so 1:4.6, which is less compressible than real logs). Each filter changed 11 times, on a loaded log whose caches are sealed:

| Quick filter | Rows left | Median of 11 | About, per line and core |
|---|---|---|---|
| none (the load itself, caches sealed) | 16.1 M | 0.17 to 0.25 s | no block is read at all |
| level Error (32) | 1.07 M | 179 ms | 66 ns |
| level Fatal (64) | 0.11 M | 182 ms | 67 ns |
| PID `16320` | 4 K | 267 ms | 99 ns |
| tag `ActivityManager` | 1.08 M | 292 ms | 108 ns |
| tag `ActivityManager` and Error | 83 K | 226 ms | 84 ns |
| message `timeout` | 4.1 M | 858 ms | 320 ns |

The per-line figures are the wall time times 6 workers over the lines, so they are rough, and the efficiency cores are slower than the performance ones.

Where the time goes, from `sample` of the running process (busy samples only, waiting threads left out):

| | level only | tag | message |
|---|---|---|---|
| `BlockCodec::decode`: filling a `LogLine` for every line, and its varints | **47%** | **30%** | 10% |
| zstd | 25% | 16% | **31%** |
| the matcher, RE2 | 0% | **35%** | **47%** |
| per-line evaluation calls (`isVisible`, `anyFound`, `TextMatcher::empty()`, `LineBits::test`) | **24%** | 16% | 6% |
| reading the frames from the file | 3% | 2% | 2% |
| other | 2% | 2% | 4% |

What it says:

- **Reading is not the limit** (2 to 3%). The re-plan condition of step 0 does not apply.
- **For the level, PID, TID and tag boxes, 70% (levels) or 45% to 65% (tag) is work this design removes:** the per-line struct and varints, the per-line calls, and for a tag or PID the per-line RE2 call, which a dictionary table replaces. What stays is zstd and the reads. By Amdahl, a level filter should take about a third of the time (about 60 ms here), and a tag or PID filter about a third too (about 100 ms), if the new loops cost little. These are estimates.
- **The message box gains little from this design**: about 15% (the fill and the calls). 78% of it is RE2 and zstd of the messages frame. Its speed-up is the literal prefilter and the whole-buffer scan, which are separate work (not in this change).
- **`TextMatcher::empty()` alone is 8% of a level filter.** `anyFound` asks it five times a line, across a translation unit, for no change of answer. That is a one-line fix that helps today (step 1).
- **The levels could get a frame of their own.** A level filter now decompresses the whole columns frame, which holds the ids and times too, and that is the 25% zstd. A frame only of levels would take a level toggle to the cost of the file reads. It is a change of the cache format, so it is not in this design, but it is the next thing for the level buttons.

### 2.2 After step 2

`FilterEvaluator::evaluate(ColumnSource, alive, bits)` is built, and `RecheckTask` uses it (through `BlockProcessor::evaluate` on a `ColumnBlock`). The same bench, the same 2 GB set, after a cool-down; medians of 11 (the fastest is within 1 ms of them):

| Quick filter | Before step 1 | After step 2 | Target |
|---|---|---|---|
| level Error | 179 ms | **95 ms** | 60 |
| level Fatal | 182 ms | **95 ms** | 60 |
| tag `ActivityManager` | 292 ms | **100 ms** | 100 |
| PID `16320` | 267 ms | **129 ms** | 100 |
| tag and Error | 226 ms | **104 ms** | |
| message `timeout` | 858 ms | **740 ms** | not slower |

The tag box is at its target. The level and PID boxes are not, and the profile says why. Busy samples, release build:

| | level only | PID |
|---|---|---|
| zstd | **47%** | **35%** |
| the column loop and tables (`evaluate`, `LineBits`) | 25% | 17% |
| `decodeColumns` (the levels, passing over the three number columns) | 14% | 14% |
| `readMeta` (building the dictionaries' views) | 6% | 4% |
| RE2, a pattern on each dictionary text | 0% | **21%** |
| reading the frames | 5% | 4% |

- **zstd is now half of a level filter**, and nothing in this design can reduce it: the columns frame holds the ids and times with the levels. A frame of the levels alone is the next change for the level buttons, and it is a cache format change (section 8).
- **The PID box pays RE2 for the dictionary.** The generator's PIDs are many: in the 1 MB block a dictionary holds a thousand texts or more, so the table costs nearly what a call a line did. Real logs have far fewer PIDs and TIDs in a block, so this is a weak point of the test set, not of the design. It is worth measuring on the AAOS dumps.
- **The column loop is 25%** for a level filter: a branchy loop over the lines that could be a mask over the level bytes into the bitmap. That is where SIMD would go (step 4).
- **The message box** went from 858 to 740 ms, the 15% predicted, as only the fill and the calls left it. RE2 and the zstd of the messages frame are the rest.

Checked: the differential tests (`ColumnEvaluatorTest`) compare the new evaluation with `isVisible` on 60 random blocks times 25 random filter sets, once with every column decoded and once with only what `needs()` says; and the bits of every layer through `BlockProcessor::evaluate`, from the filter layer and from the quick layer, on 40 blocks times 15 layer sets. All tests pass on debug, release, ASan and the web build; TSan has only its known failure in `VirtualFileSystemTest`.

### 2.3 After step 3

`DecodeTask` (a cached block loaded) now decodes columns, with the lengths, and evaluates on them, like `RecheckTask`. `BlockProcessor::excludeByLevels` makes a layer not cover a block when every positive filter of the layer is on levels the block's record says it has no line of; `Run::recheckNext` uses it before posting a read, so such a block is not read, and the two tasks use it so the layer is not compiled or evaluated. `ReadBuffer::decoded` is gone: nothing uses it.

Same bench, same set, after a cool-down (medians of 11 for the quick filters):

| | Before | After |
|---|---|---|
| load, no filters (caches sealed) | 0.17 to 0.25 s | **0.12 s**, 17.9 GB/s |
| load with the `plain` filter set | not measured | 0.75 s |
| load with the `mixed` filter set | not measured | 1.55 s |
| quick filter, a level no block has (Silent, 128) | 95 ms | **0.85 ms** |
| quick filter, level Error | 95 ms | 94 ms |
| quick filter, tag `ActivityManager` | 100 ms | 98 ms |
| quick filter, PID `16320` | 129 ms | 128 ms |

- **The load with no filters** went from decoding a `LogLine` for every line to decoding the lengths only.
- **The level skip does nothing for the generator's logs**: every 1 MB block has every level but Silent (about 8,000 lines, with Fatal about 0.9%), so the Error and Fatal filters read every block. It pays where a level is rare enough to miss whole blocks, as in a real log with a few Fatal or Error lines, and it is measured here only for a level that no line has. The proof that it reads nothing is `Cache: a level no line has reads none of the blocks`, which counts the reads of the pack.
- **The `plain` and `mixed` load times have no "before"**: the earlier build is not kept. They are the baseline for later steps.

Checked as before, with new tests: the rule itself (`passesNothingByLevels`: filters that are off, color or negative, a filter on no level, a block with the level unknown), the bits of the layers with and without the exclusion against the line-by-line oracle, and the pack reads of a session. Debug 732, release 732 and the web build 670 tests pass. ASan passed with 731 tests; TSan was not run for this step.

## 3. Choices made

| Choice | Why, and the other way |
|---|---|
| Evaluate **on the columns**, and build a `LogLine` only for a line that needs it (late materialization). | The filter fields are columns already. The other way, a faster fill of every `LogLine`, still writes about 100 bytes a line that nothing reads. |
| One pattern is run **once per dictionary entry** of the block, and a line looks up its answer by number. | A block has a few hundred tags, PIDs or TIDs, and tens of thousands of lines. |
| The **same result as `isVisible`**, line for line. | Filters are the heart of the tool. The old code stays, and tests compare the two on generated blocks. |
| It works for **every layer** on a cached block, not only the quick one. | The layers share one function. The quick layer is the first to use it, because it is the one the user types in. |
| The message box and the whole-line patterns **keep the per-line matcher** in this change. | They need the messages frame, and the matcher (RE2) is the larger cost there. A faster one is a later step. |
| Plain loops, **no intrinsics**. | A table lookup over an array of numbers vectorizes without help. Hand SIMD is added only where a benchmark shows it pays, behind the same interface, as DESIGN §10 says. |

## 4. Design

```mermaid
flowchart LR
    Pack["frames in the pack"] --> Dec["BlockCodec::decodeColumns"]
    Dec --> CB["ColumnBlock<br/>levels, ids, dictionaries,<br/>messages (lazy), clocks (lazy)"]
    CB --> Ev["FilterEvaluator::evaluate(ColumnBlock)"]
    Below["bits of the layer below"] --> Ev
    Ev -->|"candidates that need text"| Mat["materialize one LogLine"]
    Mat --> Ev
    Ev --> Bits["bits of the layer"]
```

### 4.1 `ColumnBlock`

A block decoded into arrays, one per column, not one struct per line. It points into the block's own buffers, as `DecodedBlock` does, and a thread keeps one in its `ReadBuffer` to reuse its memory.

| Member | Decoded | What it is |
|---|---|---|
| `levels` | always | one byte per line, `LOG_LEVEL_UNKNOWN` for a line that is not logcat |
| `pid`, `tid`, `tag` | as needed | per line, a number into that field's dictionary, or none for a line that has no such field |
| dictionaries | always | `string_view`s into the meta frame |
| `messages` | when a pattern needs it | the messages frame, with the line starts found when first wanted (a `\n` search) |
| `clocks`, `lengths` | when wanted | the time column as milliseconds, and the lengths. A block that is only filtered needs neither. A `LogLine` built later needs the clock. |

The columns frame holds them in a fixed order (levels, PID, TID, tag numbers, times, lengths), so a column not wanted is not parsed, and the ones after it are found without it: the times and lengths are only walked when asked for.

`BlockCodec::decodeColumns(frames, record, part, ColumnBlock&)` is new. `decode` stays, for the rows a table fetches, which need whole lines. `ColumnBlock::materialize(line, LogLine&)` builds one line as `decode` does, so the two agree.

### 4.2 The evaluation

`FilterEvaluator` already holds, for a layer, the rules (one per filter: a level mask, and a pattern for each field it has) and the matchers (all the patterns of a field compiled together). The new entry point, `evaluate(const ColumnBlock&, const BlockBits& below, ...)`, gives the same answer as `isVisible` for each line:

> A line passes if no negative rule matches it, and, if there are positive rules, one of them does. A rule matches if the line's level is in its mask (if it has one) and **every** field it has a pattern for contains it. A field the line leaves empty never matches.

It works in bitmaps of 64 lines, the form `LineBits` already has:

```text
alive = bits of the layer below            // or all lines for the first layer
// 1. Once per dictionary entry, per field that has patterns:
for field in {pid, tid, tag}:
    for entry in dictionary[field]:
        matcher[field].findAll(entry, found[entry])   // which patterns are in it
// 2. Per rule, cheapest test first:
rule.bits = alive
if rule.levels:          rule.bits &= levelOk[level[line]]       // a table of 16
for field in {pid, tid, tag} with a pattern:
                         rule.bits &= found[id[line]][pattern]   // table by number
// 3. Only for lines still alive in some rule:
for field in {message, whole row} with a pattern:
    for line in rule.bits:  text = (message slice | build the row from materialize(line))
                            rule.bits[line] &= found-in(text)    // once per field per line
neg = OR of the negative rules' bits;  pos = OR of the positive rules' bits
result = alive & ~neg & (hasPositives ? pos : all)
```

Details that keep it the same as `isVisible`:

- A field that is empty for a line (no dictionary entry, or an empty string) gives 0, not a match.
- A line that is not logcat has only a message, so only message and whole-row patterns can match it. Its level is `LOG_LEVEL_UNKNOWN`, tested with the same mask expression.
- Each field of a line is searched once for all rules, as `LineSearch::searched` does now, so more filters cost little more.
- The row as shown is built from `materialize` only for lines that reach a whole-row pattern, as the code builds it only when first needed.

### 4.3 Where it is called

- `RecheckTask` (a block is checked again after a filter change) and `DecodeTask` (a cached block loaded) call `decodeColumns` and the new `evaluate` in place of `decode` and the `LogLine` overload.
- A text block (not yet cached) is parsed into lines by `BuildTask`, so it keeps the `LogLine` path. Nothing about it changes.
- The result type, `LayeredBlock`, is the same, so the rest of the engine does not know.

### 4.4 Skipping a block (step 3)

`BlockRecord::levels` says which levels a block has. If every positive rule of a layer has a level mask that the block's levels do not meet (or a negative rule leaves nothing), no line of the block can pass, and the recheck need not read it: the bits are all zero. This is decided from the journal alone, before `RecheckReadTask`, so it saves the read and the decode. It only helps when the level buttons exclude a level a block lacks: say, no Fatal lines in a block while only Fatal is on, which is the case for the rare levels (Fatal, Error).

## 5. Files

| File | Change |
|---|---|
| `modules/logcat/engine/src/cache/BlockCodec.*` | `ColumnBlock`; `decodeColumns`, with lazy times and lengths; `materialize` |
| `modules/logcat/core/include/iv/logcat/core/FilterEvaluator.h`, `src/FilterEvaluator.cpp` | the `evaluate` entry point over a column view, sharing the rules and matchers with `isVisible`. The view is a small interface (levels, ids, dictionaries, message of a line, line materialized) so that `core` does not depend on the cache. |
| `modules/logcat/engine/src/BlockProcessor.*` | an `evaluate` overload over a `ColumnBlock`; `partFor` unchanged |
| `modules/logcat/engine/src/RunTasks.cpp`, `ReadBuffer.h` | `RecheckTask` and `DecodeTask` use it; a `ColumnBlock` per buffer |
| `modules/logcat/engine/src/Run.cpp` | step 3: skip a block by its level mask |
| `bench/LoadBench.cpp` | step 0: `--quick-tag RE`, `--quick-pid RE`, `--quick-tid RE`, `--quick-levels MASK`, beside the existing `--quick RE` (a message) |

## 6. Steps

Each builds, passes every test, and can be committed alone.

0. **Measure.** Done: section 2.1. The bench options and the profile are there. Not done: the same on a 7.5 GB or 10 GB set, and on the real AAOS dumps, which compress better than these. The result can only move the estimates, not the order of work.
1. **First, the small fix: `TextMatcher::empty()` inline** (or asked once per evaluator, not once a line). Then **`ColumnBlock` and `decodeColumns`**, with `materialize`. A test decodes generated blocks both ways, and every line from `materialize` equals the line from `decode`.
2. **Column evaluation** in `FilterEvaluator`, used by `RecheckTask`. This is the step the user feels. **Done** (section 2.2). The evaluation is a loop over the lines with table lookups, not yet bitmap operations.
3. **`DecodeTask`** too, so a cached load with filters gets the same, and **block skipping** by the level mask. **Done** (section 2.3).
4. **Review of the numbers** against step 0, and what to do next: a faster message matcher, SIMD in the table loops, or neither.
5. **(separate, small) The host's thread count.** `EngineSettings` and the Python `Engine(threads=)` let a host with many cores use them: more workers, and buffers = workers + 1. The desktop keeps its cap of 6.

## 7. Verification

| Test | Checks |
|---|---|
| `ColumnBlockTest` | `decodeColumns` and `materialize` against `decode`: every field of every line, including lines that are not logcat, blocks with clocks written as text, and empty fields |
| `ColumnEvaluatorTest` (differential) | For generated blocks and generated filter sets (levels, patterns on each field and on the whole row, negative and positive, color, disabled, plain and not), the bits of `evaluate(ColumnBlock)` equal those of `evaluate(LogLine)` and the count agrees. Also with a layer below that lets only some lines through |
| Existing tests | All pass unchanged: the evaluator tests, the session tests that recheck packed blocks, the engine tests that change filters during a load |
| Block skipping | A block with no line of the level asked is not read, and its bits are zero; one that has it is read |
| Under ASan and TSan | As every change, since the buffers are shared by pointer |

Targets, from section 2.1 on the 2 GB set: a level or tag or PID filter at **about a third** of today's time, that is **60 ms for a level** and **100 ms for a tag or PID** (today 179, 292, 267); the message box and the load with no filter not slower. Measured again with the same bench.

### By hand (you)

1. Open a big log twice so it is cached. Type a tag in the quick filter and apply: the rows should be the same as before this change, and appear sooner.
2. Toggle level buttons: the same.
3. Put a message pattern in the quick filter: the same rows. It should be no slower.
4. A search gives the same hits as before.

## 8. Risks and open questions

- **The gain is unmeasured.** The decode of the columns is fast already. If most of the time is in reading the pack or in the message matcher, only step 5 and the matcher work help. Step 0 settles that before anything else is built.
- **Same answers.** The differential test is the guard. A rule with several fields, negatives together with positives, and lines that are not logcat are where a difference would hide.
- **Reuse of a `ColumnBlock` per thread.** A block's arrays are reused, so a result must not point into them. The bits do not: they are copies.
- **Question for you:** should the level-mask skip (step 4.4) also be tried for a block's **tag** by its `tagBloom`? It cannot answer the tag box, which finds a pattern anywhere in a tag. It would only serve a future "exact tag" filter. This design leaves it out.
