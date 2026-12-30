# Logcat wrap: design

This document describes how the design meets [INTENT.md](INTENT.md). The words text line, wrap, max lines, view and separator have the meanings that INTENT.md gives.

## 1. Summary

This section gives the main idea of the design.

Rows get different heights. The position in a table is a row number and a part of that row, and it stays so. Only the rows near the view have a height that matters, so the table measures only those. The engine, the wire and the requests for rows do not change.

| As is | To be |
|---|---|
| Each row is 20 px tall. `TableScroll` counts in rows. | A row has a height. `TableScroll` asks for the height of a row through `RowHeights`. |
| `CellLine` cuts a message with "…" at the end of the column. | `TextWrap` splits a message into text lines. `CellLine` draws them, and cuts only the last one. |
| A jump finds the place of a row one time. | A jump holds the row in its place until the rows above it are here. |
| The list loads half a view more on each side, counted in rows on the screen. | The list counts the rows that would fit with one text line each. So tall rows do not make it load less. |
| No setting. | `AppState` has the max lines of each view. The Settings page shows them, and `kvstorage` keeps them. |

### 1.1 Philosophy

This subsection lists the principles that the design follows.

- Measure only what is near the view.
- Hold no height longer than one frame.
- A row that is not here is one text line tall.
- The top row is the fixed point. Rows below it move.
- One rule for heights, in one place, for clicks, scrolling and drawing.
- A max of 1 takes the same path as before.
- Rules with no font go in `table-model`, with their own tests.

### 1.2 Decisions

This subsection lists the choices that the design makes, and why.

| Question | Choice | Why |
|---|---|---|
| What is the unit of a height? | One row of 20 px. A row of `n` text lines has the height `(20 + 16 × (n - 1)) / 20`. | `TableExtent::visibleRows` has this unit now. With all heights 1, the arithmetic gives the same results as before. VSCode uses that path. |
| How does the arithmetic get a height? | Each function of `TableScroll` that needs heights takes a `const RowHeights&`. `OneLineHeights` gives 1 for each row, and is the default argument. | A pointer in `TableExtent` could outlive its table, because a drag of the scrollbar keeps a `TableExtent`. |
| What does the scrollbar show? | The position in rows, as now: the row at the top, against the row at the top at the end of the log. | The real height of the log needs the text of each row. That is a read of the whole file. |
| The size of the thumb | `visibleRows / rowCount`, as now. | A thumb that uses the rows in view changes its size at each scroll. |
| Where is the end? | The walk starts at the last row and goes up until the heights fill the view. | It looks at one view of rows at most. |
| The end when the last rows are not here | They count as one text line each. While the view follows, each frame finds the end again. | The view is at the true end one frame after the rows arrive. |
| The end during a drag of the thumb | `TableDrag` keeps the end that it had at the start. | The thumb must not move under the mouse when rows arrive. |
| A jump to a row that is not in view | `TableMemory` holds the row and the position that it got (`TableHold`). Each frame puts it in the middle again. The hold stops when all rows from the top of the view to that row are here. It also stops when the view is at another position, when the user clicks a row, or when the row itself is not here. | The rows above it arrive later and can be tall. Without the hold, they push the row out of the view. |
| A row above the view arrives and is tall | Nothing moves. | The position is from the top row down. |
| The top row arrives and is tall | The part of the row above the edge stays the same part. The rows below it move down. | It occurs only after a scroll past the rows that are held. |
| Who measures? | `TextWrap`, in `ui-kit`. It asks the font for the characters that fit, then it asks `LineBreak` for the break. | Only `ui-kit` knows the fonts. `LineBreak` has no font, so a test checks each rule alone. |
| Why not the word wrap of Dear ImGui? | It treats a space and `. , ; ! ? "` the same. It does not break after `/`, `:` or `=`. It has no rule of the half line. | INTENT.md 3.3 needs other breaks. |
| How long do the text lines of a row live? | One frame, in a `RowWraps` that `VirtualTable::draw` makes. The next frame makes them again. | The key would be the text, the width, the font and the setting. A frame measures about as much text as it draws, so a longer life gains little. |
| How does the table get text to measure? | `TableSource::text(cell)`: the text, or nothing if the row is not here. | `cell()` also finds the highlights and runs the painters. A row that is measured and not drawn does not need them. |
| How many rows load around the view? | `RowsReported::fits` says how many rows of one text line fit. The list uses the larger of `fits` and the rows in view. | With a max of 10, a view can show 6 rows. Half of that is 3 rows, and one move of the wheel passes them. |
| Which column wraps? | `TableColumn::wraps`. Only the message has it. | The kit does not know what a message is. |
| A message column with no room for two characters | One text line. | A column that the user closes must not make each row tall. |
| Where is the setting? | `AppState::maxLines`, one number for each `LogViewKind`. The message is `MaxLinesSet`. | The page and the widget draw one `AppState`, so a change shows in both at once. |
| Where does it stay between runs? | Section `logcat.view`, version 1, keys `pageMaxLines` and `widgetMaxLines`. | One section for each kind of setting, as `logcat.toggles`. |
| A stored value that is not a whole number from 1 to 10 | The default, 1. | A value of a wrong type also gives the default. |
| How does the table draw borders? | `TableSpec::borders`. The line of a row is its last pixel. The line of a column is in the middle of the gap after it, as the edge in the header is. The table draws them over the background of a row and under its text. | They take no room, so heights, clicks and wraps do not change. |
| Why one setting for the borders of all views? | `AppState::tableBorders`, set by `TableBordersSet`, with the key `tableBorders` in `logcat.view`. | The max lines depend on the width of a view. The borders are a matter of taste. |
| Who makes the part of the Settings page? | `LogcatPart`, in `apps/window-common`, beside `AppearancePart`. | The three programs that have a Settings page share it. It says which views the program has. |

