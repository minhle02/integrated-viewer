# Engine search: design

This file tells how the engine does what [INTENT.md](INTENT.md) asks. The search is one more filter layer. It uses the layers, panels, and evaluator of [the filters design](../engine-filters/DESIGN.md). This file tells only what is special to the search. It also tells how the engine finds text quickly.

## 1. Summary

This section gives the main points of the search.

- The search is the layer `LAYER_SEARCH`. A **layer** is one stage of filtering. The filter list, the quick filter and the search are layers. The layer has one positive filter on `Predicate::line`, which is the search line: the row with a `:` after the tag.
- When **Re** is off, the app turns the text that the user typed into one RE2 pattern (3.3). Words become a pattern with separator classes between them. When **Re** is on, the app sends the text as it is. The engine does not know about words.
- Its results go to the panel `PANEL_SEARCH`. A **panel** is the list of lines that pass one layer. The log is one panel, and the search results are another.
- The app sends `SetLayer` with `LAYER_EXTENT_SHOWN`. The session then gives the layer a **limit**: the number of blocks that the log has taken at that moment.
- A block after the limit fails the layer. The engine does not evaluate its lines.
- This limit makes the snapshot.
- The quick filter on the message and the search use the same evaluator.
- Before the evaluator looks at the lines of a block, it makes a **plan** for each text pattern. A plan is a way to search for one text pattern. A plan lets a fast literal search answer for RE2. Or it tells RE2 which lines to look at.
- RE2 stays the authority. A plan gives the answer of RE2. If it cannot, the engine does not use the plan.

## 2. Sequences

This section shows the steps of a search and of a click on a result.

### 2.1 Search

```mermaid
sequenceDiagram
    actor U as User
    participant UI
    participant A as App
    participant IM as InputManager
    participant S as Session
    participant W as Thread pool
    participant P as Ports

    U->>UI: type a pattern, push Enter
    UI->>A: SearchPressed
    A->>A: Re off: SearchPattern::words. Re on: the text as it is
    A->>IM: SetLayer (LAYER_SEARCH, the pattern, LAYER_EXTENT_SHOWN)
    alt empty or bad pattern
        IM-->>A: error, the search before it stays
    else good pattern
        IM->>S: SetLayer
        S->>S: limit = blocks shown, new search panel (view + 1)
        S-->>A: PanelProgress (search, 0 rows)
        loop each block before the limit that has rows
            S->>W: read the block again
            W->>P: read
            P-->>W: bytes
            W->>W: evaluate the layers
            W-->>S: BlockRechecked
            S-->>A: PanelProgress (search: lines looked at, hits)
        end
        S-->>A: PanelFinished (search), at the limit
        A->>IM: FetchRows (search, first, count)
        IM->>S: FetchRows
        S-->>A: RowsReady (search)
        A-->>UI: results panel
    end
```

- The panel finishes at its limit. This also happens while the load continues.
- When the user pushes Enter again, the engine makes a new limit and a new view.
- A change of the filter layers keeps the limit of the search. The engine does the search again on the same blocks, with the new filters.
- The app can send `FetchRows` for the search panel at any time. This includes the time while the search runs.

### 2.2 Click a result

```mermaid
sequenceDiagram
    actor U as User
    participant UI
    participant A as App
    participant IM as InputManager
    participant S as Session

    U->>UI: click a result
    UI->>A: ResultClicked (LineId)
    A->>IM: FetchRows (log panel, anchored on LineId)
    IM->>S: FetchRows
    S->>S: row = the shown lines before this line
    S-->>A: RowsReady with the row number of the anchor
    A-->>UI: log scrolled, the line selected
```

The engine has no separate "jump" request. A fetch with an anchor does the work.

## 3. Row text and the pattern

This section names the classes that make row text. It also tells how the app makes the pattern of a search.

### 3.1 Row text

Three classes make text from the fields of a `LogLine`. Each pipeline uses the same classes. So the text pipeline and the cache pipeline give the same text.

