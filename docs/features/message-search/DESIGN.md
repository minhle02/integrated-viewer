# Faster message filters and search: design

**Status:** draft. Step 0, the baseline, is done (2026-12-09, section 2): `iv_bench` has `--search-repeat`, and the numbers are medians after a cool-down. Steps 1 and 2, `PatternPlan` and `LiteralMatcher`, are built (2026-12-10) and nothing uses them yet. The speed-ups of section 6 are estimates from the profile.

Follows [column-filters](../column-filters/DESIGN.md), which made the level, PID, TID and tag boxes 2 to 3 times faster on a cached log. What is left is the **message box** of the quick filter and the **search**, which are now the slowest things the user types into.

## 1. What the user gets

- The message box of the quick filter and the search find the same lines as now, sooner. A word or an alternation of words (`timeout`, `activity|data|error`), which is nearly everything typed, is found without running the regular expression engine on most of the text.
- No change on screen: the same rows, the same counts, the same highlights. A pattern the new code cannot take over goes the old way, so it is never wrong, only as fast as it is now.
- Searching the whole row, as the user sees it (`MyTag Msg`, `D MyTag`), keeps working, and stops needing the row built for each line.

Not in this change:

- **A new cache format** (a Bloom filter of the text of each block, a frame of levels, a template store like CLP). They are later work, and are not needed to start.
- **Another regex engine.** RE2 stays the authority on what matches. Everything here is a way of asking it less often.
- **The text path** (a file with no cache yet): its blocks are parsed into lines, and keep the line-by-line evaluator.

## 2. Where the time goes now

Release build, MacBook Air M4, 6 workers, the 2 GB cached set of the column-filters design (16.1 M lines, 2.15 GB, caches sealed), after a 2 minute cool-down. `iv_bench --search P --search-repeat 9` applies a search nine times, with it off between, and `--quick P --quick-repeat 7` a quick filter on the message seven times. Medians; the fastest is within 5% of them.

| What | Pattern | Median | Hits |
|---|---|---|---|
| search | `timeout` | 1,112 ms | 4.10 M |
| search | `#a1f` (rare) | 1,232 ms | 3,954 |
| search | `zzzzqq` (found nowhere) | 1,273 ms | 0 |
| search | `(?i)activity\|error` | 1,221 ms | 5.24 M |
| search | `connect\w+ timeout` | 1,332 ms | 133,799 |
| search | `ActivityManager` (a tag) | 1,321 ms | 1.08 M |
| search | `D ActivityManager` (across two fields) | 1,375 ms | 331 K |
| search | `16320` (a PID, starts with a digit) | 1,378 ms | 4,373 |
| quick, message | `timeout` | 824 ms | |
| quick, message | `zzzzqq` (found nowhere) | 873 ms | 0 |
| quick, message | `(?i)activity\|error` | 829 ms | |
| quick, message | `connect\w+ timeout` | 878 ms | |

What it says:

- **Search takes 1.1 to 1.4 s whatever it looks for**, and a rare word costs only 10% more than a common one. The work is mostly fixed: decode every column and the messages, build the row of every line, and scan it. A pattern that stops early on a match (`timeout`) is the cheapest, and one that must read the whole row of every line (a word found nowhere, a regex with a class) the dearest.
- **The quick filter's message box takes 0.8 to 0.9 s**, again within 7% from one pattern to another. A first measurement of the literal found nowhere gave 1.3 s: that was a throttled machine (the Mac has no fan), and it is 873 ms cooled down. Run these only after a rest, or the numbers are noise.
- **A header or a tag costs the same as the message**: searching `ActivityManager`, which is a dictionary entry, takes 1.32 s. Today a search builds and scans the whole row for every word, whichever field it is in.

Where the time goes, from `sample` (busy samples; the search window is short, so it has fewer):

