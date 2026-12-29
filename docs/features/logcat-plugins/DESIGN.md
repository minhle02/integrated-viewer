# Logcat plugins: design

This document describes how the design meets [INTENT.md](INTENT.md). The words ID field, word, suggestion, pick, field listener and logcat panel have the meanings that INTENT.md gives. A **scan** is one question about all the lines of a log, which the engine answers once.

## 1. Summary

The engine gets two new requests. `CountLinesByTag` counts the lines of each tag and PID, or of each tag and TID. `FindLines` finds the lines that match a pattern. Each one is a scan: one pass over the log, and nothing kept after the answer.

The views of logcat ask two ports, `FieldSuggester` and `SideTabExtra`. The window implements them with its plugins, as it does for `LogPainter`. Logcat does not know plugins, and plugins do not know logcat.

The PID finder is a Lua plugin on top of these parts. It reads the names once, then matches each key that the user types with no request to the engine.

### 1.1 Principles

- The engine counts and finds. It does not know what a package is.
- Lua decides what to suggest. The app draws it.
- A scan never delays a load, a filter, a search or a scroll.
- The text belongs to the user. Only a pick changes it, and never over a newer edit.
- What is not used costs nothing: no scan before the first use, no panel before it opens.

### 1.2 Decisions

| Question | Decision | Why |
|---|---|---|
| Who counts the lines? | The engine, in requests of their own | A panel over all lines would need a tree of layers. A second engine would read the files twice |
| When does the plugin scan? | At the first use of an ID field or of its panel, and again only when the log changed | A user who does not use it pays nothing. A scan for each key would read the whole log each time |
| What does a scan do after a stream grew? | It reads the whole log again | It is simple. A scan that goes on from the last one can come later, if step 1 shows the need |
| How many blocks does a scan read at once? | One | It cannot crowd out a load, a search or a scroll, and it needs no rules for turns |
| How do answers reach the plugin? | `ScanGate`, a wrapper of `Engine`, takes them out of `drain` | The answers are not app state. `AppState` and `AppMsg` do not change |
| Who matches names? | The matcher of the recent values, in C++, through `fuzzy.match` | One set of rules, and less Lua work on the UI thread |
| How does a plugin change the text? | `field:replace`, only in `onPicked` | The app can check that the text is still the one that the user picked for |
| Are the recent values a plugin? | No. They are a source of rows in C++, with a switch on the Settings page | VSCode has them and runs no plugins. A plugin would also need storage of its own, and news of each value that the engine takes |
| What does the drop-down draw? | Groups of rows. It does not know where they come from | The keys, the marks and the chip have one path for recent values and suggestions |
| Where do logcat panels go? | One section each, in one tab | The side panel can be 220 px wide |
| Who decides that a pause does not apply the text? | The plugin, with `field:holdApply()`. The bar only asks if the field is held | The rule exists because a plugin takes names in the field. With the plugin off, the quick filter works as now |

## 2. Lua API

This section is the contract with the authors of plugins.

| Call | Load | Task | Frame |
|---|---|---|---|
| `plugin.registerLogcatFieldListener`, `plugin.registerLogcatPanel` | yes | no | no |
| `logcat.countLinesByTagAndPid`, `logcat.countLinesByTagAndTid`, `logcat.findLines` (they wait) | no | yes | no |
| `logcat.isCurrent`, `logcat.quickFilter`, `logcat.setQuickFilter` | no | yes | no |
| `fuzzy.match` | no | yes | no |

A plugin registers one field listener and one logcat panel at most.

### 2.1 The field listener

```lua
plugin.registerLogcatFieldListener{
  fields = { "pid", "tid" },          -- also "tag" and "message"
  onEdit = function(field) end,       -- a task
}
```

`onEdit` runs when a field gets the keyboard, and when its text or its cursor changes. A new event ends the task of the event before. Work that must go on, such as a scan, runs in a task of its own (`task.spawn`).