| Class | Module | Text | Used by |
|---|---|---|---|
| `LogLineReconstructor` | core | the search line: the parts with one space between them, empty parts left out, and `:` after the tag part | the evaluator, for `Predicate::line`, and `FilterMarker` |
| `LogcatLine` | core | the `threadtime` line: `MM-DD HH:MM:SS.mmm  PID  TID L TAG     : message` | `BlockProcessor::rowsOf`, for `Row::line`, and the copy |
| `TextFinder` | core | the spans where a pattern is found, up to 32 | `Highlighter` in the app |

- `LogLineReconstructor::build` can also give the place of each part (`ShownParts`). The highlighter uses this to put a span of the row on the correct cell.
- `CopyLine` in the app gives what a copy puts on the clipboard. It is the `LogcatLine` text.

### 3.2 The search line

`LogLineReconstructor` writes the `:` directly after the tag part, then one space before the message:

```text
11-29 00:00:00.001 16320 16329 I WindowManager: Start activity
```

- The `:` is in no part. The tag part ends before it. The message part starts after the space that follows it.
- When the tag is empty, the tag part has length 0, and ` :` follows the level: `I : Start activity`.
- A line that is not logcat has only its message part. `LogLineReconstructor` adds no `:` to it.
- The highlighter cuts each span to the part of its cell. So a span that covers the `:` marks the end of the tag cell and the start of the message cell. The `:` itself has no cell.

### 3.3 The pattern of a search

When **Re** is off, `SearchPattern` in the app turns the text that the user typed into one RE2 pattern. When **Re** is on, the app sends the text as it is. The engine and the highlighter get this pattern. They do not know about words.

```cpp
class SearchPattern {
 public:
  // Re off: the words of the text, in order (INTENT 2.2).
  static std::string words(std::string_view i_text);
  // Each ASCII punctuation mark escaped. For a text that has no words.
  static std::string literal(std::string_view i_text);
};
```

`words` divides the text at whitespace and at the separators of INTENT 2.2. It drops the empty words. Then:

- No words: the result is `literal(text)`.
- One word: the result is the word. A word has no ASCII punctuation, so it needs no escape.
- Two or more words: the result is the words with `SEP` between them. `SEP` is this RE2 class:

  ```text
  [\s`~!@#$%^&*()\-=+\[{\]}\\|;:'",.<>/?]+
  ```

The pattern has no `\b`. A word before `SEP` must end a word of the line. A word after `SEP` must start a word of the line. So the first word can be the end of a word, the last word can be the start of a word, and each other word is a full word. These are the rules of INTENT 2.2.

- With **Re** on, the match is exact, so the app does not read words. A regular expression of literals between `|`, such as `timeout|connect`, gets plan A all the same (4.2). Plan A finds each literal with the literal search, and the answer is exact.
- `SearchState` keeps the pattern that it sent. The highlighter of the results panel uses that pattern.

| Re | Typed | Pattern | Plan (section 4) |
|---|---|---|---|
| off | `timeout` | `timeout` | A |
| off | `WindowManager: Start` | `WindowManager` `SEP` `Start` | B |
| off | `->` | `\-\>` | A |
| on | `timeout\|connect` | `timeout\|connect` | A |
| on | `Zygote Class\|timeout` | `Zygote Class\|timeout` | A |
| on | `Zygote: \w+` | `Zygote: \w+` | B |

A pattern of one word has only a literal. So it gets plan A. A pattern of two or more words gets plan B. Its atoms are the words of 3 bytes or more.

## 4. Plans

This section tells how the engine plans each text pattern.

The evaluator makes one plan for each text pattern when it compiles the filters. The pattern is the same for each block. So the engine examines it one time.

```mermaid
flowchart TD
    P["TextMatch: pattern, ignoreCase"] --> R{"only literals?"}
    R -->|yes| A["Plan A: literals only<br/>the literal search is the answer"]
    R -->|no| F{"required atoms?<br/>(FilteredRE2)"}
    F -->|yes| B["Plan B: atoms first,<br/>then RE2 on the candidate lines"]
    F -->|no| C["Plan C: RE2 on each line"]
