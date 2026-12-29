# Logcat settings: design

This document describes how the design meets [INTENT.md](INTENT.md). The
words filter list, quick field, recent list, drop-down, query and distance have
the meanings that INTENT.md gives. The words setting, section, key and store
have the meanings that [kvstorage](../kvstorage/INTENT.md) gives.

## 1. Summary

This section gives the main idea of the design.

The app keeps three sections. `logcat.filters` holds the filter list.
`logcat.recent` holds the five recent lists. `logcat.toggles` holds the case
buttons of the quick fields, and the case and regex buttons of the search. The
platform reads the sections
before the runtime starts, and the app gets them in its first `AppState`. The
features change their state, and `AppUpdate` sends `PutSetting` for each list
that changed.

The UI tells the app when the user leaves a quick field. The app adds the
value to the recent list when the engine took it. `RecentMatch`, in the app
layer, gives the values that a drop-down shows. Desktop, web and VSCode use the
same `RecentMatch`.

| As is | To be |
|---|---|
| The filter list is empty at each start. | The filter list is there after a restart, and it applies at start. |
| A quick field forgets its earlier values. | Each quick field has a recent list of 20 values, and a drop-down. |
| The search field forgets its earlier patterns. | The search field has a recent list of 20 patterns, and a drop-down. |
| A value in `kvstorage` is a scalar or a list of scalars. | A value can also be a list of records, which TOML writes as `[[key]]` blocks. |

### 1.1 Philosophy

This subsection lists the principles that the design follows.

- A feature keeps its settings in its own state, with their types.
- `AppSettings` changes settings to state and state to settings. The features do not know `kvstorage`.
- One list is one setting. A save writes the whole list.
- The platform reads the settings. `AppUpdate` only writes them.
- A recent list keeps text only, newest first, with no copies.
- A value goes into a recent list only after the engine took it.
- The UI knows the keyboard focus. The app knows what to keep.
- One `RecentMatch` ranks the values for all UIs.
- The app holds no state for a drop-down. The view keeps which drop-down is open.
- A record holds scalars only. A record cannot hold a list or a record.
- Sections stay at one level.

### 1.2 Decisions

This subsection lists the main choices and the reason for each one.

| Question | Answer | Reason |
|---|---|---|
| How does TOML hold a filter list? | As a list of records: `[[filters]]` blocks | Each filter reads as one block, and its patterns stay literal strings. Parallel lists of fields are hard to read and easy to break by hand. |
| Is a list of records a second level of sections? | No. It is a type of value. A record cannot hold a list or a record | The store, the names and the merge do not change. Only `Value` and `TomlCodec` change. |
| Is the filter list one setting, or one setting for each filter? | One setting | Two windows that each save some filters would make a list that neither window had. Last write wins for the whole list. |
| Which filter list does the app keep: the one that the panel shows, or the one that the engine has? | The one that the panel shows | The user expects to see the panel as it was. The app applies it at start. |
| When does a quick field value go into its recent list? | When the user leaves the field, and the engine took the value | When the user leaves the field, the user is satisfied with the filter. A pause in typing gives half-typed values. |
| When does a search pattern go into its recent list? | When the engine takes a search that Enter started | The search starts only on Enter. A refused pattern is not useful again. |
| What does a recent list keep of a search? | The text in the field, as the user typed it | The pattern that the engine gets has escapes when the regex button is off. The user knows the typed text. |
| How does a value match the query? | All characters of the query in order, with no case, as in the Quick Open of VSCode (its "fuzzy match") | The user knows this behavior from VSCode. |
| Which distance? | The length of the query minus the longest common subsequence of the query and the value | The value can have more characters between the matched ones, and they cost nothing. Only a character of the query that the value does not have in order costs 1. |
| How does the drop-down sort values with distance 0? | By spread, smallest first, then newest first | A value with the query close together is a better match. A value with the query in one piece has spread 0, so it comes first with no special case. |
| How does the drop-down sort values with distance 1 or 2? | As values with distance 0: by spread, then newest first. The spread and the marks come from a window search with the query characters that matched | The earliest place can have a large spread while another place has a small one. Then the spread limit would hide that row. The scan names the typos at no cost, so the window search costs the same as for distance 0. |
| Does a loose match show? | No. A value with a spread of more than 3 times the length of the query does not show | Long values, such as message patterns, have most letters somewhere in order. Without a limit, a query would match them with distance 0. The factor 3 allows a match of initials, such as `actmgr` in `ActivityManager` (spread 9, limit 18). |
| How large can the distance be? | 0, or up to 2 with the chip "Did you mean". A short query allows less (INTENT.md, section 2) | With no limit for a short query, a query of 1 character would match each value with distance 1. |
| Where is the match? | `RecentMatch`, a pure class in `modules/logcat/app` | The desktop view and the VSCode page use the same rules. The tests run with no UI. |
| How does the VSCode page get the matches? | `StateWriter` calls `RecentMatch` for each field, and writes the matches in the state | The page does not repeat the rules in TypeScript. A list of 20 values is small. |
| Does a click in the drop-down count as leaving the field? | No. The pick leaves the field. A press of the mouse on the drop-down does not count as leaving the field | Else a pick would add the typed text and the picked value. |
| Is a value selected when the drop-down opens? | No | Enter must keep the typed text. A selected first value would replace it. |