### 1.3 Limits

This subsection lists what the design accepts.

- In a log of a few hundred rows, the thumb can move by some pixels when the last rows arrive, because the end becomes known.
- After a fast scroll past the rows that are held, the rows grow when they arrive.
- After new filters, when no row is left at or after the old place, the view shows rows near the end. The last row can be below the view.

## 2. High-level design

This section shows how the data moves between the main parts.

### 2.1 A frame of a table

```mermaid
sequenceDiagram
  participant V as LogView or SearchPanel
  participant R as RowTable
  participant T as VirtualTable
  participant W as RowWraps
  participant S as TableScroll
  participant C as CellLine
  V->>R: draw(maxLines of the view)
  R->>T: draw(spec, source)
  T->>W: make(source, message column, font, width, maxLines)
  T->>S: settle, jump, move, reveal (heights = RowWraps)
  S->>W: of(row)
  W->>W: source.text(row), TextWrap::lines, kept for this frame
  W-->>S: height
  S-->>T: position
  T->>S: visible(position, heights)
  loop each row in view
    T->>W: lines(row)
    T->>C: draw the message on its text lines
  end
  T-->>R: scroll, visible, fits
  R-->>V: RowsReported, if it is news to the list
```

### 2.2 A search result shows in the log

```mermaid
sequenceDiagram
  actor User
  participant L as RowListUpdate
  participant T as VirtualTable
  participant E as Engine
  User->>L: click on a search result
  L->>E: rows from that line on
  E-->>L: rows from that line on
  L->>T: jumpTo = row
  Note over T: hold = row. The rows above are not here,<br/>so each counts as one text line
  T-->>L: RowsReported (visible starts above the row)
  L->>E: the rows in view and around it
  E-->>L: rows
  Note over T: The rows above are here, and some are tall.<br/>The hold puts the row in the middle again, then stops
  T-->>User: the row in the middle of the view
```

### 2.3 A change of the setting

```mermaid
sequenceDiagram
  actor User
  participant P as Settings page
  participant O as OptionCatalog
  participant A as AppUpdate
  participant K as kvstorage
  participant V as The views
  User->>P: 4, in "Max lines per message"
  P->>O: write(logcat, pageMaxLines, 4)
  O->>O: from 1 to 10, else the reason
  O->>A: MaxLinesSet(page, 4)
  A->>A: state.maxLines[page] = 4
  A->>K: PutVersion, PutSetting
  V->>A: state.maxLines, in the next frame
```