| Member of `field` | Value |
|---|---|
| `field.name` | `"pid"`, `"tid"`, `"tag"` or `"message"` |
| `field.text`, `field.cursor` | The text, and the cursor from 1 to `#text + 1` |
| `field.word` | `{ text, from, to }`: the word at the cursor. For an empty word, `to` is `from - 1` |
| `field:showSuggestions(groups, options)` | Shows rows in place of those before. `false` if the text is no longer `field.text` |
| `field:holdApply()` | Only in `onEdit`, before its first wait. The pause in typing does not apply this text. The next edit ends the hold. Enter, a pick and leaving the field still apply it |
| `field:replace(from, to, text)` | Only in `onPicked`. Puts `text` in place of the bytes `from` to `to`, and the cursor after it. `false` if the text changed |

```lua
field:showSuggestions({
  { heading = "Tags", rows = {
    { text = "ActivityManager", detail = "2 PIDs · 48,522 lines",
      marks = hit.marks, guess = hit.distance > 0, indent = false,
      onPicked = function(field) field:replace(field.word.from, field.word.to, "^1320$|^2201$") end },
  } },
}, { note = "20 of 134 match. Type more to narrow." })
```

- `marks` are byte positions in `text`, from 1. `guess` gives the chip **Did you mean**. `indent` moves a row to the right.
- `onPicked` gets a new `field`, with the text and the cursor of the moment of the pick.
- The app shows at most 50 rows in one drop-down, for all plugins together. The plugins come in the order of their list. A row past the maximum does not show.
- An empty list with no `note` removes the rows of the plugin.

### 2.2 Scans

```lua
local tags, reason, message = logcat.countLinesByTagAndPid()
-- { { tag = "ActivityManager", lines = 48522, ids = { 1320, 2201 }, idLines = { 48210, 312 } },
--   { tag = "SurfaceFlinger", lines = 18044, ids = { 702 }, idLines = { 18044 } }, ... }

local tags = logcat.countLinesByTagAndTid()   -- the same, with TIDs in ids

local starts, reason, message = logcat.findLines{
  tag = "^ActivityManager$", message = "^Start proc ",   -- also pid, tid, levels
  limit = 10000,                                         -- from 1 to 10,000
}
-- IvLogLine[], in the order of the log

logcat.isCurrent(tags)   -- true: the log did not change since this answer
```

- The counts say which PIDs or TIDs wrote each tag. PID `ids[i]` wrote `idLines[i]` lines of the tag. The tag with the most lines is first, and so is the ID with the most lines.
- A scan covers all the lines that are loaded when it starts, also those that the filters hide. While a load runs, that is not the whole log.
- A pattern of `findLines` is an RE2 pattern, or `{ pattern, ignoreCase = true }`. It matches a part of the field, as in the quick filter. A line must match all of them.
- A line that is not logcat does not count, and is not found.
- `cut` in an answer is `true` if something is missing: lines after the limit, or the pairs with the fewest lines when there are more than 50,000.
- `isCurrent` is `false` after new lines came, and after another log opened.
- The reasons are `"no log"` (nothing is open, or no line is loaded yet), `"closed"` (the log closed during the scan), `"busy"` (4 scans of the plugin wait) and `"failed"` with a message, such as for a wrong pattern.

### 2.3 The quick filter

```lua
local now = logcat.quickFilter()          -- { pid = "^1320$", tag = nil, ... }: as typed
logcat.setQuickFilter{ pid = "^702$" }    -- other fields stay. "" clears a field
```

`setQuickFilter` applies at once. The buttons for the case and the levels do not change.

### 2.4 The logcat panel

```lua
plugin.registerLogcatPanel{
  build = function(panel) end,    -- a task, when the section opens for the first time
  onOpen = function(panel) end,   -- optional: a task, each time that it opens
}
```

`panel` has the calls of a page: `add`, `insert`, `remove`, `clear`, `children` and `isShown`. It takes the components of a page. The section has the title of the plugin.

### 2.5 `fuzzy.match`

```lua
local hits = fuzzy.match("actvtymn", names, 20)
-- { { index = 3, distance = 0, spread = 5, marks = {...} }, ... }
```

It gives at most 1,000 hits, the best first: by `distance`, then `spread`, then `index`. A plugin that sorts `names` first decides the order of equal hits. It takes at most 20,000 names. An empty word gives no hits.