## 2. High-level design

This section shows the parts and the data between them.

### 2.1 Blocks

```mermaid
flowchart LR
    subgraph Main["Main of each target"]
        Read["AppSettings::read"]
    end
    subgraph App["modules/logcat/app"]
        Update["AppUpdate"]
        Filters["FiltersUpdate"]
        Search["SearchUpdate"]
        Settings["AppSettings"]
        Match["RecentMatch"]
        Effects["LogcatEffects"]
    end
    Store["kvstorage::Store"]
    Writer["StateWriter"]
    subgraph UI["Views"]
        Top["TopBar (desktop, web)"]
        Bar["Toolbar.ts (VSCode)"]
    end

    Read -->|get| Store
    Read -->|first AppState| Update
    Top -->|QuickCommitted, picks| Update
    Top -->|suggest| Match
    Bar -->|view.fbs intents| Update
    Writer -->|suggest| Match
    Writer -->|matches in view.fbs| Bar
    Update --> Filters
    Update --> Search
    Filters -->|FilterListChanged,<br/>QuickRecentChanged| Update
    Search -->|SearchRecentChanged| Update
    Update -->|lists to save| Settings
    Update -->|PutSetting| Effects
    Effects -->|set| Store
```

| Part | Where | What it does |
|---|---|---|
| `AppSettings` | `modules/logcat/app` | Reads the two sections into a first `AppState`. Makes `PutSetting` for a filter list or a recent list. |
| `RecentList` | `modules/logcat/app` | Puts a value at the top of a list, removes its copy, and keeps 20 values. |
| `RecentMatch` | `modules/logcat/app` | Gives the values that a drop-down shows for a query: their distance, their spread, their order, and the matched characters. |
| `FiltersUpdate` | `modules/logcat/app/filters` | Keeps the four recent lists of the quick fields. Tells its parent when the filter list or a recent list changed. |
| `SearchUpdate` | `modules/logcat/app/search` | Keeps the recent list of the search. Tells its parent when it changed. |
| `AppUpdate` | `modules/logcat/app` | Turns each change into `PutSetting`. Applies the filter list at `AppStarted`. |
| `TopBar` | `modules/logcat/ui` | Sends `QuickCommitted` when the user leaves a quick field. Draws the drop-down. |
| `ui::Suggestions` | `modules/ui-kit` | The drop-down under a field: rows with marked characters, a chip, and an empty line. |
| `StateWriter` | `modules/logcat/client` | Writes the matches of each field in the state for the VSCode page. |
| `Toolbar.ts` | `apps/vscode/webview` | The same as `TopBar`, for the VSCode page. Draws the drop-down in HTML. |

### 2.2 The viewer starts