| | search `timeout` | quick message `zzzzqq` |
|---|---|---|
| RE2, the DFA's inner loop | **46%** | **50%** |
| RE2, the rest (the set's setup) | 4% | 6% |
| zstd (messages and columns frames) | 20% | **31%** |
| building the row (`ShownRow`: string appends, copies) | about 17% | |
| `decodeColumns` and building lines | 6% | 3% |
| the evaluator's own work | 3% | 3% |

The shares were taken in an earlier run; they do not move with the pattern. For both: about half is RE2 scanning text, a fifth to a third is zstd, and for search a sixth is building rows. The message matcher is the one thing the earlier designs did not touch. What cannot be removed here is the zstd decode of the messages frame (a format change would be needed) and, for any pattern, reading the text at all.

The speed of the matcher in the profile is about 0.5 to 0.9 GB/s of text per core. A literal search with SIMD runs at 10 GB/s and more (the line-ending search of DESIGN §9.5 measured `memchr` at 10.9 GB/s and NEON at 20.3). That gap is what this design uses.

## 3. Choices made

| Choice | Why, and the other way |
|---|---|
| RE2 **stays the authority**. A faster path must give RE2's answer, or step aside. | Users' patterns are regular expressions, with RE2's meaning, and tests can compare the two. The other way, an engine of our own, is the last thing to write. |
| **One plan for each pattern**, made when the filters are compiled: *literals only*, *prefilter then verify*, or *regex only*. | A pattern is the same for every block, so it is looked at once. |
| The required literals come from **RE2's own `FilteredRE2`**, and a small **recognizer for pure literals** (with escapes, `(?i)`, `\b`, and `\|`) decides plan A. | `FilteredRE2` gives the AND/OR tree of atoms a pattern needs, but does not say whether the pattern is nothing but them. The recognizer is conservative: anything it does not know is not a pure literal. |
| The matcher is **plain C++ first**, SIMD per instruction set later. | DESIGN §10: SIMD is added where a benchmark shows it pays, one source file per instruction set, tested against the plain version. |
| **Case-insensitive** literals are ASCII-folded, and exact only on blocks with no byte of 0x80 or more near the letters `s` and `k`. | RE2's `(?i)` also folds U+017F (long s) and U+212A (Kelvin) into `s` and `k`. A block with such text takes plan C for those letters, so the answer is RE2's. |
| The search of the **whole row** is answered from the header tables and the message, and builds a row only for what cannot be (section 5.4). | The row is `date clock pid tid level tag message` with one space between parts. It is built from known pieces. |
| **No wire or UI change.** | The engine sees the same `TextMatch`. With "Re" off the app sends the escaped text, which the recognizer reads back as a literal. |

## 4. The plans

```mermaid
flowchart TD
    P["TextMatch: pattern, ignoreCase"] --> R{"pure literals?<br/>(recognizer)"}
    R -->|yes| A["Plan A: literals only<br/>the hit is the answer"]
    R -->|no| F{"required atoms?<br/>(FilteredRE2)"}
    F -->|yes| B["Plan B: prefilter, then RE2<br/>on the candidate lines"]
    F -->|no| C["Plan C: RE2 on every line<br/>as now"]
```

### 4.1 The recognizer

A pattern is a **pure literal alternation** when it is, after an optional `(?i)`, one or more branches separated by `|`, each made only of: letters, digits and other characters that mean themselves, `\` followed by a punctuation character (what `SearchPattern::literal` writes), and `\b` at the start or end of a branch. `_` and a backslash before a letter are not plain escapes, as in `SearchPattern.cpp`. Nothing else: no groups, classes, repeats, dots, anchors or `\d`. Branches may not be empty. Its result is a list of `{bytes, caseless, wholeWord}`.

A pattern with more than a small number of branches (8, to start) is not plan A: one pass for each branch would cost more than it saves.

### 4.2 Plan B's atoms

`FilteredRE2` compiles the pattern and returns the strings that must be found, in lower case, as an AND/OR tree. The planner keeps the tree. A block or a line is a **candidate** only if the tree is true when each atom is looked for in it (by the literal matcher, case-folded). Atoms shorter than 3 bytes are not used (`min_atom_len`), as a short atom is in nearly every line. A pattern with no atom (`.*`, `\d+`) is plan C. The prefilter can only ever say "no" wrongly if the extraction is wrong; RE2 then decides every candidate, so a plan B answer is exact if the tree is right, and the differential test (section 7) is what checks that.

### 4.3 The matcher

`LiteralMatcher` finds one or more byte strings in a buffer and gives the offsets of hits, in order.

- **Plain version:** find the rarest byte of the literal, `memchr` for it, and compare the rest around each hit. For a letter that may be in either case it looks for both, eight bytes at a time. For several literals, one search each, merged by where the hits begin. The rare byte is chosen from how often each byte is in a few places of the text (a text of 16 KB or more), with a table of how common bytes are in logs for a short one.
- **SIMD versions** (later, step 6): the "packed pair" method, two bytes of the literal compared at their offsets in a vector at a time, in a source file for each of NEON, AVX2 and WASM SIMD128, chosen by CMake, tested against the plain version.
- It knows nothing of lines. The caller maps an offset to a line with the block's line starts.

### 4.4 What the tests of step 1 showed

- **An atom is at least 3 bytes, not 3 letters.** A letter beyond ASCII is 2 bytes or more, so `caf.é+` has the atom `caf` only, and is still plan B: any text it matches has `caf`. A pattern whose atoms are all of non-ASCII (`日本語.+`) is plan C, since the atoms are looked for ignoring the case of ASCII only.
- **One short branch takes the whole alternation.** `hello.+|wor+ld` has the atom `hello` for one branch, but `wo` and `ld` are under 3 bytes, so the other branch can match a text with none of the atoms, and `FilteredRE2` gives no atom to the pattern at all. It is plan C. `hello.+|worl+d` has `hello` and `wor`, and is plan B.
- **The folding corner is real and tested.** With `(?i)sk` the engine matches `ſk` (U+017F) and `sK` (the Kelvin sign U+212A), which a search of ASCII does not. `needsAsciiText()` is true for the plans where it can happen: a caseless literal with `s` or `k`, and a plan B pattern with `s` or `k` in an atom where the case may be ignored. Two property tests, against the engine through `TextMatcher`, check it on random patterns and on random text with those letters: on ASCII text a plan's answer is the engine's, and where it is not on other text, `needsAsciiText()` was true; and a prefilter never rules out a text the engine matches.
- **Plan A limits as built:** `(?i)` only at the start; escapes only of ASCII punctuation (a backslash before a letter, a digit or `_` is not plain); `\b` only at the start or end of a branch; no `{`, `}`, groups, classes or repeats; no empty branch; at most 8 branches.

### 4.5 What step 2 built and measured

`LiteralMatcher(span<const PlanLiteral>)` and `matcher.scan(text)`, which gives hits as they are asked for: `next()` returns `{begin, end, literal}` of the next hit, by where it begins and then by literal, and `skipTo(offset)` goes on from an offset, for a caller that has what it wanted of a line. A hit never crosses a line: a literal with a newline in it is never found, and a newline counts as the end of a word like the ends of a text, so the lines that have a hit in the messages joined by `\n` are those that a search of each line finds. `contains(text)` says whether there is any hit.

Tests: every hit, in order, against a plain definition on 200 seeds; going on from an offset; the edges (empty, shorter, overlapping, rare byte first, middle and last, case folding that leaves `@` and `` ` `` apart, bytes beyond ASCII, newlines); the boundaries of a word, including at a line's ends; many literals and equal places; big texts where the byte is sampled; and, on random lines joined by newlines, the lines the matcher marks are those RE2 matches, for patterns made as `PatternPlan` takes them.