```

### 4.1 Classes

```mermaid
classDiagram
    class PatternPlan {
        +MOST_LITERALS = 8
        +SHORTEST_ATOM = 3
        +literals() PlanLiteral[]
        +needsAsciiText() bool
    }
    class PlanLiteral {
        +bytes
        +caseless
        +wholeWord
    }
    class LiteralMatcher {
        +scan(text) Scan
        +contains(text) bool
    }
    class MessagePatterns {
        +MOST_LITERALS = 3
        +prepare(block)
        +ask(pattern, line) Answer
        +askAny(line) Answer
    }
    class RowPatterns {
        +prepare(block)
        +ask(pattern, line) Answer
        +askAny(line) Answer
    }
    class FilterEvaluator {
        +mayPass(layer, block)$ bool
        +messageStats()
        +rowStats()
        +rejectedBlocks()
    }
    PatternPlan --> PlanLiteral
    MessagePatterns --> PatternPlan
    MessagePatterns --> LiteralMatcher
    RowPatterns --> PatternPlan
    RowPatterns --> LiteralMatcher
    FilterEvaluator --> MessagePatterns
    FilterEvaluator --> RowPatterns
```

All of these classes are in `modules/logcat/core`. `Answer` is `Yes`, `No`, or `Ask`. On `Ask`, the evaluator uses RE2 on the line. It did so before the plans. So each answer is the answer of RE2.

### 4.2 Plan A: only literals

`PatternPlan` reads a pattern as **only literals** if the pattern has the form below. An optional `(?i)` comes first. Then come one or more branches, with `|` between them. Each branch has only:

- characters that mean themselves,
- `\` before an ASCII punctuation mark (what `SearchPattern::literal` writes),
- `\b` at the start or the end of the branch.

It does not accept groups, classes, repeats, `.`, anchors, `{`, `}`, `\d`, an empty branch, or `\` before a letter, a digit or `_`. It accepts no more than 8 branches. If `PatternPlan` does not know one part of the pattern, the pattern is not plan A.

### 4.3 Plan B: required atoms

RE2's `FilteredRE2` gives the strings that a match must contain. It gives them in lower case, as an AND/OR tree of **atoms**. A line is a **candidate** only if the tree is true for that line. RE2 then decides on each candidate.

- An atom has 3 bytes or more (`SHORTEST_ATOM`). A shorter atom is in nearly each line. A character that is not ASCII takes 2 bytes or more. So `caf.é+` has only the atom `caf`.
- If one branch has no atom, the pattern has no atom. For example, `hello.+|wor+ld` is plan C. The reason is that `wo` and `ld` are too short.
- A pattern with no atom (`.*`, `\d+`) is plan C.

### 4.4 Case and characters that are not ASCII

The literal search folds case for ASCII letters only. RE2 with `(?i)` also folds U+017F (long s) to `s`, and U+212A (Kelvin sign) to `k`. `PatternPlan::needsAsciiText()` is true when this difference can change the answer. This is so for a caseless literal with `s` or `k`. It is also so for a caseless atom with `s` or `k`. The engine does not use such a plan on a block that has a byte of 0x80 or more.

### 4.5 The literal matcher

`LiteralMatcher` finds one or more byte strings in a buffer, and gives the hits in order.

- It finds the rarest byte of the literal with `memchr`, then compares the rest of the literal. For a caseless letter, it looks for both cases. It does this 8 bytes at a time.
- For a text of 16 KB or more, it chooses the rare byte from samples of the text. It takes 4 parts of 1 KB each. For a shorter text, it uses a table of how frequent each byte is in logs.
- A hit never crosses a newline. A newline is a word boundary, the same as the start and end of a text. So the engine can search the messages of all lines of a block as one text.
- `Scan::next()` gives the next hit. `Scan::skipTo(offset)` continues from an offset. It is for a caller that has what it needs from a line.
- `contains(text)` does not allocate memory. The engine calls it for each text of a dictionary.
- It is plain C++. It has no SIMD code.

### 4.6 The message patterns

`MessagePatterns` holds the patterns on the message for one group of the evaluator. Before the evaluator looks at the lines of a block, `prepare` searches the messages of the block as one text (`ColumnSource::columnMessages()`):

- **Plan A:** it makes a bitmap of the lines that have a hit. The bitmap is the answer: `Yes` or `No`.
- **Plan B:** it searches the atoms and folds case. The lines where the atom tree is true are `Ask`. The other lines are `No`.
- **Plan C:** all lines are `Ask`.

### 4.7 The search line

A search on the search line does not build the search line of each line. A text with **no space and no `:`** can be in only one part of a row. A space ends a part, and the `:` after the tag is in no part (3.2). So `RowPatterns` looks for such a text in the parts, one part at a time:

- in the **messages**, with the pass of 4.6. This pass also covers a line that is not logcat.
- in the **tag**. It searches once for each text of the block's tag dictionary. Then it uses the tag number of each line.
- in the **level letter**.

It does not look in the PID and the TID, because they contain only digits. It does not look in the date or the clock time. A word with a byte that is not a digit, `:`, `.`, or `-` cannot be in them.

`RowPatterns` **narrows** the search for a pattern with a space or a `:` (`D MyTag`, `MyTag: Start`). It does the same for the atoms of plan B. It divides the text into words at each space and each `:`. It looks for the longest word that can not be in the date or the clock time. A row without that word is `No`. The other rows are `Ask`. RE2 decides on the search line that `LogLineReconstructor` builds.

A text with a `:` is never `Yes` from the parts alone. The `:` can be the one after the tag, or a `:` in the message. Only RE2 on the search line can tell.

A pattern of only digits, `:`, `.`, and `-` (a PID, `09:21`, `11-29`) can be in the date or the clock time. All rows are `Ask` for it.

### 4.8 A block that cannot pass

`FilterEvaluator::evaluate` first checks if a positive filter can match a line of the block. It does this with `mayPass`. If no positive filter can match, the evaluator sets no bit. Then it goes to the next block. `rejectedBlocks()` counts these blocks. The check decides in two steps:

1. From the messages only, after `prepare`. A plain filter on the message cannot match if its plan found no hit or no candidate. A filter on more fields cannot match if one of its message patterns cannot match.
2. With the dictionaries. A pattern on the PID, TID, or tag cannot match if no text of the dictionary matches.

The engine rejects a block only if the plans prove that no line can pass. A filter that only hides never rejects a block. The evaluator treats these as "can match":

- the levels,
- a plan that the engine does not use,
- a pattern on the whole row that it does not narrow.

## 5. Rules

This section tells when the engine does not use a plan.

### 5.1 When the engine does not use a plan

The engine uses `Ask` for each line, as RE2 alone does, when:

- the engine looks at fewer than 1 line in 8 (`LOOKED_AT_IN`). This is a layer on top of a narrow layer. RE2 on a few lines costs less than a pass of the full text.
- the pattern has more than 3 literals (`MessagePatterns::MOST_LITERALS`), or more than 64 atoms. Section 7.2 tells why.
- the plan needs ASCII text (4.4), and the block or its dictionaries have a byte of 0x80 or more.
- more than 1 line in 10 has an atom (`BUSY_LINES_IN`). Then RE2 is not slower. The engine does not try the atoms of that pattern again for the next 8 blocks (`SKIP_BLOCKS`).

### 5.2 Where the plans apply

- The plans apply on the **cache path**, where the evaluator reads columns (`ColumnSource`).
- On the **text path** (a file with no cache yet), the engine parses each block into lines. It evaluates each line with `isVisible`. It does not use the plans.
- `isVisible` and `LogLineReconstructor::build` remain the reference. The differential tests compare the column evaluator with them.

### 5.3 Statistics

`FilterEvaluator::messageStats()` and `rowStats()` count how many patterns each plan answered: `literals`, `candidates`, or `regexes`. The tests use them to check that each plan ran where it must. They also check that each plan did not run where it must not.

## 6. Tests

This section lists the tests of the search.

- The plans: on ASCII text, the answer of each plan is the answer of RE2. Where the answer differs on other text, `needsAsciiText()` is true. A prefilter never rejects a text that RE2 matches. These are property tests. They use random patterns and random text with `s`, `k`, U+017F, and U+212A.
- The matcher: the test checks each hit, in order, against a plain definition, on 200 seeds. The tests also cover the edges. These are empty text, a short text, overlaps, case folding, bytes that are not ASCII, newlines, and word boundaries.
- The evaluator: a differential test compares the column evaluator with `isVisible`. It uses 18 message patterns and the whole-row patterns, on random blocks. The whole-row patterns include patterns with a `:`, patterns that cross the `:` after the tag, and patterns that `SearchPattern` makes from words. It also uses patterns that are found nowhere. So the test rejects 30 or more blocks across its seeds.
- Known blocks check each plan. They also check each case where the engine does not use a plan, and each case of a rejected block.
- The search line: the tests check the `:` after the tag, the place of each part, an empty tag, and a line that is not logcat.
- The pattern: the tests check each rule of INTENT 2.2 and 2.3 with RE2 on known search lines. These include the first and the last word, a word in the middle, the order, a pattern with no words, and a copied `threadtime` line. A regular expression goes to the engine as it was typed.

## 7. Results

This section gives the measured speed of the search.

### 7.1 Before and after the plans

The test used a release build, on a MacBook Air M4, with 6 workers. The input was a 2 GB cached set (16.1 M lines, 2.15 GB, caches sealed). Each run started after a rest of 2 minutes or more. The commands are `iv_bench --search P --search-repeat N` and `iv_bench --quick P --quick-repeat N`. The tables show medians.

| Search | Before | After | How |
|---|---|---|---|
| `timeout` | 1,112 ms | **420 ms** | a word in the messages |
| `#a1f` | 1,232 ms | **430 ms** | a word in the messages |
| `zzzzqq` (found nowhere) | 1,273 ms | **318 ms** | a word, blocks rejected |
| `ActivityManager` (a tag) | 1,321 ms | **385 ms** | a word in the tag dictionary |
| `D ActivityManager` (two parts) | 1,375 ms | **443 ms** | narrowed to `ActivityManager`, then RE2 |
| `(?i)activity\|error` | 1,221 ms | **603 ms** | two caseless words, many hits |
| `connect\w+ timeout` | 1,332 ms | 1,246 ms | atoms in too many lines: RE2 |
| `16320` (a PID) | 1,378 ms | 1,284 ms | digits: RE2 |