```mermaid
sequenceDiagram
    participant M as Main of the target
    participant S as Store
    participant A as AppSettings
    participant R as mvu::Runtime
    participant U as AppUpdate
    participant E as Engine

    M->>S: open(backend)
    M->>A: read(store)
    A->>S: get({"logcat.filters", "filters"})
    A->>S: get({"logcat.recent", "pid"}), and the other lists
    A-->>M: AppState with items, lastId and recent lists
    M->>R: start with that AppState
    M->>R: AppStarted
    R->>U: AppStarted
    alt a filter is on
        U->>U: FiltersApplyPressed to FiltersUpdate
        U->>E: SetLayer(LAYER_FILTERS, filters)
    end
```

`AppSettings::read` gives each filter a new ID, from 1, and sets `lastId` to
the count. The IDs are not in the file.

### 2.3 The user changes the filter list

```mermaid
sequenceDiagram
    actor User
    participant V as FilterPanel
    participant U as AppUpdate
    participant F as FiltersUpdate
    participant A as AppSettings
    participant S as Store

    User->>V: adds, edits, moves, removes or toggles a filter
    V->>U: ToFilters(FilterAdded, ...)
    U->>F: apply
    F-->>U: FilterListChanged
    U->>A: filterList(filters)
    A-->>U: PutSetting{{"logcat.filters", "filters"}, records}
    U->>S: PutSetting, through LogcatEffects
    Note over S: the store writes 0.5 s after the last change
```

`FiltersUpdate` sends `FilterListChanged` when `items` is different after a
message. It does not send it when only the engine reply changes the state.

If the section came from a newer build, `AppSettings::read` sets
`FiltersState::keepList` to false. Then `AppUpdate` does not send
`PutSetting` for the filter list.

### 2.4 The user types in a quick field

```mermaid
sequenceDiagram
    actor User
    participant T as TopBar
    participant M as RecentMatch
    participant U as AppUpdate
    participant F as FiltersUpdate
    participant E as Engine
    participant S as Store

    User->>T: clicks in Tag
    T->>T: open the drop-down
    T->>M: suggest(recent.tag, "")
    M-->>T: all values, newest first
    User->>T: types "actmgr"
    T->>U: QuickEdited, for each key
    T->>M: suggest(recent.tag, "actmgr")
    M-->>T: "ActivityManager", distance 0, marked characters
    Note over T: 0.5 s with no key
    T->>U: QuickApplyPressed
    U->>F: apply
    F->>E: SetLayer(LAYER_QUICK)
    User->>T: clicks a row of the log
    T->>T: close the drop-down
    T->>U: QuickCommitted{QUICK_FIELD_TAG}
    U->>F: apply
    alt the engine has the quick filter as entered
        F->>F: put applied.quick.tag at the top of recent.tag
    else the reply has not come
        F->>F: add the tag to committing
        E-->>F: FiltersReplied, no error
        F->>F: put applied.quick.tag at the top of recent.tag
    end
    F-->>U: QuickRecentChanged{tag}
    U->>S: PutSetting{{"logcat.recent", "tag"}, list}
```

`QuickCommitted` applies the quick filter at once if the engine does not have
it as entered. So a click outside, before the pause of 0.5 s, still applies the
filter.

If the engine refused the quick filter, `FiltersUpdate` clears `committing`,
and adds nothing to a recent list. It adds a field to its list only if the
field has text, and if its
text is not already the top of its list. So a field that did not change does
not cause a write.

Enter in a quick field sends `QuickCommitted` too. Enter closes the drop-down.
In Dear ImGui, Enter also takes the keyboard from the field. In the VSCode page,
the field keeps the keyboard.

The Tab key moves the keyboard to the next field. The field that loses the
keyboard sends `QuickCommitted`. When the view sends `QuickCommitted` for Enter,
it does not send it again when the field loses the keyboard in the same frame.

A user can leave a field while the list layer waits for its reply. Then
`FiltersUpdate` sends the quick layer after the reply. It adds the field to its
list when the engine takes that layer.

### 2.5 The user picks a recent value

```mermaid
sequenceDiagram
    actor User
    participant T as TopBar
    participant U as AppUpdate

    User->>T: Down key in the Tag field
    T->>T: select the first row
    User->>T: Enter, or a click on "WindowManager"
    T->>T: close the drop-down
    T->>U: QuickEdited, with the tag "WindowManager"
    T->>U: QuickCommitted{QUICK_FIELD_TAG}
    Note over U: the same as 2.4, from QuickCommitted
```

