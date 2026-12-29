# Logcat painter: design

This document describes how the design meets [INTENT.md](INTENT.md). The words painter, query painter, paint, search line, active search and group have the meanings that INTENT.md gives.

## 1. Summary

A table asks a port, `LogPainter`, for the paints of each row that it draws. The integrated app implements the port with the plugins of the window. The answer is kept, so Lua runs once for a row, not in each frame. Logcat does not know plugins, and plugins do not know logcat: the app of the window connects them.

### 1.1 Decisions

| Question | Decision | Why |
|---|---|---|
| How does a plugin say what to color? | A function for each row, not rules and not line numbers | Any logic is possible, and the cost follows the rows on screen, not the size of the log |
| In what positions? | Bytes, from 1, both ends in, as `string.find` gives them | The result of `string.find` goes straight into a paint |
| In what text? | In a field, or in the search line | A match of the search can cross fields |
| Who finds the matches of a query? | The app, with `find` and `matches` | Lua patterns are not regular expressions. With **Re** off, the search matches words, not the exact text |
| Who reads the groups of a regular expression? | The app | A plugin does not parse RE2 syntax |
| Are the branches of `App.*\|Data` groups? | Yes, when the expression has no capture group | Users do not always write the parentheses. RE2 reads the branches, so a branch can use all of its syntax |
| Where is the answer kept? | In the adapter of the window, not in the app state | It is a cache of a pure question, as the `Highlighter` is. No message and no update changes |
| What is the key of an answer? | The panel and the text of the line | The same text gets the same paint. A new source needs no care |

## 2. Lua API

This section is the contract with the authors of plugins.

```lua
plugin.registerLogcatPainter(function(line, view) return paints end)
plugin.registerLogcatQueryPainter(function(search) return paints end)
plugin.repaintLogcat()
```

| Call | Load | Task | Frame |
|---|---|---|---|
| `plugin.registerLogcatPainter`, `plugin.registerLogcatQueryPainter` | yes | no | no |
| `plugin.repaintLogcat` | no | yes | no |

A plugin registers each painter at most once. A painter runs in the frame place: it cannot wait, and it has the limit of instructions of a call that is not a task.

### 2.1 `line`

| Field | Type | Value |
|---|---|---|
| `time` | string or nil | `"MM-DD HH:MM:SS.mmm"`, as in the line |
| `pid`, `tid` | integer or nil | |
| `level` | string or nil | `"V"`, `"D"`, `"I"`, `"W"`, `"E"`, `"F"` or `"S"` |
| `tag` | string | |
| `message` | string | |
| `text` | string | The search line |

A line that is not logcat has its whole text in `message` and in `text`. Its other fields are nil or empty.

### 2.2 `view`

```lua
view.panel    -- "log" or "search"
view.search   -- nil with no active search, else a query (2.3)
view.quick    -- { levels = {"E"}, pid = q, tid = q, tag = q, message = q }
view.filters  -- the filters that are on, in the order of the user:
              -- { name, kind = "positive"|"negative"|"color", levels,
              --   pid, tid, tag, message, line, color, style }
```

A field that the user did not set is nil. Each `q` is a query. A plugin that changes a table of `view` changes only what its own painter sees.

### 2.3 Query

| Member | Value |
|---|---|
| `pattern`, `ignoreCase` | The RE2 pattern, for the quick filter and the filters |
| `text`, `regex`, `ignoreCase` | For the active search: the text as typed, and the **Re** setting |
| `groups` | Active search only: `{ {from, to}, ... }`, where each group is in `text` |
| `q:find(s, init)` | `from, to` of the first match in `s` at or after `init`, or nothing |
| `q:matches(s)` | `{ {from, to, groups = { {from, to} \| false, ... }}, ... }`, at most 32 matches |

- The groups follow the first rule that applies, as [INTENT.md](INTENT.md) 3.4 says:
  - With **Re** off, `groups` has one entry, which is all of `text`. Each match has one group, which is the match.
  - With capture groups, they are the groups, in the order of their `(`.
  - With branches, each branch is a group. Each match has one group that is not `false`.
  - Else `groups` is empty, and each match has an empty `groups`.
- A group with no part in a match is `false`, so that `ipairs` goes on.
- A match of no characters is not given.

### 2.4 Paints

A painter returns a list, or nothing.

| Key | Value | If not given |
|---|---|---|
| `field` | `"time"`, `"pid"`, `"tid"`, `"level"`, `"tag"`, `"message"` | Positions are in `text` |
| `from`, `to` | Integers | The start and the end of the field |
| `color` | A user color: `"red"`, `"red lightest"`, `"red lighter"`, `"red darker"`, `"red darkest"`, and so for each hue | Required |
| `style` | `"color"` or `"highlight"` | `"color"` |

- A paint with no `field`, `from` and `to` paints the whole row, in all columns. It removes the paints before it.
- Positions out of the text are cut to it. A paint with `to` before `from` does nothing.
- A range that starts or ends inside a UTF-8 character takes the whole character.
- A query painter returns the same list. It uses no `field`, and its positions are in `search.text`. With no `from` and `to`, it paints all of the text.
- A wrong key, type or color name is a Lua error.