| Quick filter on the message | Before | After | Plan |
|---|---|---|---|
| `timeout` | 824 ms | **409 ms** | A |
| `zzzzqq` (found nowhere) | 873 ms | **311 ms** | A, blocks rejected |
| `(?i)activity\|error` | 829 ms | **620 ms** | A, two caseless literals |
| `timeout\|connect\|ok\|x` | not measured | 600 ms | RE2 (four literals) |
| `connect\w+ timeout` | 878 ms | 862 ms | B, then RE2 |

- A word search is 2.6 to 4 times faster.
- About 300 ms stays for all patterns. This time goes to the zstd decode, the reads, and one pass of the text.
- Many hits make a pattern slower. `(?i)activity|error` is in a quarter of the lines.
- A pattern that the plans do not help is not slower.

Before the plans, the time of a search was split like this:

- RE2: 46%
- zstd: 20%
- building rows: 17%
- column decode: 6%
- the evaluator: 3%

For the quick filter on a word found nowhere, RE2 took 50% and zstd took 31%.

### 7.2 The literal matcher alone

The test is `iv_literal_proto` (`bench/proto/LiteralBench.cpp`). It ran on one thread of the M4. The input was the 68 MB of messages of one generated file (810,000 lines). The line counts are the same as RE2's for each pattern. The speeds are in GB/s of text.