## 3. Low-level design

This section shows the classes and the modules.

### 3.1 Modules

| Module | What it gets |
|---|---|
| `table-model` | `RowHeights` and `OneLineHeights`. `TableScroll` with heights. `LineBreak`, the rule of INTENT.md 3.3 |
| `ui-kit` | `TextWrap`. `RowWraps`, private to the kit. `CellLine` for several text lines. The token `ROW_LINE_STEP`, 16. `TableSpec::maxLines`, `TableSpec::borders`, `TableColumn::wraps`, `TableSource::text`, `TableResult::fits` |
| `logcat/app` | `MaxLines`, `MaxLinesSet`, `TableBordersSet`, and the settings of `logcat.view`. `RowsReported::fits`, and its use in `RowListUpdate` |
| `logcat/ui` | `RowTableSpec::maxLines` and `borders`, which `LogView` and `SearchPanel` fill from their input. `RowSource::text` |
| `apps/window-common` | `LogcatPart` |

`logcat/client` calls `TableScroll` without heights, so it gets `OneLineHeights`. It leaves `fits` at 0, so the list counts the rows in view, as before.

### 3.2 Classes

```mermaid
classDiagram
  class RowHeights {
    <<interface>>
    +of(row) double
  }
  class OneLineHeights {
    +of(row) double
  }
  class TableScroll {
    +end(extent, heights)$ ScrollPosition
    +settle(state, extent, heights)$ ScrollState
    +move(state, rows, extent, heights)$ ScrollState
    +isInView(position, row, extent, heights)$ bool
    +reveal(state, row, extent, heights)$ ScrollState
    +center(row, extent, heights)$ ScrollPosition
    +jump(state, row, extent, heights)$ ScrollState
    +visible(position, extent, heights)$ RowRange
    +rowAt(position, height, extent, heights)$ uint64
    +thumb(position, extent, track, end)$ optional~ScrollThumb~
    +atThumb(thumbTop, extent, track, end)$ ScrollPosition
  }
  class LineBreak {
    +end(text, from, fit)$ size_t
  }
  class TextWrap {
    +lines(font, text, width, most, out)$ bool
  }
  class RowWraps {
    +RowWraps(source, WrapSpec)
    +wraps() bool
    +of(row) double
    +lines(row) WrappedText
  }
  class WrappedText {
    span~TextSpan~ lines
    bool cut
  }
  class TableMemory {
    optional~TableDrag~ drag
    optional~TableHold~ hold
  }
  class TableHold {
    uint64 row
    ScrollPosition position
  }
  class TableSource {
    <<interface>>
    +rowCount() uint64
    +style(row) RowStyle
    +text(cell) optional~string_view~
    +cell(cell) TableCell
  }
  class VirtualTable {
    +draw(spec, source, look, memory)$ TableResult
  }
  RowHeights <|.. OneLineHeights
  RowHeights <|.. RowWraps
  TableScroll ..> RowHeights
  RowWraps ..> TextWrap
  RowWraps ..> TableSource : text
  RowWraps ..> WrappedText
  TextWrap ..> LineBreak
  TableMemory *-- TableHold
  VirtualTable ..> RowWraps : one for each draw
  VirtualTable ..> TableScroll
  VirtualTable --> TableMemory
```

### 3.3 The settings

```mermaid
classDiagram
  class LogViewKind {
    <<enumeration>>
    LOG_VIEW_KIND_PAGE
    LOG_VIEW_KIND_WIDGET
  }
  class MaxLines {
    +LEAST$ = 1
    +MOST$ = 10
    +fits(value)$ bool
  }
  class AppState {
    array~uint32~ maxLines
    bool tableBorders
  }
  class MaxLinesSet {
    LogViewKind view
    uint32 lines
  }
  class TableBordersSet {
    bool on
  }
  class AppSettings {
    +VIEW_VERSION$ = 1
    +read(store)$ AppState
    +maxLines(state, view)$ Cmds
    +tableBorders(state)$ Cmds
  }
  class LogcatPart {
    +make(views, read, send)$ OptionPart
  }
  AppState ..> LogViewKind
  MaxLinesSet ..> LogViewKind
  AppSettings ..> MaxLines
  LogcatPart ..> MaxLines
  LogcatPart ..> MaxLinesSet : sends it
  LogcatPart ..> TableBordersSet : sends it
```