A press of the mouse on the drop-down does not count as leaving the field. The
view sends `QuickCommitted` once, for the picked value.

For the search field, the TopBar sends `SearchEdited` with the text, and then
`SearchPressed`. The regex button and the case button do not change.

### 2.6 The user searches

```mermaid
sequenceDiagram
    actor User
    participant T as TopBar
    participant U as AppUpdate
    participant Q as SearchUpdate
    participant E as Engine
    participant S as Store

    User->>T: types "timeout", presses Enter
    T->>U: SearchPressed
    U->>Q: apply
    Q->>Q: sentText = entered.pattern
    Q->>E: SearchSubmitted(pattern)
    E-->>Q: SearchReplied, no error
    Q->>Q: put sentText at the top of recent
    Q-->>U: SearchRecentChanged
    U->>S: PutSetting{{"logcat.recent", "search"}, list}
```

### 2.7 The VSCode page

The page gets the state from the app in the parts of `view.fbs`. The design
adds these fields and intents:

| Change | What it holds |
|---|---|
| `FiltersSection.suggestions` | For each quick field, in the order PID, TID, Tag, Message: the matches of its recent list for its text |
| `SearchSection.suggestions` | The matches of the recent list of the search for its text |
| `Suggestion` | `text`, `distance`, and `marks`: the byte offsets of the matched characters |
| `SuggestionList` | The `Suggestion` list of one quick field. `view.fbs` cannot hold a vector of vectors |
| Intent `QuickCommit` | `QuickCommitted`, with the field |

The text of the field is in the state. So the matches change each time that
the text changes, and `StateWriter` sends them with the part.

`Toolbar.ts` draws the drop-down in HTML, with the same rules as section 5. It
keeps which drop-down is open. On `blur` of a quick field, it sends
`QuickCommit`. A `mousedown` on the drop-down calls `preventDefault`, so the
field keeps the keyboard until the pick.

## 3. Low-level design

This section names the code parts and their links.

```mermaid
classDiagram
    class Value {
        <<variant>>
        bool
        int64_t
        double
        string
        List
        Records
    }
    class Record {
        vector~Field~ fields
        find(key) Scalar*
    }
    class AppSettings {
        read(store)$ AppState
        filterList(filters)$ vector~Cmd~
        quickRecent(filters, field)$ vector~Cmd~
        searchRecent(search)$ vector~Cmd~
    }
    class RecentList {
        MAX_COUNT$ 20
        MAX_LENGTH$ 1000
        pushed(list, value)$ bool
    }
    class RecentMatch {
        allowedDistance(queryLength)$ size_t
        allowedSpread(queryLength)$ size_t
        suggest(list, query)$ vector~Suggestion~
    }
    class Suggestion {
        size_t index
        size_t distance
        size_t spread
        vector~size_t~ marks
    }
    class FiltersState {
        vector~FilterItem~ items
        array~RecentValues,4~ recent
        QuickFieldMask committing
        bool keepList
    }
    class SearchState {
        RecentValues recent
        optional~string~ sentText
    }
    class FiltersOut {
        <<variant>>
        FiltersSubmitted
        FilterListChanged
        QuickRecentChanged
    }
    class SearchOut {
        <<variant>>
        ...
        SearchRecentChanged
    }
    Value o-- Record
    AppSettings ..> Value
    AppSettings ..> FiltersState
    AppSettings ..> SearchState
    FiltersState ..> RecentList
    SearchState ..> RecentList
    RecentMatch ..> Suggestion
    FiltersOut ..> FiltersState
    SearchOut ..> SearchState
```