| Pattern | Lines | Literal | RE2 |
|---|---|---|---|
| `zzzzqq` (found nowhere) | 0 | **63.5** | 0.73 |
| `\bgoogle\b` (found nowhere) | 0 | 17.7 | 0.67 |
| `Activity` | 157 | 62.9 | 0.72 |
| `activity`, caseless | 157 | 11.1 | 0.72 |
| `#a1f` | 183 | 7.0 | 0.73 |
| `timeout` | 206,450 | 3.6 | 0.81 |
| `(?i)activity\|error` | 225,762 | 1.25 | 0.80 |
| `timeout\|connect\|wifi\|bluetooth\|socket` | 484,181 | 1.03 | 0.98 |

- Where hits are rare, the literal search is 10 to 87 times faster than RE2.
- Where hits are many, it is not much faster. With five literals, it has the speed of RE2. This is because RE2 looks for all branches in one pass. This is why `MessagePatterns::MOST_LITERALS` is 3.
- A rare byte that comes from samples of the text is 2 to 4 times faster than a rare byte chosen from the table.

### 7.3 Search of 10 GB

The test used an Apple M4 and a release build, with 4 workers, 5 buffers, and no filters. The input had 80,408,932 rows in 100 files (10.74 GB) on an external USB SSD. The table shows averages of 5 runs. These results are from before the plans.