`AppView` gives the value of the page to `LogView` and to `SearchPanel`. `LogcatWidgetView` gives the value of the widget to `LogView`.

## 4. Pseudocode

This section gives the main interfaces as short sketches.

### 4.1 The break of a text line

```cpp
// LineBreak.h, in table-model
// Where the text line that starts at i_from ends. i_fit is the end of the
// text that fits in the width, and there is text after it. Always more than
// i_from.
static size_t end(std::string_view i_text, size_t i_from, size_t i_fit);

size_t LineBreak::end(text, from, fit) {
  if (text[fit] == ' ') {
    return the first place from fit on that is not a space;
  }
  const size_t half = from + (fit - from) / 2;
  for (size_t at = fit; at > half; --at) {
    if (text[at - 1] == ' ') return at;
  }
  for (size_t at = fit; at > half; --at) {
    if (isSeparator(text[at - 1]) && !isSeparator(text[at]) &&
        !(at >= 2 && isDigit(text[at - 2]) && isDigit(text[at]))) {
      return at;
    }
  }
  return fit;
}
```

A space and each separator are one byte in UTF-8, and `i_fit` is between two characters. So a break never cuts a character.

Spaces at a break stay at the end of their text line, past the edge, where they do not show.

### 4.2 The text lines of a message

```cpp
// TextWrap.h, in ui-kit
// Adds the text lines of i_text to o_lines, i_most at most. Whether text
// was left out: the last line then leaves room for TextCut::DOTS.
static bool lines(const FontRef& i_font, std::string_view i_text,
                  float i_width, uint32_t i_most,
                  std::vector<TextSpan>& o_lines);

bool TextWrap::lines(font, text, width, most, o_lines) {
  size_t from = 0;
  for (uint32_t line = 1; line < most; ++line) {
    const size_t fit = from + TextCut::fitting(font, text.substr(from), width);
    if (fit == text.size()) {
      o_lines.push_back({from, fit - from});
      return false;
    }
    const size_t end = LineBreak::end(text, from, fit);
    o_lines.push_back({from, end - from});
    from = end;
    if (from == text.size()) return false;  // it ended with spaces
  }
  const CutText last = TextCut::fit(font, text.substr(from), width);
  o_lines.push_back({from, last.length});
  return last.cut;
}
```

`TextCut::fitting` stops at the width, as `TextCut::fit` does, and gives one character at least. So a message of 1 MB costs no more than the text that shows.

If the spaces of a break end the text, no empty text line follows.

### 4.3 The heights of a frame

```cpp
// RowWraps, private to ui-kit
double RowWraps::of(row) const {
  if (m_most == 1) return 1.0;
  const size_t count = lines(row).lines.size();
  return (ROW_HEIGHT + ROW_LINE_STEP * (count - 1)) / ROW_HEIGHT;
}

const WrappedText& RowWraps::lines(row) const {
  if (kept(row)) return the one kept;
  const auto text = m_source->text({row, m_column});
  return keep(row, text ? wrapped(*text) : ONE_LINE);  // not here: one line
}
```

### 4.4 The arithmetic with heights

```cpp
// The position i_rows further down, or up when it is negative.
ScrollPosition walked(position, rows, extent, heights);

ScrollPosition TableScroll::end(extent, heights) {
  double room = extent.visibleRows;
  for (uint64_t row = extent.rowCount; row > 0; --row) {
    const double height = heights.of(row - 1);
    if (height >= room) return {row - 1, (height - room) / height};
    room -= height;
  }
  return {};  // all rows fit
}

ScrollState TableScroll::move(state, rows, extent, heights) {
  const ScrollPosition from = settle(state, extent, heights).position;
  return moveTo(state, walked(from, rows, extent, heights), extent, heights);
}
```

The offset stays from 0 up to but not 1, as now. If a row fits the room exactly, `end` gives the offset 0.

`moveTo` stops at the end and starts to follow there, as now. Two positions compare by row, then by offset, and this order does not need heights.