Speed, `iv_literal_proto` (`bench/proto/LiteralBench.cpp`), one thread of the M4, on the 68 MB of messages of `build/logs/000.log` (810,000 lines). Counts of lines were the same as RE2's for every pattern. "Per line" marks the lines that hold the pattern, going to the next line after each hit, as step 3 will; "block" is whether a 1 MB block holds it at all (the block reject of 5.2):

| Pattern | Lines | Per line, literal | Per line, RE2 | Block, literal | Block, RE2 |
|---|---|---|---|---|---|
| `zzzzqq` (found nowhere) | 0 | **63.5 GB/s** | 0.73 | 59.6 | 0.71 |
| `\bgoogle\b` (found nowhere) | 0 | 17.7 | 0.67 | 17.0 | 0.70 |
| `Activity` (a capital that is rare) | 157 | 62.9 | 0.72 | 128 | 1.86 |
| `activity`, ignoring case | 157 | 11.1 | 0.72 | 27.5 | 1.86 |
| `#a1f` | 183 | 7.0 | 0.73 | 22.7 | 2.39 |
| `timeout` | 206,450 | 3.6 | 0.81 | | |
| `a` | 773,037 | 2.9 | 1.63 | | |
| `(?i)activity\|error` | 225,762 | 1.25 | 0.80 | | |
| `timeout\|connect\|wifi\|bluetooth\|socket` | 484,181 | 1.03 | 0.98 | | |