| Search | First hit | Finished | Hits |
|---|---|---|---|
| `#a1f`, just after the load | 16 ms | 11.13 s | 19,659 |
| `#a1f`, files dropped from the OS cache | 28 ms | 11.14 s | 19,659 |
| `activity\|error`, caseless, files dropped | 18 ms | 11.12 s | 26,107,494 |

- The drive is the limit. A plain read of the files took 11.16 s.
- The peak memory of the process, through the load and three searches, was 65 to 69 MB.
- The counts agree with ripgrep, except 16,176 lines that do not parse. The engine does not search them as logcat lines.

### 7.4 Rows from columns

`iv_rowtext_proto` (`bench/proto/rowtext/`) builds the row text of each line of a block from its columns. It is off by default. Set `-DIV_BUILD_SIMD_PROTO=ON` to turn it on. It ran on 103 blocks of 1 MB (809,870 lines), on one thread of the M4. Each output matched `LogLineReconstructor::build` byte for byte.

| Way | Time | A line |
|---|---|---|
| a `LogLine` and `LogLineReconstructor::build` for each line | 52.2 ms | 64.4 ns |
| two passes (sizes, then write), `memcpy` | 23.3 ms | 28.8 ns |
| two passes, 16-byte wide copies | **11.9 ms** | **14.7 ns** |
| Highway 1.3.0 (NEON), wide copies by vectors | 13.3 ms | 16.4 ns |

- Highway did not do better than plain C++ on NEON. The engine does not use Highway.
- The engine does not use this way of building rows. The plans in 4.7 make most rows unnecessary.

## 8. Known limits

This section lists the known limits of the search.

- **Digits.** The plans do not help a pattern of only digits (a PID, an error code, a time). Such a search takes about 1.3 s on the 2 GB set. To make it faster, the engine must look in the PID and TID dictionaries. It must also read the clock time as numbers.
- **Many literals.** A pattern with more than 3 literals goes to RE2. A matcher that looks for many literals in one pass (Teddy, or Aho–Corasick) could handle them.
- **The decode.** The engine decodes the messages frame of each block. It does so also when it rejects the block. zstd is 20% to 31% of the time. A Bloom filter of the text of each block, in the cache, could skip the decode for rare words. This needs a new frame and a new format number.
- **SIMD.** The literal matcher has no SIMD code yet.
- **Two or more words.** Such a pattern gets plan B. `RowPatterns` counts the lines that have **any** of its words. One frequent word, such as `android` or `for`, makes plan B stop (5.1), and RE2 looks at each line. On a 33 MB log (214,681 lines), `preloading android` as words took 18 ms, and the one word `preloading` took 4 ms. A path that keeps only the lines that have **all** the words, in the parts, then lets RE2 decide, could give the speed of plan A.