| Part | Notes |
|---|---|
| `Record` | A class that holds `std::vector<std::pair<std::string, Scalar>>`, in the order that `TomlCodec` read them. `fields()` gives them, and `find(name)` gives one. A field name follows the rules of a key. |
| `Records` | `std::vector<Record>`. `TomlCodec` reads an array of tables as `Records` only if each table holds only scalars. Other arrays of tables stay as raw text, as before. It writes `Records` as `[[key]]` blocks after the other keys. `TomlCodec` writes an empty `Records` as `key = []`. A later read gives an empty `List`. A feature gets no records from either value. |
| `AppSettings` | Static functions, in `modules/logcat/app`. It is the only part of the app that knows the names of sections and keys, and the shape of a filter record. For each list that it writes, it also makes a `PutVersion`, which sets the version of the section. |
| `RecentValues` | `std::vector<std::string>`, newest first. |
| `RecentList` | Static functions. `pushed` gives false in three cases: the value is empty, the value is longer than `MAX_LENGTH`, or the value is already the top. |
| `RecentMatch` | Static functions. It compares bytes. It folds ASCII letters to one case. Other bytes compare as they are. `suggest` gives at most 20 suggestions. |
| `Suggestion` | `index` is the place of the value in the recent list. For a row with distance 1 or 2, `spread` counts only the query characters that matched. `marks` are the byte offsets of the matched characters, for the highlight. |
| `QuickField` | An enum: `QUICK_FIELD_PID`, `QUICK_FIELD_TID`, `QUICK_FIELD_TAG`, `QUICK_FIELD_MESSAGE`. |
| `QuickFieldMask` | One bit for each `QuickField`. |
| `FiltersState::committing` | The fields that the user left while the quick layer waited for its reply. |
| `FiltersState::keepList` | False when the section came from a newer build. |
| `SearchState::sentText` | The text in the field when the user pressed Enter. |
| `QuickCommitted` | A new `FiltersMsg`, with a `QuickField`. It applies the quick filter if needed, and adds the field to its recent list. Enter sends it in place of `QuickApplyPressed`. The pause still sends `QuickApplyPressed`. |
| `FilterListChanged` | A new `FiltersOut`. It has no fields. `AppUpdate` reads `items` from the state. |
| `QuickRecentChanged` | A new `FiltersOut`, with a `QuickField`. |
| `SearchRecentChanged` | A new `SearchOut`, with no fields. |
| `ui::TextField` | Its result also tells when the field got the keyboard (`activated`) and when it lost the keyboard (`left`). |
| `ui::Suggestions` | Draws the drop-down under the last item. It takes the rows, the selection, and the width of the field. It gives the picked row. A press of the mouse on it does not take the keyboard from the field. |
| `TopBarMemory` | Which field has an open drop-down, and its selection. |

A filter record has these fields. The app writes a field only when it has a
value that is not the default.

| Field | Type | Default | Notes |
|---|---|---|---|
| `kind` | text | none | `positive`, `negative` or `color`. The app drops a record with another kind, or with none. |
| `enabled` | true or false | true | |
| `name` | text | `''` | |
| `color` | text | none | The name of a user color, such as `blue` or `blue-lighter`. In version 1 it was the number of a mark color: the app reads it as the user color in its place. See [user colors](../user-colors/INTENT.md). |
| `style` | text | `text` | `text` or `highlight`. The app reads another value as `text`. |
| `levels` | text | `''` | The letters of the levels, such as `'WEF'`. The app ignores an unknown letter. |
| `pid`, `tid`, `tag`, `message`, `line` | text | none | The pattern of that field. |
| `pidIgnoreCase`, and the same for each pattern | true or false | false | |

## 4. Pseudocode

This section shows the main interfaces.

```cpp
namespace iv::kvstorage {

// One field of a record.
using Field = std::pair<std::string, Scalar>;

// A group of scalars with names, such as one filter. A record cannot hold a
// list or a record.
class Record {
 public:
  explicit Record(std::vector<Field> i_fields);
  const std::vector<Field>& fields() const;  // in the order they were read
  const Scalar* find(std::string_view i_name) const;
};
using Records = std::vector<Record>;

using Value = std::variant<bool, int64_t, double, std::string, List, Records>;

}  // namespace iv::kvstorage
```