## 3. High-level design

### 3.1 Blocks

```mermaid
flowchart LR
    subgraph Logcat["modules/logcat"]
        UI["ui: FieldDropDown, AppView"]
        Recent["ui: RecentRows"]
        Ports["ui: FieldSuggester, SideTabExtra (ports)"]
        Gate["app: ScanGate"]
        Engine["engine: Scans"]
    end
    subgraph Window["apps/window-common"]
        Fields["WindowFieldSuggester"]
        Panels["WindowLogcatPanels"]
        Access["WindowLogAccess"]
    end
    subgraph Plugin["modules/plugin"]
        LogPort["core: LogAccess (port)"]
        Host["host: PluginHost"]
        Lua["lua: LuaPlugin"]
    end
    Base["base: FuzzyMatch"]
    UI --> Ports
    UI --> Recent
    Recent --> Base
    Fields -->|implements| Ports
    Panels -->|implements| Ports
    Access -->|implements| LogPort
    Access --> Gate
    Gate --> Engine
    Fields --> Host
    Panels --> Host
    Host --> Lua
    Lua --> LogPort
    Lua --> Base
```

### 3.2 The user types a name

```mermaid
sequenceDiagram
    participant U as User
    participant B as QuickFilterBar
    participant S as WindowFieldSuggester
    participant P as PID finder (Lua)
    participant G as ScanGate
    participant E as Engine
    U->>B: types "activity" in PID
    B->>S: see(text, cursor)
    S->>P: onEdit(field)
    P-->>S: holdApply(), as the text has letters
    P-->>S: showSuggestions(names known now)
    opt the names are old, or there are none
        P->>G: countLinesByTagAndPid, findLines
        G->>E: CountLinesByTag, FindLines
        E-->>G: ScanDone, for each
        G-->>P: the answer
        P-->>S: showSuggestions(new names), if the text is the same
    end
    B->>S: rows() in each frame
    B->>S: isHeld(), at the end of a pause
    S-->>B: true, so no apply
```

### 3.3 The user picks a row

```mermaid
sequenceDiagram
    participant U as User
    participant B as QuickFilterBar
    participant S as WindowFieldSuggester
    participant P as PID finder (Lua)
    participant F as FiltersUpdate
    U->>B: clicks ActivityManager
    B->>S: pick(row, text, cursor)
    S->>P: onPicked(field)
    P-->>S: field:replace(...)
    B->>S: takeEdit(text)
    S-->>B: the new text and cursor
    B->>B: the field takes the text, the cursor and the keyboard
    B->>F: QuickEdited, QuickCommitted
    F->>F: applies, and keeps the value as recent
```

`onPicked` runs at once in most cases, so the edit is there in the same frame. If it waits, the edit comes in a later frame. The bar drops it if the text changed.

### 3.4 A scan in the engine

```mermaid
sequenceDiagram
    participant S as Session
    participant Q as Scans
    participant W as Worker
    participant O as Outbox
    S->>Q: start(CountLinesByTag)
    loop each block, one at a time
        Q->>W: ScanTask
        W-->>Q: the counts or the lines of the block
        Q->>Q: adds them
    end
    Q->>O: ScanDone
```

## 4. Low-level design

### 4.1 Changes by module

| Module | Change |
|---|---|
| `base` | `FuzzyMatch`, moved from `RecentMatch` of `logcat/app`, which now calls it. The results stay the same |
| `ui-kit` | `TextField` reports the cursor and takes an edit. `Suggestions` gets headings, details, indents, a note and scrolling. `CollapsibleSection` is new |
| `logcat/api`, `logcat/wire` | `CountLinesByTag`, `FindLines` and `ScanDone`, at the end of their unions. `RequestCheck` checks them |
| `logcat/engine` | `Scans`, a part of `Run` |
| `logcat/app` | `ScanGate`. `RecentShownSet`, and its key in the section `logcat.view` |
| `logcat/ui` | The two ports. `RecentDropDown` becomes `FieldDropDown`, which draws groups of rows, and `RecentRows`, which makes the group of the recent values. The third tab of `AppView`. The filter dialog gets drop-downs |
| `plugin/core` | The port `LogAccess`. `FieldText`, `FieldRows`. Two entries in `Registry` |
| `plugin/lua` | `LogcatBindings`, `FuzzyBindings`. A new `ScanWait` in `TaskScheduler` |
| `plugin/host` | Passes edits, picks and scan answers to the plugins. `LogcatPanelSettings` |
| `apps/window-common` | `WindowFieldSuggester`, `WindowLogcatPanels`, `WindowLogAccess`. `LogcatPart` gets the switch **Recent values** |
| `assets/plugins/pid-finder` | The plugin |