### 2.5 Example: the groups of the search

```lua
local COLORS = { "cyan", "orange", "magenta", "green", "yellow" }
local function colorOf(i) return COLORS[(i - 1) % #COLORS + 1] end

plugin.registerLogcatPainter(function(line, view)
  if view.panel ~= "search" or not view.search then return end
  local paints = {}
  for _, match in ipairs(view.search:matches(line.text)) do
    for i, group in ipairs(match.groups) do
      if group and #paints < 64 then
        paints[#paints + 1] = { from = group.from, to = group.to,
                                color = colorOf(i), style = "highlight" }
      end
    end
  end
  return paints
end)

plugin.registerLogcatQueryPainter(function(search)
  local paints = {}
  for i, group in ipairs(search.groups) do
    paints[i] = { from = group.from, to = group.to,
                  color = colorOf(i), style = "highlight" }
  end
  return paints
end)
```

## 3. High-level design

### 3.1 Blocks

```mermaid
flowchart LR
    subgraph Logcat["modules/logcat"]
        UI["ui: RowSource, SearchPanel"]
        Port["ui: LogPainter (port)"]
        App["app: PaintView, SearchState"]
        Core["core: TextFinder, RegexGroups"]
    end
    subgraph Window["apps/integrated-common"]
        Adapter["WindowLogPainter"]
    end
    subgraph Plugin["modules/plugin"]
        Host["host: PluginHost"]
        Lua["lua: LuaPlugin"]
    end
    UI --> Port
    Adapter -->|implements| Port
    UI --> App
    Adapter --> Core
    Adapter --> Host
    Host --> Lua
```

### 3.2 A row is drawn

```mermaid
sequenceDiagram
    participant T as RowSource
    participant A as WindowLogPainter
    participant H as PluginHost
    participant P as LuaPlugin
    T->>A: paint(row, panel)
    alt the answer is kept
        A-->>T: RowPaint
    else
        A->>H: paintLine(line, view)
        loop each plugin with a painter, in list order
            H->>P: paintLine(line, view)
            P-->>H: paints
        end
        H-->>A: paints
        A->>A: resolve and keep
        A-->>T: RowPaint
    end
    T->>T: split the ranges by column
```

### 3.3 When the kept answers go

The adapter drops all kept answers when one of these changes:

- The `PaintView`: the active search, the applied quick filter, or the filters that are on. The adapter compares it in each frame.
- `PluginHost::paintRevision()`. It rises on a reload, on a plugin turned off or on, on a plugin that fails, on a change of an option, and on `plugin.repaintLogcat()`.

It also drops them when it keeps 4096 rows for a panel. A change of the revision asks the window for one more frame.

## 4. Low-level design

### 4.1 Changes by module

| Module | Change |
|---|---|
| `table-model` | `TextPaint` (a `TextSpan` and a `UserLook`). `TextPieces`, a pure function that cuts a cell's text into pieces: plain, hit or paint |
| `ui-kit` | `TableCell` gets `paints`. `CellLine` draws the pieces, for `VirtualTable` and for `PaintedText`, which draws the query copy |
| `logcat/core` | `TextFinder::findGroups`. `RegexGroups`, which gives where each group is in a pattern |
| `logcat/app` | `SearchState` keeps the active text and **Re** setting. `PaintView` and `PaintViews`, which make it from the search and the filters |
| `logcat/ui` | The port `LogPainter`. `RowSource` asks it. `SearchPanel` draws the query copy. `AppViewMemory` and `LogcatWidgetMemory` hold a pointer to the port, which is null with no painters |
| `plugin/core` | `LogLineView`, `LogContext`, `LogQuery`, `LogPaint`, the port `LogMatcher`. `Registry` gets the two functions |
| `plugin/lua` | The three calls, the query values, the reading of paints |
| `plugin/host` | `paintLine`, `paintQuery`, `paintRevision` |
| `apps/integrated-common` | `WindowLogPainter`: implements `LogPainter` with the host, and `LogMatcher` with `TextFinder` |

### 4.2 Interfaces

```cpp
// modules/logcat/app: what painters may read besides the row.
struct ActiveSearch {
  std::string text;     // as typed
  bool regex = false;
  TextMatch pattern;    // what the engine has
};
struct PaintView {
  std::optional<ActiveSearch> search;
  Predicate quick;                  // FiltersState::applied.quick
  std::vector<FilterItem> filters;  // those that are on
};

// modules/logcat/ui: the port.
enum PaintPanel : uint8_t { PAINT_PANEL_LOG = 0, PAINT_PANEL_SEARCH,
                            PAINT_PANEL_MAX };
struct RowPaint {
  std::optional<ui::UserLook> row;  // the whole row
  std::vector<ui::TextPaint> spans; // in the search line, in order of paint
};
class LogPainter {
 public:
  virtual ~LogPainter() = default;
  virtual void see(const PaintView& i_view) = 0;  // once for a frame
  // Valid until the next call.
  virtual const RowPaint& row(const Row& i_row, PaintPanel i_panel) = 0;
  // Empty with no paint: the header shows no copy.
  virtual std::span<const ui::TextPaint> query() = 0;
};
```