```cpp
namespace iv::logcat {

using RecentValues = std::vector<std::string>;  // newest first

// What the app keeps of itself between runs, and where.
class AppSettings {
 public:
  static constexpr int64_t FILTERS_VERSION = 2;
  static constexpr int64_t RECENT_VERSION = 1;

  // The first state of the app. With no store, the default state.
  static AppState read(const kvstorage::Store* i_store);

  // The settings for what changed. Each command is a PutSetting, or a
  // PutVersion for the section.
  static std::vector<Cmd> filterList(const FiltersState& i_state);
  static std::vector<Cmd> quickRecent(const FiltersState& i_state,
                                      QuickField i_field);
  static std::vector<Cmd> searchRecent(const SearchState& i_state);
};

class RecentList {
 public:
  static constexpr size_t MAX_COUNT = 20U;
  static constexpr size_t MAX_LENGTH = 1000U;

  // Puts the value at the top, removes its copy, and drops the oldest past
  // MAX_COUNT. False if the list did not change.
  static bool pushed(RecentValues& o_list, std::string_view i_value);
};

// A value of a recent list that a drop-down shows.
struct Suggestion {
  size_t index = 0U;          // in the recent list
  size_t distance = 0U;       // 0: all of the query, in order
  size_t spread = 0U;         // other characters between the marks
  std::vector<size_t> marks;  // byte offsets of the matched characters
};

// Which values of a recent list match a query, and in which order.
class RecentMatch {
 public:
  // 0 for a query of 1 or 2 characters, 1 for 3 to 5, 2 for 6 or more.
  static size_t allowedDistance(size_t i_queryLength);

  // The largest spread that shows: 3 times the length of the query.
  static size_t allowedSpread(size_t i_queryLength);

  // The values with a distance that the query allows: by distance, then by
  // spread for distance 0, then newest first. All values, newest first, with
  // no marks, for an empty query.
  static std::vector<Suggestion> suggest(const RecentValues& i_list,
                                         std::string_view i_query);
};

}  // namespace iv::logcat
```

`RecentMatch` finds the distance with one scan of the value. It does not fill
a table of the length of the query times the length of the value. The distance
is at most 2, so the scan keeps three counters. Counter `k` counts the
query characters that the scan matched, when it can skip at most `k` of them.
To match the earliest character that fits is the best choice for a
subsequence. So the scan is exact.

```cpp
const size_t n = query.size();
std::array<size_t, 3> done = {0, 0, 0};  // query characters done, for k = 0..2
// The query characters that counter k skipped: at most k of them.
std::array<std::vector<size_t>, 3> skipped;
// A skip of one query character moves counter k past counter k - 1.
auto skip = [&] {
  for (size_t k = 1; k < done.size(); ++k) {
    if (done[k - 1] < n && done[k - 1] + 1 > done[k]) {
      done[k] = done[k - 1] + 1;
      skipped[k] = skipped[k - 1];
      skipped[k].push_back(done[k - 1]);  // this query character is a typo
    }
  }
};
skip();
for (const char c : value) {
  for (size_t& count : done) {
    if (count < n && fold(query[count]) == fold(c)) {
      ++count;
    }
  }
  skip();
}
// The distance is the smallest k with done[k] == n. None if it is more than
// allowedDistance(n). The query characters that matched are the query
// without skipped[k].
```

The scan costs 3 steps for each byte of each value. For 20 values of 1,000
bytes, that is 60,000 steps for each key.

Then `RecentMatch` finds the place with the smallest spread. It uses the
query characters that matched: the whole query for distance 0, and the query
without `skipped[k]` for distance 1 or 2. The earliest place can be in parts, while the query is in one piece
later in the value. A scan from each start does not help: it costs much more,
and the earliest place after a start can still be in parts. The search goes
forward and back instead:

```cpp
// The smallest window of the value that has the matched characters in order.
// Here, query is those characters.
size_t from = 0;
while (from < value.size()) {
  // Forward: the earliest end of a match that starts at or after from.
  const std::optional<size_t> end = matchEnd(value, query, from);
  if (!end) {
    break;
  }
  // Back: from that end, match the query from its last character. Each step
  // takes the latest character that fits, which gives the tightest start.
  const size_t start = matchStart(value, query, *end);
  keepIfSmaller(start, *end);  // the window, and its marks
  from = start + 1;            // a later window must start after this start
}
// spread = (end - start + 1) - query.size(), of the smallest window.
// The value does not show if spread > allowedSpread(query.size()).
```