### 4.2 The engine

```cpp
// modules/logcat/api
enum TagCountId : uint8_t { TAG_COUNT_ID_PID = 0, TAG_COUNT_ID_TID,
                            TAG_COUNT_ID_MAX };

// Counts the lines of each tag and PID, or of each tag and TID.
struct CountLinesByTag {
  uint64_t ticket = 0U;
  TagCountId id = TAG_COUNT_ID_PID;
};
// Finds the first lines that match.
struct FindLines {
  uint64_t ticket = 0U;
  Predicate where;
  uint32_t limit = 0U;                 // 1 to 10,000
};

struct TagCount {
  std::string tag;
  uint64_t lines = 0U;
  std::vector<uint32_t> ids;
  std::vector<uint64_t> idLines;       // of each of ids
};
// The answer to both.
struct ScanDone {
  uint64_t run = 0U;
  uint64_t ticket = 0U;
  uint64_t lineCount = 0U;             // the lines that it covers
  bool cut = false;
  std::vector<TagCount> tags;          // of CountLinesByTag
  std::vector<Row> rows;               // of FindLines
  std::optional<base::Error> error;
};
```

`Scans` is a part of `Run`, beside `Recheck`. It has one `BlockRereader`, one buffer and a queue of requests.

- **One at a time.** One scan runs, and one block of it is out. A `ScanTask` reads the block and works on it. It has the priority LOW.
- **Which blocks.** A scan takes the list of blocks when it starts. The blocks are shared and do not change, so a stream that grows does no harm.
- **Counting.** A block of the cache decodes only the tags and the IDs. The task counts by the numbers of the dictionaries of the block, and sends each pair once. The session thread adds them to a hash map.
- **Finding.** `where` is one positive filter in a `FilterEvaluator`, as the quick filter is. Lines are built only for those that pass. The scan stops at the limit.
- **No cache.** A block of text is parsed.
- **The end.** A run that is replaced first answers each of its scans with an error of the code `ERROR_CODE_NOT_FOUND`. So a plugin never waits for an answer that does not come.

The wire gets the same tables at the end of its unions. The identifier stays. A host program of an earlier release does not know the two requests, so the page and the host program must come from one release, as now. The SDKs and the VSCode extension do not send them.

### 4.3 `ScanGate`

```cpp
// modules/logcat/app. On the UI thread.
class ScanGate final : public Engine {
 public:
  using Done = std::function<void(ScanDone)>;
  explicit ScanGate(Engine& i_engine);

  std::expected<void, RequestError> post(Request i_request) override;
  // The events of the engine, without the answers of scans, which go to Done.
  std::vector<Event> drain() override;

  // The ticket, or why the request is wrong. The gate sets the ticket in it.
  std::expected<uint64_t, RequestError> count(CountLinesByTag i_count,
                                              Done i_done);
  std::expected<uint64_t, RequestError> find(FindLines i_find, Done i_done);
  void forget(uint64_t i_ticket);   // the scan goes on, but Done does not run
};
```

Each app puts the gate between its engine and `EngineSource`. `LogcatEffects` also posts through it. The engine wakes the window when an event waits, as now.

### 4.4 The fields

