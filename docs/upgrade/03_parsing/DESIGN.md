# Phase 3: lines that do not parse — design

**Status:** draft, awaiting review.

Step 3 of [../INTENT.md §9](../INTENT.md#9-order-of-work): lines that are not logcat are kept and shown (§4). The timestamp is also split into its **date** and its **clock time**, which is what the cache of phase 4 stores apart (one date per block). Guessing the year is deferred ([../INTENT.md §4.1](../INTENT.md#41-guessing-the-year-deferred)). The cache will store times without a year: one date per block, as written ([../INTENT.md §6.1](../INTENT.md#61-format)). The code below is pseudocode: it fixes names and shapes, not every detail.

The UI changes in one way: rows that are not logcat now appear, greyed out. See [ui-mockup/index.html](ui-mockup/index.html).

## 1. Summary

### 1.1 Why

| | As-is | To-be |
|---|---|---|
| A line that is not logcat | Dropped: never shown, filtered or searched; it counts towards line numbers | Shown, greyed out, with its whole text as the message and level unknown; it still counts |
| `--------- beginning of crash` and the like | Invisible | Visible where they are, between the lines around them |
| A filter on such a line | Never applies | Conditions on the message, and search, can match; conditions on time, PID, TID, level or tag never do. So pressing a level button hides them: the user chooses with the filters. |
| Its look | — | The faint text color, apart from the dim of verbose and debug lines |
| Copy | Skips it | Copies it exactly as written |
| The timestamp of a line and a row | One field, `time`: `[YYYY-]MM-DD HH:MM:SS.mmm` | Two fields: `date` (`MM-DD` or `YYYY-MM-DD`) and `clockTime` (`HH:MM:SS.mmm`). Shown as today, as one timestamp. |

### 1.2 Philosophy

- Every line of a file is a row candidate.
- A line that does not parse is a row with only a message.
- Filter rules stay as they are; an empty field never matches.
- Parsing has one entry point that never fails.
- The line as written is never changed.
- Rows that are not logcat look different from verbose and debug rows.
- A timestamp is a date and a clock time, kept apart.
- What the user sees of a timestamp does not change.

## 2. High-level design

```mermaid
flowchart LR
    B["Block bytes"] --> P["LogLineParser::read<br/>never fails"]
    P -->|logcat| L1["LogLine<br/>all fields"]
    P -->|not logcat| L2["LogLine<br/>level unknown<br/>message = text"]
    L1 --> E["FilterEvaluator<br/>(layers)"]
    L2 --> E
    E --> R["readRows<br/>Row"]
    R --> S["RowSource::style<br/>faint if unknown"]
```

Today `parse` returning nothing makes the evaluator and `readRows` skip the line. With `read`, both see every line. The filter rules need no change: a condition on an empty field already never matches, and a level condition never names `LOG_LEVEL_UNKNOWN`.

## 3. Low-level design

```mermaid
classDiagram
    class LogLineParser {
        +parse(string_view)$ optional~LogLine~
        +read(string_view)$ LogLine
    }
    class LogLine {
        +date
        +clockTime
        +pid
        +tid
        +LogLevel level
        +levelText
        +tag
        +message
        +text
    }
    class RowStyle {
        +optional~MarkColor~ mark
        +bool wholeRow
        +bool dim
        +bool faint
    }
    class Row {
        +TextRange date
        +TextRange clockTime
        +TextRange pid
        +TextRange message
    }
    class RowText {
        +of(Row, TextRange)$ string_view
        +time(Row)$ string_view
    }
    LogLineParser ..> LogLine
    RowText ..> Row
```

| Type | Change |
|---|---|
| `LogLineParser::read` (new) | Returns `parse`'s result for a logcat line. Otherwise it returns a `LogLine` with `level = LOG_LEVEL_UNKNOWN`, `message = text` = the whole line without `\r`, and every other field empty. |
| `LogLineParser::parse` | Still says whether a line is logcat. Sets `date` and `clockTime` instead of `time`. |
| `LogLine` | `time` → `date` (`MM-DD` or `YYYY-MM-DD`, as written) and `clockTime` (`HH:MM:SS.mmm`, as written). Both empty for a line that is not logcat. |
| `Row` (api) | `time` → `date` and `clockTime`, as ranges into `line` |
| `RowText::time` (new) | The whole timestamp: from the start of `date` to the end of `clockTime`, which are next to each other in the line. Empty for a line that is not logcat. Used where `time` was shown. |
| `BlockProcessor::evaluate`, `readRows` | Use `read`. No line is skipped any more. |
| A row that is not logcat | `date`, `clockTime`, `pid`, `tid`, `levelText` and `tag` are empty ranges, `message` covers the whole line, and `level` is `LOG_LEVEL_UNKNOWN`. |
| `RowStyle` (ui-kit) | New `faint` flag: drawn in the faint text color. A mark takes its place, as for `dim`. |
| `RowSource::style` | `faint` for `LOG_LEVEL_UNKNOWN` |
| `BookmarksUpdate`, `RowMarks`, CLI `Report` | Use `read`, so these lines can be bookmarked, colored and printed |

## 4. Pseudocode

### 4.1 Parsing

```cpp
// LogLineParser.cpp
LogLine LogLineParser::read(const std::string_view i_line) {
  if (std::optional<LogLine> parsed = parse(i_line)) {
    return *parsed;
  }
  std::string_view text = i_line;
  if (text.ends_with('\r')) {
    text.remove_suffix(1U);
  }
  LogLine line;          // level LOG_LEVEL_UNKNOWN, other views empty
  line.text = text;
  line.message = text;
  return line;
}
```

In `parse`, the date is the digits and dashes it already checks, and the clock time is the field after them, which it already takes:

```cpp
line.date = text.substr(0, dateEndIdx);   // "12-06" or "2026-12-06"
line.clockTime = clock;                   // "00:03:18.043"
```

`Row`'s ranges are offsets into its line. An empty view converts to `{0, 0}`, so `rangeOf` in `readRows` needs no special case when it is given the line's own `text`.

```cpp
// RowText
static std::string_view time(const Row& i_row) {
  if (i_row.clockTime.length == 0U) return {};
  const uint32_t end = i_row.clockTime.offset + i_row.clockTime.length;
  return std::string_view(i_row.line).substr(i_row.date.offset,
                                             end - i_row.date.offset);
}
```

### 4.2 Evaluating and reading rows

```cpp
// BlockProcessor::evaluate: the loop over lines
const LogLine parsed = LogLineParser::read(text);   // was: parse, skip on nullopt
for (layer from i_from) { ... isVisible(parsed) ... }  // unchanged

// BlockProcessor::readRows
const LogLine parsed = LogLineParser::read(text);   // was: parse, continue on nullopt
rows.push_back(Row{...});                           // unchanged
```

`LayeredBlock::passed` loses "a line that does not parse passes none". With every layer empty, every line passes, and the log shows every line of the file.

### 4.3 Style

```cpp
// RowSource::style, after the mark and before dim
} else if (row->level == LOG_LEVEL_UNKNOWN) {
  style.faint = true;
} else {
  style.dim = row->level == LOG_LEVEL_VERBOSE || row->level == LOG_LEVEL_DEBUG;
}
```

The table draws a `faint` row's text in the `faint` color token, where it draws a `dim` row's in `dim`.

## 5. Files to change

| File | Change |
|---|---|
| `modules/logcat/core/include/iv/logcat/core/LogLineParser.h`, `src/LogLineParser.cpp` | `read`; `date` and `clockTime` (§4.1) |
| `modules/logcat/core/include/iv/logcat/core/LogLine.h` | `time` → `date`, `clockTime` |
| `modules/logcat/api/include/iv/logcat/api/Row.h`, `RowText.h` | `time` → `date`, `clockTime`; `RowText::time` |
| `modules/logcat/ui/src/RowSource.cpp`, `DetailPanel.cpp`, `Highlighter.cpp` | `RowText::time(row)` where `row.time` was shown or highlighted |
| `modules/logcat/engine/src/BlockProcessor.cpp` | `read` in `evaluate` and `readRows` (§4.2); `date` and `clockTime` ranges |
| `modules/logcat/engine/src/LayeredBlock.h` | Comment: every line can pass |
| `modules/ui-kit/include/iv/ui/TableSource.h` | `RowStyle::faint` |
| `modules/ui-kit/src/…` (the table's row drawing) | Draw `faint` rows in the `faint` token, as `dim` uses `dim` |
| `modules/logcat/ui/src/RowSource.cpp` | `faint` for `LOG_LEVEL_UNKNOWN` (§4.3) |
| `modules/logcat/app/src/bookmarks/BookmarksUpdate.cpp`, `src/rows/RowMarks.cpp` | `read` instead of `parse` |
| `apps/cli/Report.cpp` | `read` instead of `parse` |
| `bench/RowChecker.*` | A row with level unknown must be one of the generator's lines that are not logcat; it has no marker to check |
| `scripts/log_gen.py` | `rows` counts every line, so `totals.txt` matches what the engine shows; docstring updated |
| `scripts/test_log_gen.py` | The same |
| `tests/CMakeLists.txt` | CLI tests: `Sample.log`'s first line is now a row (§6.3) |
| `docs/INTENT.md` | §4, "Lines that do not parse": shown greyed out, matched on the message only |
| `docs/DESIGN.md` | Parsing section: `read`, and rows that are not logcat |

## 6. Verification

### 6.1 Core

| Test | Checks |
|---|---|
| `LogLineParserTest`: date and clock time | `12-06 00:03:18.043 …` gives date `12-06`, clock time `00:03:18.043`; `2026-12-06 00:03:18.043 …` gives date `2026-12-06`; existing checks of `time` become checks of both |
| `RowText` (in an api or engine test) | `time(row)` is `12-06 00:03:18.043` for a logcat row, and empty for one that is not |
| `LogLineParserTest`: read | A logcat line gives the same fields as `parse`. `--------- beginning of crash`, an empty line, `    at Foo.bar(Foo.java:1)` and a cut line `11-29 09:21` give level unknown, `message == text`, other fields empty. A trailing `\r` is dropped. |
| `FilterEvaluatorTest`: not logcat | A positive message filter keeps it, a positive tag, PID, TID or level filter hides it, a negative tag filter leaves it, a search pattern on `line` finds it, the empty layer passes it |

### 6.2 Engine and app

| Test | Checks |
|---|---|
| Session: lines that do not parse are rows | A file of logcat lines and `--------- beginning of crash`: the row count equals the line count; the marker's row has level unknown and its text as message |
| Session: a tag filter hides them, a message filter can keep them | As in §6.1, through the engine |
| Session: search finds them | Layer 3 on `beginning of crash` finds the marker |
| Copy | A copied marker row gives its line exactly |
| `RowMarksTest` | A color filter on the message marks such a row; one on the tag does not |
| `BookmarksUpdateTest` | Such a row can be bookmarked, and a tag filter hides it |
| Existing tests | Row counts that assumed dropped lines now include them, and checks of `time` use `RowText::time` or the two new fields; nothing else changes |
| Highlighter | A quick filter on the time column still highlights within the whole timestamp |

### 6.3 CLI and bench

`Sample.log` has 4 lines; the first, `--------- beginning of main`, is not logcat. Its expectations change only by that line:

| Test | Was | Becomes |
|---|---|---|
| `cli_loads_a_file`, `…_several_files`, `…_missing_file` | rows 3, 6, 6 | rows 4, 8, 8 |
| `cli_prints_rows` (from row 1, 2 rows) | W, I | D, W |
| `cli_prints_the_last_page`, `cli_rejects_too_many_rows` | rows 3 | rows 4 |
| `cli_prints_rows_across_files` (from row 2, 2 rows) | I of file 1, D of file 2 | W, I of file 1 |
| `cli_filters_out_a_tag` (negative MNLD) | 1 row: I | 2 rows: the marker, I |
| Filters with a positive, level, PID or quick condition | — | unchanged: the marker fails them |
| `cli_marks_matching_rows` | 3 rows | 4 rows: the marker first, without marks |
| Search tests (`cli_counts_hits`, `cli_search_can_ignore_case`, …) | — | unchanged: no pattern used there is found in the marker |

Rows print as today. A marker row prints its file and line number and its whole text, like any row. `iv_bench`: the row totals of `log_gen.py` count every line, and the checker accepts rows that are not logcat. Load time is not expected to change.

### 6.4 By hand (you)

1. Desktop: open a log with `--------- beginning of …` lines and a crash; the markers show in faint grey where they are; a level button hides them; a message filter or search can find them; copy one.
2. Compare with the mockup in light and dark mode.
3. Web: the same, in your browser.