Each loop moves `from` past one more start. In the worst case the search
costs the length of the query times the length of the value. For a query of 10
characters and 20 values of 1,000 bytes, that is 200,000 steps for each key.
Most values are much shorter.

For a value with distance 1 or 2, more than one choice of typos can be
possible. The search checks only the typos that the scan chose. Another choice can
have a smaller spread. This case is rare, and these rows are guesses.

In `AppUpdate`:

```cpp
void onFilters(const FiltersOut& i_out, const AppState& i_state, Cmds& o_cmds) {
  std::visit(overloaded{
      [&](const FiltersSubmitted& i_submitted) { /* as now */ },
      [&](const FilterListChanged&) {
        if (i_state.filters.keepList) {
          append(o_cmds, AppSettings::filterList(i_state.filters));
        }
      },
      [&](const QuickRecentChanged& i_changed) {
        append(o_cmds, AppSettings::quickRecent(i_state.filters, i_changed.field));
      }}, i_out);
}

// AppStarted: apply the filter list that the settings gave.
toFilters(FiltersApplyPressed{}, i_state, cmds);
```

In `FiltersUpdate`:

```cpp
void on(const QuickCommitted& i_msg, FiltersState& o_state, Outs& o_out) {
  if (isApplying(o_state)) {
    o_state.committing |= bit(i_msg.field);
  } else if (FilterChanges::quickNeedsReading(o_state)) {
    o_state.committing |= bit(i_msg.field);
    submitQuick(o_state, o_out);
  } else if (!isRejected(o_state)) {
    record(i_msg.field, o_state, o_out);  // RecentList::pushed, then
                                          // QuickRecentChanged
  }
}

// In on(FiltersReplied): with no error for LAYER_QUICK, record each field of
// committing. Clear committing in all cases.
```

The text of `logcat.filters.toml` on desktop:

```toml
version = 2

[[filters]]
kind = 'negative'
name = 'noise'
tag = 'chatty|Choreographer'

[[filters]]
kind = 'color'
color = 'magenta-lighter'
style = 'highlight'
levels = 'EF'
message = '\bFATAL\b|"crash"'
messageIgnoreCase = true

[[filters]]
kind = 'positive'
enabled = false
pid = '^1277$'
```

The text of `logcat.recent.toml`:

```toml
version = 1
tag = ['ActivityManager', 'WindowManager', 'chatty']
message = ['\d+ ms$', 'timeout']
search = ['ANR in', 'Fatal signal']
```

## 5. The drop-down

This section describes how the drop-down looks and acts. The mockup is
[recent-values](../../ui-mockup/recent-values/index.html).

- The drop-down opens when the field gets the keyboard. It stays open while
  the user types. It closes when the user:
  - presses Enter, Escape or the Tab key,
  - clicks outside the drop-down,
  - picks a row.
- The next key in the field opens the drop-down again.
- Its left edge is the left edge of the field. Its width is the width of the
  widest row that it shows, or the width of the field if that is more. The width
  is never less than 240 px and never more than 480 px. If it would go past the
  right edge of the window, it moves to the left.
- Each row shows the value in the monospace font. The matched characters are
  in the accent color and in bold. A row with distance 1 or 2 has the chip "Did
  you mean" at its right end. A value that is too long ends in "…".
- The rows are in the order of `RecentMatch::suggest`. All 20 rows show, with
  no scroll bar.
- If no row shows, the drop-down has one line, in the dim color:
  - with text in the field: "Enter or click outside to keep this value",
  - with no text and an empty recent list: "No recent values".
- Down and Up move the selection. No row is selected when the drop-down opens.
  Enter picks the selected row. With no selection, Enter keeps the text.
- In Dear ImGui, Escape also restores the text that the field had when it got
  the keyboard.

## 6. Tests

This section lists the tests.