```cpp
// modules/logcat/ui: the port.
struct FieldText { QuickField field; std::string_view text; size_t cursor; };
struct FieldEdit { std::string text; size_t cursor = 0U; };

class FieldSuggester {
 public:
  virtual ~FieldSuggester() = default;
  // The field that has the keyboard, once in a frame. None: no field has it.
  virtual void see(const std::optional<FieldText>& i_field) = 0;
  // The rows for that field. Valid until the next call.
  virtual const FieldRows& rows() = 0;
  // The pause in typing must not apply the text of that field.
  virtual bool isHeld() const = 0;
  virtual void pick(size_t i_row, const FieldText& i_now) = 0;
  // What a pick made of the text, once. None if there is none, or if the text
  // is not the one that was picked for.
  virtual std::optional<FieldEdit> takeEdit(const FieldText& i_now) = 0;
};
```

- `see` compares the text and the cursor with those of the last frame. A change raises a number, the revision. Each `field` of Lua holds the revision that it was made for, and `showSuggestions` and `replace` check it.
- `FieldDropDown` draws a `FieldRows`: groups, each with rows and an optional heading, and one note. It does not know where a group comes from. Down and Up go through all groups.
- The bar puts the group of `RecentRows` first, then the groups of the port. A pick of a recent value replaces the whole text, as now. A pick of another row goes to the port.
- While the recent values are on, an empty drop-down says the same words as now. While they are off, there is no drop-down when the port gives no rows and no note.
- The search field uses the same `FieldDropDown`, with the group of `RecentRows` only.
- The filter dialog has no recent values. Its drop-down shows only when the port has rows or a note. Its cursor keys and Enter work as in the bar: with a row selected, Enter picks and does not close the dialog.
- `TextField` gets the cursor and sets the text through the callback of Dear ImGui, because a field with the keyboard keeps its own copy of the text. After a click on a row, the field takes the keyboard again, with the cursor after the new text and nothing selected.

### 4.5 When a field holds

The plugin has the rule, and the app does the waiting. `field:holdApply()` marks the revision of the text (4.4) as held. A new edit makes a new revision, so the hold is gone, and the plugin decides again.

At the end of a pause, the bar asks the port `isHeld()`. If it is true, the bar does not send `QuickApplyPressed`, and it stops to wait for the pause. Enter, a pick and leaving the field send `QuickCommitted`, as now, and do not ask.

The bar must not apply before the plugin decided. `onEdit` starts in the frame of the edit, and the pause is 0.5 s. So a listener calls `holdApply` before its first wait. The plugin kit says so.

With no port, no listener, or a plugin that is off or failed, `isHeld` is false.

### 4.6 The switch for the recent values

It goes the way of **Table borders**: `LogcatPart` sends `RecentShownSet{on}`, `AppUpdate` keeps it, and `AppSettings` writes the key `recentValues` of the section `logcat.view`. No key means on.

`FiltersState` and `SearchState` each get `keepsRecent`, which `AppUpdate` sets for both. While it is false, `FiltersUpdate` and `SearchUpdate` do not add to their recent lists, so they write nothing. The lists stay as they are. VSCode never sets it, so it does not change.

### 4.7 The Plugins tab

```cpp
// modules/logcat/ui: the port.
class SideTabExtra {
 public:
  virtual ~SideTabExtra() = default;
  virtual bool isOffered() const = 0;          // false: there is no third tab
  virtual std::string_view label() const = 0;
  virtual void draw(const ui::Look& i_look) = 0;
};
```

- `AppViewMemory` holds a pointer to it. The labels of the tabs are **Files**, **Filters** and the label of the port. When the port stops to offer its tab while it is open, **Filters** opens.
- `WindowLogcatPanels` draws the drop-down **Shown**, then a `ui::CollapsibleSection` for each plugin with a panel. An open section draws its tree with `ComponentPainter`, and runs the handlers after the paint, as `RailPageView` does.
- `LogcatPanelSettings` keeps the section `plugins.logcat-panels` of the [key-value storage](../kvstorage/INTENT.md), with three lists of plugin names: `hidden`, `open` and `closed`. A plugin in neither `open` nor `closed` is open only when it is the only one shown.
- A section runs `build` once for each load of the plugin, then `onOpen`. `onOpen` runs also when the tab shows again with the section open.

### 4.8 The plugins side