The plugin module has its own types with the same content, because it does not depend on logcat. `WindowLogPainter` converts between them.

### 4.3 From the search line to the columns

`LogLineReconstructor::build` gives the search line and the place of each field in it. `RowSource::cell` keeps the part of each paint that is inside the field of the column, as `Highlighter` does for a search hit. So the `:` and the joining spaces belong to no column, and the line number column takes only the paint of a whole row.

A paint with a `field` becomes a range of the search line in `plugin/lua`, from the place of the field.

### 4.4 Drawing

- A row with a whole-row paint takes it as `RowStyle::look`, in place of the filter look. It shows no hits.
- `TextPieces` takes the hits and the paints of a cell. A paint is over a hit. A later paint is over an earlier one.
- A **Highlight** piece fills its background and draws its text in black or white.
- A **Color** piece draws its text in the color. On a highlighted row or a hit, it first fills the background of the log, or the selection color on a selected row.
- A cut cell draws `…`. If a paint is in the part that is cut off, the dots take the look of the last such paint. If not, they take the hit look, as now.

### 4.5 The active search

`SearchState` gets `active` (text and **Re**) and `sentRegex`. `SearchPressed` keeps `sentRegex` with `sentText`. `SearchReplied` with no error moves both to `active`. A search that is cleared has no `active`. The TypeScript UIs do not change.

### 4.6 Groups

`RegexGroups::of(pattern)` scans RE2 syntax: `(`, `(?P<name>` and `(?<name>` start a group. `(?:` and flags do not. It skips escapes, `\Q…\E` and character classes. If its count is not the count of RE2, it gives no groups, so the query gets no paint and never a wrong one.

**Branches.** When the pattern has no capture group, `RegexGroups` cuts it at each `|` that is in no group, class, escape or `\Q…\E`. No branch can be empty. Flags at the start, such as `(?i)`, stay before the first branch. Flags that are set later, out of all groups, give no groups, because the parentheses would end their reach.

For branches, `matches` searches with `(a)|(b)`: each branch in parentheses. So the capture groups of RE2 say which branch matched, and the rest of the code does not know the difference. If RE2 does not count one group for each branch, there are no groups. The search itself does not change.

With **Re** off, the adapter does not call `RegexGroups`: there is one group.

### 4.7 Errors and limits

- An error in a painter turns the plugin off and goes to its log. The other painters go on.
- Matches of one call: 32 (`TextFinder::MOST`).
- Paints that one painter returns for a row: 64. More is an error.
- Kept rows: 4096 for each panel.

## 5. Targets

Use a release build to measure. These numbers are proposals.

| What | Target |
|---|---|
| 100 rows painted anew by the example of 2.5 | Less than 2 ms |
| A frame with all rows kept | No measurable cost over a frame with no painter |

## 6. Tests

| Test | What it checks |
|---|---|
| `TextPiecesTest` | Order of paints and hits, overlaps, UTF-8 ends, cut cells |
| `RegexGroupsTest` | Each syntax of 4.6, the same count as RE2, and which patterns have branches |
| `TextFinderTest` | `findGroups`: groups with no part, case, matches of nothing |
| `SearchUpdateTest` | `active` after a taken, a refused and a cleared search, and when **Re** changes while a search waits |
| `LuaLogPainterTest` | Each key of a paint, defaults, wrong values, the places of the calls, `find`, `matches`, the instruction limit |
| `PluginHostTest` | Order of plugins, a failing painter, `paintRevision` |
| `WindowLogPainterTest` | Kept answers, and each reason of 3.3 |
| `RowSourceTest` | The split of paints into columns, a whole-row paint |

The user checks the look by hand, on desktop and in the browser.

## 7. Steps

Each step builds and passes its tests.

1. Paints in the table: `TextPaint`, `TextPieces`, `VirtualTable`.
2. Logcat: the active search, `PaintView`, `LogPainter`, `RowSource`, the query copy, `findGroups`, `RegexGroups`.
3. Plugins: the types, the three calls, the host.
4. The window: `WindowLogPainter`, the wiring of the desktop and web apps.
5. The example plugin [search-groups](../../../sdk/lua/examples/search-groups/main.lua), the types file [iv-plugin.lua](../../../sdk/lua/types/iv-plugin.lua), and the out-of-scope list of the [plugin platform](../plugin-platform/INTENT.md).

## 8. Risks

- **A slow painter slows the frame.** Painters run on the UI thread. The kept answers and the instruction limit bound the cost, but a painter near the limit still makes scrolling rough.
- **A live stream paints many new rows.** At the end of a fast stream, each frame can have a full table of new rows. Measure this case first.
- **A painter that reads other state** (an option, a table that a task fills) shows old colors until the answers are dropped. An option drops them by itself. Other state needs `plugin.repaintLogcat()`.