| Test | What it checks |
|---|---|
| `TomlCodecTest` | `Records` do not change when the codec writes them and reads the text again. A table with a list in it stays as raw text. An empty `Records` gives an empty `List` when the codec reads it again. |
| `StoreTest` | `MAX_SECTION_BYTES` applies to a `Records` value too. |
| `RecentListTest` | A value goes to the top. A copy moves to the top. The 21st value drops the oldest. An empty or too long value changes nothing. |
| `RecentMatchTest` (distance) | `actmgr` matches `ActivityManager` with distance 0, and marks the right characters. Case does not matter. `ActivityMnaager` gives `ActivityManager` with distance 1. A query of 2 characters allows no typo. A query of 6 allows 2, and not 3. An empty query gives all values. |
| `RecentMatchTest` (order and spread) | Order is by distance. For distance 0, `xxmgr`, `xmxgxr` and `xmxxxxgxxxr` have spread 0, 2 and 7, and come in that order. In `xmxgxr-mgr`, the marks are on the last `mgr`. Equal distance and spread go newest first. |
| `RecentMatchTest` (limit and typos) | With the query `mgr`, a value with spread 9 shows, and a value with spread 10 does not. A long value that has the query only far apart does not show. For `mgrz`, the value `m` + 20 × `x` + `mgr` has distance 1 and spread 0, and the marks are on the last `mgr`. |
| `RecentMatchTest` (random pairs) | The scan agrees with a full table of the longest common subsequence. The window search agrees with a check of all places. The characters that matched always fit the value in order. |
| `AppSettingsTest` | An empty store gives the default state. A filter list does not change when the app writes it as a value and reads it again. The app drops a record with a bad kind. A field of the wrong type gets its default. A newer version sets `keepList` to false. IDs go from 1, and `lastId` is the count. |
| `FiltersUpdateTest` (recent lists) | `QuickCommitted` adds the applied field to its list. It applies the quick filter if the engine does not have it. During a reply, it waits for the reply. After the engine refuses, it adds nothing. An empty field adds nothing. |
| `FiltersUpdateTest` (filter list) | Each change to `items` gives `FilterListChanged`. A reply alone does not give `FilterListChanged`. |
| `SearchUpdateTest` | A taken search adds the typed text to the list, not the escaped pattern. A refused search adds nothing. |
| `AppUpdateTest` | `AppStarted` applies a list with a filter that is on. `FilterListChanged` gives `PutSetting`, and gives nothing when `keepList` is false. |
| `DesktopUiTest` (the drop-down) | The drop-down opens on focus and shows the empty line. A click outside sends `QuickCommitted` one time. A pick with the mouse sends the edit and one `QuickCommitted`. Down, then Enter, picks a row. Enter with no selection keeps the text. |
| `AppClientTest` | The suggestions of each field are in their parts of `view.fbs`. `QuickCommit` applies the quick filter. |
| `suggestions.test.ts` (VSCode) | It checks the marked parts of a value and the choice of a row with the keys. It also checks the empty line and the move to the left at the window edge. The page has no test with a DOM. |

## 7. Risks

This section lists the risks and what the design does about each one.

| Risk | What the design does |
|---|---|
| In Dear ImGui, a click on the drop-down takes the keyboard from the field. Then the field sends `QuickCommitted` for the typed text before the pick. | Dear ImGui takes the keyboard from a field at each press of the mouse. `ui::Suggestions` tells the view when a press is on a row. The view does not send `QuickCommitted` when such a press takes the keyboard, and it keeps the drop-down open until the pick. The window of the drop-down does not take the focus when it appears. `DesktopUiTest` checks this. |
| The open drop-down of a quick field covers the search field under it. | Escape or a click outside closes the drop-down. The user knows this from VSCode. |
| The filter list applies at start with a pattern that the engine refuses. | The panel shows the error, as it does when the user applies the filter list. The other layers still work. |
| Two windows change the filter list. The last write removes the changes of the other window. | The intent accepts this. One list is one setting, so the list is never a mix of two windows. |
| A filter list that is larger than 64 KB fails to save. | The store refuses the change and logs it. The list stays in memory. A list of 64 KB holds some hundreds of filters. |
| An older build writes the filter list, and loses the fields of a newer build. | The version of the section rises when the record gets a field that an older build must not lose. An older build does not write a section of a newer version. |
| A character of more than one byte, such as a Korean character, counts as more than one character for the distance. | The intent accepts this for now. Logcat tags and patterns are mostly ASCII. |