```cpp
// modules/plugin/core: the port to the log of the window.
class LogAccess {
 public:
  virtual ~LogAccess() = default;
  // The ticket. The answer goes to PluginHost::finishScan.
  virtual std::expected<uint64_t, std::string> count(TagCountId i_id) = 0;
  virtual std::expected<uint64_t, std::string> find(const LogFind& i_find) = 0;
  virtual void forget(uint64_t i_ticket) = 0;
  // The log now: its run, and its lines.
  virtual LogMark mark() const = 0;
  virtual QuickTexts quickFilter() const = 0;
  virtual void setQuickFilter(const QuickTexts& i_texts) = 0;
};
```

- The way of a scan is that of `adbDeviceChannel.exec`: a ticket, a wait of the task, and an answer that the host gives to the plugin of that ticket. The task that waits takes the answer at the next tick.
- When a task ends while it waits, or its plugin stops, the port forgets the ticket. The scan ends by itself, and nobody gets its answer.
- `logcat.isCurrent` compares the `LogMark` of the answer with that of now, which comes from `AppState`.
- `WindowLogAccess` implements the port with `ScanGate` and the dispatcher of `FiltersMsg`. `setQuickFilter` sends `QuickEdited`, then `QuickCommitted` for each field that changed.
- The gate and the runtime must outlive the plugins. Where a window ends its engine first, it sets the port to none before.
- An error in a listener, in `onPicked` or in a panel turns the plugin off, as each plugin error does.

### 4.9 The PID finder

```lua
local tags, packages, at = nil, {}, nil

-- Reads the log, if it changed.
local function refresh()
  at = task.now()
  if tags and logcat.isCurrent(tags) then return true end
  local new, why = logcat.countLinesByTagAndPid()
  if not new then return nil, why end
  tags, packages = new, {}
  local starts = logcat.findLines{ limit = 10000,
    tag = "^ActivityManager$", message = "^Start proc " }
  for _, line in ipairs(starts or {}) do
    local pid, process = line.message:match("^Start proc (%d+):([^/%s]+)")
    if pid then addPackage(process:match("^[^:]+"), tonumber(pid)) end
  end
  return true
end

plugin.registerLogcatFieldListener{ fields = { "pid", "tid" },
  onEdit = function(field)
    if isUnfinished(field.text) then field:holdApply() end   -- first: before any wait
    if not field.word.text:find("%a") then return field:showSuggestions({}) end
    show(field)                                -- fuzzy.match on what is known
    if not at or task.now() - at > 5000 then
      task.spawn(function()
        refreshOnce()                          -- one at a time
        show(field)                            -- false if the user typed more
      end)
    end
  end }
```

- `isUnfinished` is true for a text with a letter, or with an empty part: a `|` at the start or the end, `||`, `(|` or `|)`. So an expression such as `\d+` needs Enter while the PID finder is on.
- A pick writes `^<id>$` for each ID, joined by `|`.
- The TID field shows tags only. `logcat.countLinesByTagAndTid` runs when the user first types a name there.
- The lines of a process, for its row in the panel, are the sum of its lines over all tags.
- A text with no letter in the word at the cursor gives no rows. For an empty word, the note says what to type.
- Tags and packages share the rows: each has a half, and more if the other needs less. The PIDs of a full name take a quarter at most.
- While the first scan runs, the note says **Reading the log…**.
- When the first scan fails, the note gives the reason.
- A log with more than 10,000 `Start proc` lines misses the last ones. The note says so.
- An option sets the number of rows: 20 if not changed.
- The panel shows the 20 processes with the most lines. The PIDs are at the right of a column of five characters, through `prefix` of `ListRow`. The header is a `ListRow` that is not enabled. The search is in Lua: a `TextField` with `onEdit`, and `fuzzy.match` over the names. One task at a time fills the list, because a task can stop at any place. The panel reads the log when it opens, and again while the log changes. It waits 20 times as long as the last read took, and 5 s at least, so a large log is not read all the time.

The memory limit of a plugin was 8 MB. The largest answer of one scan, with 50,000 tags of one PID each, takes about 20 MB, and 5,000 tags with 50,000 pairs and 10,000 `Start proc` lines take more than 8 MB together. So the limit is now 64 MB. A plugin uses that much only for such a log. The plugin also drops the old names before it reads a log with more than 20,000 tags again.