- **Where hits are rare it is 10 to 87 times RE2**, which is where the quick filter and the search of a word spend their time. A word found nowhere is a pass of `memchr` for a byte that is not in the text.
- **Choosing the byte from the text matters.** With a table of how common bytes are in logs, `zzzzqq` ran at 16.5 GB/s, `\bgoogle\b` at 4.0 and `activity` ignoring case at 7.0; sampling four places of 1 KB of the text made them 63.5, 17.7 and 11.1.
- **Where hits are many it is a few times RE2 or no better.** `timeout` is in a quarter of the lines, and each hit costs the scan to the end of its line and a new search; `(?i)activity|error` is 1.6 times RE2 and a five-word alternation is the same speed as RE2, which scans for all of its branches at once.
- **For step 3:** use plan A for one to three literals, and give a longer alternation to RE2 as plan C until a matcher that looks for many at once (Teddy, or Aho–Corasick) is built. `PatternPlan::MOST_LITERALS` is 8 now; the planner of step 3 should cap what it hands to this matcher lower, or measure the pattern. A pattern of plan B whose atoms are words uses the matcher as plan A does, ignoring case.
- **A message that matches often is hit-bound:** this is the case where the lines matching are a fifth or more of all, and what the rows cost after it (not the search) is the larger part.

## 5. Where it is used

### 5.1 The message field

The column evaluator of the last design looks at a line's message with `findAll(message)` for each line that reaches a message pattern. The new code, for each message pattern of a layer, makes before the lines are looked at:

- **Plan A:** one pass of the matcher over the block's messages buffer. Each hit is mapped to its line and sets a bit, and with `\b` the bytes around the hit are checked first. The result is an exact bitmap for the pattern: a line matches the pattern if its bit is set.
- **Plan B:** the same pass for the atoms, giving a bitmap of **candidate** lines. A line that is a candidate is tried with RE2 when the evaluator reaches it, and one that is not is a no.
- **Plan C:** nothing: the line is tried with RE2 as now.

`FilterEvaluator::columnMatches` and `columnAnyFound` then ask the bitmap, not RE2, for a plan A pattern. The semantics are untouched: a field a line leaves empty still never matches (an empty message has no hit), and a line that is not logcat is its message. The "plain" patterns, which RE2 asks as one set (`matchesAny`), are asked per plan: A and B patterns by their bitmaps, and the rest as the set they still are.

`ColumnSource` gains the messages as one buffer and the start of each line, as `ColumnBlock` already holds them.

### 5.2 A block that cannot match

Before any line is looked at, a layer whose message patterns are all plan A or B can be decided for the **whole block** from the passes above: if a positive layer has no candidate line at all, no line of the block passes, and the evaluation of the block's lines is skipped, as `excludeByLevels` does for levels. A search for a rare word costs one pass over each block's text and nothing more. (The messages frame is still decoded: skipping that is the Bloom filter of the later work.)

### 5.3 The quick filter and the search are the same code

The quick filter's message box is `Predicate::message`, and the search is a positive filter on `Predicate::line`. Both go through the evaluator, so 5.1 serves the first at once. The second is 5.4.

### 5.4 The search of the whole row

Today a search builds the row of every line (`ShownRow::build`: about a sixth of the time) and runs RE2 on it. A row is, for a logcat line:

```text
<date> <clock> <pid> <tid> <level> <tag> <message>      one space between parts that are not empty
```

The date is one text for the block, the clock changes with every line, and the header from PID to tag is the same for every line of the same PID, TID, level and tag. For a literal L (plan A, or the atoms of plan B), a line matches if L is found:

1. **in the message:** the pass of 5.1;
2. **in the header** (`pid tid level tag` joined): once for each distinct header of the block, a table by the line's header number, as for the tag in the last design;
3. **across the header and the message:** for each space in L, its part before is a suffix of the header, and its part after a prefix of the message. The header test is a table, and the prefix test a compare at the line's message start, only for lines the table lets through.

and a pattern of plan B is then tried on the row built for the **candidate** lines only. The time part is the exception: a literal whose **first character** is a digit, `:`, `.`, `-` or a space might be in the date or the clock (a search for `18.04`, or for `1234`, which is also a PID). That is plan C, the row built for every line, as today. A literal that starts with a letter cannot be in the time.

`ShownRow::build` stays as the oracle and as the fallback. A line that is not logcat is only its message, and so is covered by 5.1.

## 6. What it should give

The matcher is about half of both profiles, and the plan replaces it with a pass at 5 to 20 times its speed. By Amdahl, with zstd and the rest kept:

| | Now | Estimate | Floor (zstd and the rest) |
|---|---|---|---|
| quick, message, a literal found nowhere | 873 ms | about 400 ms | about 300 ms |
| quick, message, `timeout` | 824 ms | about 400 ms | |
| search, a word or an alternation | 1.1 to 1.3 s | about 0.4 to 0.5 s | about 0.35 s |
| search with a regex that has an atom | 1.33 s | about 0.5 to 0.6 s | |
| anything of plan C | as now | as now | |

These are estimates. They assume the matcher is the 5 to 10 times faster plain version; SIMD would lower the matcher's share further, but zstd (20 to 31%) stays, so nothing in this change gets past about 3 times. The block-skipping of 5.2 matters for a rare word on a log with caches: a block with no hit costs one pass and one decode.

## 7. Files

| File | Change |
|---|---|
| `modules/logcat/core/include/iv/logcat/core/PatternPlan.h`, `src/PatternPlan.cpp` (new) | the recognizer, the `FilteredRE2` atoms, the plan of a `TextMatch` |
| `modules/logcat/core/include/iv/logcat/core/LiteralMatcher.h`, `src/LiteralMatcher.cpp` (new) | the plain matcher; later `src/neon/…`, `src/avx2/…`, `src/wasm/…` chosen by CMake |
| `modules/logcat/core/CMakeLists.txt` | the sources; `FilteredRE2` is part of the RE2 already linked |
| `modules/logcat/core/src/FilterEvaluator.cpp`, `FilterEvaluator.h`, `ColumnSource.h` | the plans of the message patterns, the bitmaps, the block-level decision; the messages as one buffer with line starts |
| `modules/logcat/core/src/TextMatcher.*` | unchanged API; a way to ask for a pattern's plan |
| `modules/logcat/engine/src/cache/BlockCodec.*` | `ColumnBlock` exposes the messages buffer and line starts to the source |
| `bench/LoadBench.cpp` | `--search-repeat N`, to take stable medians as `--quick-repeat` does |
| `docs/DESIGN.md` | the evaluator and §9 |

## 8. Steps

Each builds, passes the tests on debug, release and web, and can be committed alone. ASan and TSan run when the whole feature is done.

0. **Baseline.** Done: section 2 and `--search-repeat`. Not done: a log of a different shape, as the generator's text is more random than real logs, and a larger set.
1. **`PatternPlan`.** Done: `modules/logcat/core/.../PatternPlan.h`, with `PatternPlan::of(TextMatch)`, `kind()`, `literals()`, `atoms()`, `potentialMatch(foundAtoms)` and `needsAsciiText()`. The recognizer and the atoms are tested, and nothing uses them yet. What the tests showed is in 4.4.
2. **`LiteralMatcher`, plain.** Done: `modules/logcat/core/.../LiteralMatcher.h`. Its tests are against a plain definition of a hit and against RE2 line by line, and its speed is in 4.5.
3. **The message field**, plans A and B and C, in the column evaluator (5.1). This is the step the quick filter and the search of the message feel.
4. **The block that cannot match** (5.2).
5. **The search of the whole row** (5.4), so the row is built for fallbacks only.
6. **SIMD** per instruction set, if the step 3 to 5 numbers show the matcher is still what costs.

## 9. Verification

| Test | Checks |
|---|---|
| `PatternPlanTest` | Literals, escapes, `\b`, `(?i)`, alternations up to the limit and over it; every pattern that is not a pure literal is not plan A (groups, classes, repeats, anchors, empty branches); atoms of patterns with an AND and an OR; patterns with none are plan C |
| `LiteralMatcherTest` | Every offset of random needles in random haystacks, against `find`; case-folded; empty, one-byte and haystack-edge cases; several literals; non-ASCII bytes |
| **Differential** (the main test) | For random patterns (words, alternations, escapes, `\b`, `(?i)`, regexes with atoms and without) and random blocks of logcat text, including UTF-8 text and the letters `s` and `k` with U+017F and U+212A: the bits of a layer by the new evaluation equal those by RE2 on each line, for the message box and for the search, at every plan |
| `ColumnEvaluatorTest` | The existing differential test, with message and line patterns, passes with the plans on; a block without a hit gives no bits |
| Search of the row | Literals inside the message, the tag, the PID, across `tag` and `message`, across `level` and `tag`, with an empty tag or message, at the end of a row, with a leading digit (plan C), against the row built by `ShownRow` and RE2 |
| Existing tests | All pass unchanged |

Targets, on the 2 GB set, measured as in section 2: search `timeout`, `#a1f` and `ActivityManager` under 0.6 s; a quick message filter for a literal under 500 ms; no pattern slower than now.