### 4.5 The jump

```cpp
// VirtualTable::draw, after settle
if (spec.jumpTo) {
  const ScrollPosition before = result.scroll.position;
  result.scroll = TableScroll::jump(result.scroll, *spec.jumpTo, extent, wraps);
  memory.hold.reset();
  if (wraps.wraps() && before != result.scroll.position) {
    memory.hold = TableHold{*spec.jumpTo, result.scroll.position};
  }
}
bodyInput(...);       // a click on a row also stops the hold
scrollbarInput(...);
holdRow(...);

void holdRow(source, extent, heights, memory, result) {
  if (!memory.hold) return;
  if (memory.hold->position != result.scroll.position ||  // the user scrolled
      result.scroll.following || !source.style(memory.hold->row)) {
    memory.hold.reset();
    return;
  }
  memory.hold->position = TableScroll::center(memory.hold->row, extent, heights);
  result.scroll.position = memory.hold->position;
  if (each row from the top of the view to the row is here) memory.hold.reset();
}
```

`center` puts the middle of the row at the middle of the view. If the row is taller than the view, its first text line is at the top.

New filters give the rows new numbers, so the row that is held is not here. This also stops the hold.

### 4.6 The rows to load

```cpp
// RowListUpdate.cpp
// How many rows a view can need: those in it, or those that fit when each has
// one text line.
uint64_t reach(const RowListState& i_state) {
  return std::max(inView(i_state).count, i_state.fits);
}
```

`want` and `seek` use `reach` where they use the number of rows in view to choose how much more to load. `TALLEST_VIEW` limits both numbers.

### 4.7 The part of the Settings page

```cpp
// LogcatPart.h, in apps/window-common
// The Logcat part of the settings page: the max lines, one option for each view
// that the program has, and the table borders.
static options::OptionPart make(
    std::span<const logcat::LogViewKind> i_views,
    const std::function<const logcat::AppState&()>& i_read,
    const std::function<void(logcat::AppMsg)>& i_send);
```

Each option for the max lines is an `OPTION_KIND_INTEGER` with the fallback 1, the minimum 1 and the maximum 10. The Settings page checks the value and shows the reason for a refusal. A reset sends `MaxLinesSet` with 1. The option for the borders is an `OPTION_KIND_BOOLEAN` with the fallback `false`.

## 5. Tests

This section lists what the automatic tests check.

- `LineBreak`: each rule alone. A space before a separator. A space only in the first half. `21.5`, `10:15:02` and `://` stay whole. Several spaces at the edge. No break at all. Korean text. Random texts: the text lines joined give the text, and each one has a character at least.
- `TableScroll`: all tests that exist, with `OneLineHeights`, give the same results. With mixed heights: the end shows the last row at the bottom edge. A move down and the same move up give the first position. The rows in view fill the view. A row taller than the view. 75 million rows.
- `TextWrap`: a text that fits exactly. A cut last text line has room for "…". The max of 1 gives the same result as `TextCut::fit`. Spaces that end a text give no empty text line.
- `VirtualTable`:
  - A click on the second text line of a row selects that row.
  - A highlight that crosses a break draws on both text lines. A hidden highlight colors the "…".
  - A jump keeps its row in view when tall rows arrive above it. A move of the wheel stops the hold.
  - A view that follows stays at the end when a tall row arrives.
  - A change of the max lines or of a column keeps the top row.
  - The highlights of a row that is only measured are not asked for.
  - The borders do not change the rows in view. Each row, also a tall one, has one line under it.
- `RowListUpdate`: with 6 rows in view and `fits` of 50, the list loads the rows around the view from `fits`. With `fits` of 0, it asks for the same rows as before.
- `AppSettings`: both values are the same after a write and a read. A value of 0, 11 or text gives 1. Borders that are not a flag are off.
- `LogcatPart`: 0 and 11 are refused with the reason. An app with no widget has no option for it. The borders go on and off.
- The desktop UI tests, driven: the first setting changes the log and the search results of the Logcat page. The second setting changes the widget only.
- `bench/`: the time to draw a view of long messages, with a max of 1 and of 10.