### 4.10 Shipping

`pid-finder` is a folder of `assets/plugins`, so the integrated app ships it as it ships the others. The logcat apps ship no plugin now, because the others need a mirror. They get a list of their own in `cmake/BundledPlugins.cmake`, with `pid-finder` only. `IV_BUNDLED_PLUGINS` can take it out of both.

The plugin kit gets the new calls in `sdk/lua/types/iv-plugin.lua`, their rules in `sdk/lua/AGENTS.md`, and one example of a listener.

## 5. Targets

Use a release build to measure. The numbers are those of INTENT.md, section 5.

| What | How it is met |
|---|---|
| Suggestions in the next frame | No request for a key: the names are in Lua, and the match is one call |
| 5,000 names in less than 5 ms | The matcher reads each name once for most names. Not measured yet |
| 10 GB with a complete cache in a few seconds | The counts need no messages. The `Start proc` lines need them, as a search in the messages does |

## 6. Tests

| Test | What it checks |
|---|---|
| `FuzzyMatchTest` | The cases of `RecentMatchTest`, and the order of equal hits |
| `SessionScanTest` | Counts with PIDs and with TIDs, and found lines, are the same on text and on a cache. A run that is replaced, the limits, a stream that grows, a load that goes on, and two scans one after another |
| `WireTest` | The two requests and `ScanDone` there and back |
| `ScanGateTest` | Answers go to their asker only. Other events pass in order. No answer after `forget` |
| `FieldDropDownTest` | Recent values and suggestions together, the keys through both, a pick, no port, and the recent values off. A held field does not apply after a pause, and applies with Enter |
| `FiltersUpdateTest`, `SearchUpdateTest`, `AppSettingsTest` | With the switch off, no value is added and the lists stay. The switch is there after a restart |
| `TextFieldTest` | The cursor in the result, and an edit that keeps the keyboard |
| `LuaLogcatBindingsTest` | Each call, wrong keys and types, the places of the calls, an old `field`, a hold that the next edit ends, and a scan that ends with its task |
| `LogcatPanelSettingsTest` | The three lists, and the default for one and for more plugins |
| `PidFinderTest` | The plugin itself with a false log: tags, packages, `com.foo:remote`, restarts, a new log, whole numbers, which texts it holds, and the word in the middle of the text |

The user checks the look and the keyboard by hand, on desktop and in the browser.

## 7. Steps

Each step builds and passes its tests.

1. The engine: the two requests, the wire and `ScanGate`. Measure the counts and the `Start proc` lines on 10 GB, before the rest is built.
2. `FuzzyMatch` in `base`, and `fuzzy.match`.
3. The fields: `TextField`, `Suggestions`, `FieldDropDown`, `RecentRows` and its switch, the hold, the filter dialog and the port.
4. The plugins side: `LogAccess`, the scans, the quick filter and the field listener.
5. The PID finder, and its place in the logcat apps.
6. The Plugins tab: `CollapsibleSection`, the port, the settings, and the panel of the PID finder.
7. The plugin kit, and the out-of-scope list of the [plugin platform](../plugin-platform/INTENT.md).

## 8. Risks

- **The first scan of a large log with no cache is slow.** It parses all the text again. If step 1 shows that this matters, the cache can keep the counts of each block. That changes the format of the cache.
- **One block at a time may be too slow for 10 GB**, and a long stream is read again at each refresh. If step 1 shows it, a scan can read more blocks at once, or go on from the last answer. Neither changes the Lua calls of 2.2.
- **A scan competes with a scroll for the disk.** Its tasks have the lowest priority, but a read that runs is not stopped. Measure a scroll during a scan on an external drive.
- **The keyboard after a click on a row** depends on how Dear ImGui gives the keyboard back. Step 3 tries this first, also in the browser and with an input method.
- **The drop-down of the filter dialog** must be in front of a modal dialog. The row menu had the same problem, and solved it.
- **A long expression.** A tag with hundreds of PIDs makes a long pattern. The recent list does not keep a value over 1,000 characters.