### By hand (you)

1. Type a word in the quick filter's message box, and in the search: the same rows as before, sooner.
2. A search for `MyTag Msg` (a tag and the start of a message) finds the same lines as before.
3. A search for a number (a PID, a time) finds the same lines: it takes the old path.
4. `(?i)` and a pattern with a class, a repeat or an anchor still work.

## 10. Risks and open questions

- **Equivalence with RE2** is the whole risk. The recognizer is conservative, the atoms are RE2's, and the differential test runs on text that makes the folding and UTF-8 corners likely. Anything the plan cannot prove is plan C.
- **The time part of the row.** A literal that starts with a digit goes the slow way. Real searches for a number are common (a PID, an error code), so if it matters, the next step is to look for the number in the time text of the candidate lines only.
- **Many branches.** More than 8 literals are plan C. A multi-literal matcher (Teddy, or Aho–Corasick) would take them, and is added only if a benchmark asks for it.
- **The messages frame is still decoded** for every block: zstd is 20 to 31% of the time here and stays. The Bloom filter of the text of a block, which would skip the decode for rare words, needs a new frame and a format number, and is the next design if this one is not enough.
- **Question for you:** is it acceptable that a search starting with a digit is not faster? The alternative, looking at the time text of the candidates, is more work and not needed for a first version.

## Appendix: rows from columns, with Highway (a prototype, 2026-12-10)

A side experiment, for the fallback of 5.4 and for plan C: make the row text of every line of a block from its columns, as fast as possible, and see whether SIMD with [Highway](https://github.com/google/highway) 1.3.0 helps. The code is `bench/proto/rowtext/` (target `iv_rowtext_proto`, off by default: `cmake -DIV_BUILD_SIMD_PROTO=ON`, which fetches Highway). It makes what `ShownRow::build` makes, all the rows of a block joined by `\n` in one buffer with where each starts, and the test is that every block comes out the same bytes as the reference.

103 blocks of 1 MB, 809,870 lines, from `build/logs/000.log`, on one thread of the M4 (Highway chose NEON). Output 104.6 MB. Fastest of 15, the ways interleaved:

| Way | Time | Rows | A line |
|---|---|---|---|
| reference: a `LogLine` and `ShownRow::build` for each line (what search does now) | 52.2 ms | 2.00 GB/s | 64.4 ns |
| scalar, two passes (sizes, then write), `memcpy`, the clock from a table of digit pairs | 23.3 ms | 4.48 GB/s | 28.8 ns |
| **plain C++, the same with 16-byte wide copies** | **11.9 ms** | **8.79 GB/s** | **14.7 ns** |
| Highway, the same with wide copies by vectors | 13.3 ms | 7.88 GB/s | 16.4 ns |

- **Rebuilding rows is 4 to 4.4 times faster** than the code the filters use now, and all outputs are byte for byte the reference.
- **Most of it is not SIMD.** Two thirds of the gain is from not building a `LogLine` and a `std::string` for each line: two passes over the columns, with the size of each row known before it is written (2.2 times). The rest is the copy: a copy that rounds its size up to a whole vector, written into the room the next text overwrites, is a load and a store for most texts, and no call to `memcpy`. That is another 1.9 times.
- **Highway did not beat plain C++ here.** On NEON a vector is 16 bytes, as in the plain version, whose fixed-size `memcpy`s the compiler turns into the same loads and stores; Highway adds the vector's width read at run time. The two are within 10%. What Highway offers is the same code on wider vectors (32 bytes on AVX2, 64 on AVX-512), and one source for NEON, x86 and WASM SIMD128. That could win on your Xeon, where the plain version stays at 16 bytes unless written for it. It cannot be seen on this machine.
- **What it is worth to search:** about 64 ns a line of the 1.15 s search is the row (a sixth of it, as the profile of section 2 had). At 15 ns it would be about 0.1 s of it, on 6 workers. A search that avoids the row (5.4) gains more; this is for what falls back, and for any caller that wants text rows.
- **What was not tried:** SIMD for the clock (12 bytes a line from a table is already cheap), for the sizes (a gather, which is slow on NEON), and the header of a row made once for each distinct PID, TID, level and tag, rather than for each line.
- **For step 6 of this design:** do not take Highway for the 16-byte case. Write the literal matcher in plain C++ with wide operations first, and add Highway only if a benchmark on AVX2 hardware shows the wider vectors pay.
