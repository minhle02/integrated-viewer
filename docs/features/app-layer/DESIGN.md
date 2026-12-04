# App layer: design

**Status:** approved on 2026-12-03. The runtime (section 4), `ui-table` and the app layer of task 3.5 are built: files, filters, log, search, copy and rows, with the root that joins them. The views and the desktop app are built too (task 3.6), and bookmarks (2026-12-03, ahead of M5). Not built: devices.

Covers the Elm runtime, the state of each feature, and how views are wired to it. Requirements are in [../../INTENT.md](../../INTENT.md). The code below is pseudocode: it fixes names and shapes, not every detail.

## 1. Philosophy

- One Model holds all app state, as a tree of feature states.
- Each feature owns its State, Msg, Out and update function.
- Lifecycles are explicit state machines inside a feature's State.
- A message that does not fit the current state is ignored.
- Only update functions change state, one message at a time, on the UI thread.
- Update functions are pure: state and message in, new state and outputs out.
- Effects are data. Only the effect runner performs them.
- Messages say what the user meant or what happened, never raw mouse or key input.
- Features never call each other. Their parent routes their outputs.
- Views read state and send messages. They change nothing in the Model.
- The Model holds what the screen needs, never the whole log.
- Logcat code is organised by feature. Reusable widgets are UI kit components.

## 2. Organisation

**Logcat is organised by feature. The UI kit is organised by component.**

- A **feature** knows logcat, has state and messages, and has a view: log, filters, search.
- A **component** knows nothing of logcat and keeps no app state: button, table, dialog.

The app and the views stay separate libraries, so the build still keeps ImGui out of the app. Both have the same feature folders.

```
modules/mvu/                 the Elm runtime: no logcat, no ImGui
modules/ui-table/            table scroll and selection: no ImGui
modules/ui-kit/              components
modules/logcat/app/
              AppState, AppMsg, AppUpdate, Cmd, Host, LogcatEffects, EngineSource
  rows/       RowList: a list of fetched rows, used by log and search
  files/      FilesState, FilesMsg, FilesUpdate
  log/        LogState, LogMsg, LogUpdate
  filters/    FiltersState, FiltersMsg, FiltersUpdate
  search/     SearchState, SearchMsg, SearchUpdate
  copy/       CopyState, CopyMsg, CopyUpdate
  bookmarks/  BookmarksState, BookmarksMsg, BookmarksUpdate, BookmarkList
  device/     (M4)
modules/logcat/ui/
  app/AppView, files/FilesPanel, log/LogView, filters/FilterPanel, search/SearchPanel, BookmarkPanel, ...
```

## 3. How a user action is handled

### 3.1 Every action

```mermaid
sequenceDiagram
    actor U as User
    participant V as View
    participant R as Runtime
    participant A as AppUpdate
    participant F as Feature update
    participant E as Effects
    participant N as Engine

    U->>V: click, key, wheel
    V->>R: dispatch(Msg), queued
    Note over R: next step, before drawing
    R->>A: apply(state, Msg)
    A->>F: apply(its slice, its Msg)
    F-->>A: new slice and outputs
    A-->>R: new state and Cmds
    R->>E: run(Cmd)
    E->>N: post request
    E-->>R: dispatch(reply Msg), if one is due
    N-->>R: events, collected by EngineSource at a later step
    R->>V: draw(state)
```

In the diagrams below, `Runtime` is left out where it only passes a message on. "Engine" stands for `InputManager` and `Session`.

**The app counts loads.** The engine numbers its loads from 1: one for each `OpenFiles` and `CloseSession`, and each `SetFilters` while files are open. The app counts the same, and drops events with a lower number. It counts an `OpenFiles` or `CloseSession` as it posts it, and a `SetFilters` once the engine has taken it, so that a refused set changes nothing. So what is left of a replaced load is ignored, even before the new one has said anything.

Searches are counted the same way. The engine numbers them from 1 within a load, and a `ClearSearch` takes a number too.

### 3.2 Loading new log files

```mermaid
sequenceDiagram
    actor U as User
    participant V as Views
    participant A as AppUpdate
    participant F as Files
    participant L as Log
    participant E as Effects
    participant N as Engine

    U->>V: press Open
    V->>A: FilesBrowsePressed
    A->>F: apply
    A->>E: ChooseFiles
    E-->>A: FilesChosen(paths)
    A->>F: sort by name, hold them for ordering
    U->>V: reorder if needed, confirm
    V->>A: FilesOpenPressed
    A->>F: state Loading
    F-->>A: FilesOpening
    A->>L: RowsClear (also search and bookmarks)
    A->>E: PostRequest(OpenFiles)
    E->>N: OpenFiles
    N-->>A: RowCountChanged(run n, 0)
    N-->>A: RowCountChanged(run n, 5000), LoadProgress
    A->>L: RowsCounted(5000)
    A->>F: progress
    V->>V: table draws placeholders
    V->>A: RowsReported(scroll, visible 0 to 40)
    A->>L: apply
    L-->>A: RowsWanted(0, 40, ticket 1)
    A->>E: PostRequest(FetchRows)
    E->>N: FetchRows
    N-->>A: RowsReady(ticket 1)
    A->>L: RowsArrived
    V->>V: table draws the rows
    N-->>A: LoadFinished
    A->>F: state Loaded
```

The table tells the app how many rows fit, so the first fetch comes from the view's first report.

### 3.3 Scrolling the log

```mermaid
sequenceDiagram
    actor U as User
    participant V as LogView
    participant A as AppUpdate
    participant L as Log
    participant E as Effects
    participant N as Engine

    U->>V: wheel, drag or key
    V->>V: table moves, draws held rows or placeholders
    V->>A: RowsReported(scroll, visible, selection)
    A->>L: apply
    alt rows in view are held or already asked for
        L-->>A: nothing
    else
        L-->>A: RowsWanted(visible, new ticket)
        A->>E: PostRequest(FetchRows)
        E->>N: FetchRows, replaces one still waiting
        N-->>A: RowsReady
        A->>L: RowsArrived
        L-->>A: RowsWanted(a page above and below)
    end
```

A view that follows the newest line goes the other way round, so that it never shows placeholders for rows just added: the tail is fetched first, and the list takes the new count only when those rows arrive. One such fetch is on its way at a time.

### 3.4 Changing a filter

```mermaid
sequenceDiagram
    actor U as User
    participant V as FilterPanel
    participant A as AppUpdate
    participant F as Filters
    participant L as Log
    participant E as Effects
    participant N as Engine

    U->>V: edit a filter
    V->>A: FilterChanged
    A->>F: change the user's list only
    U->>V: Apply or Enter
    V->>A: FiltersApplyPressed
    A->>F: state Applying
    F-->>A: FiltersSubmitted(set)
    A->>E: PostRequest(SetFilters)
    E->>N: SetFilters
    alt rejected, such as a bad regex
        E-->>A: RequestReplied(error)
        A->>F: state Rejected, the user's list kept
    else accepted
        E-->>A: RequestReplied(ok, a load started)
        A->>F: the set sent becomes applied
        A->>A: count the load
        A->>L: RowsReload
        Note over L: Seeking. The old rows are cleared at once
        L-->>A: RowsWanted(line at the top of the screen)
        A->>E: PostRequest(FetchRows)
        E->>N: FetchRows, waits in the new load until that line is there
        N-->>A: RowsReady(run n+1, anchor row)
        A->>L: RowsArrived
        Note over L: Showing, the same line at the top
    end
```

A change of color, order or name, or switching a color filter off, only changes how rows are drawn. No request is made, and Apply has nothing to do.

### 3.5 Bookmarks

A line is bookmarked from the right-click menu, with `BookmarkAdded`. A bookmark whose line the filters hide is greyed out and cannot be clicked.

```mermaid
sequenceDiagram
    actor U as User
    participant V as BookmarkPanel
    participant A as AppUpdate
    participant B as Bookmarks
    participant L as Log
    participant E as Effects
    participant N as Engine

    Note over V: hidden lines have disabled bookmarks
    U->>V: click an enabled bookmark
    V->>A: BookmarkPressed(id)
    A->>B: apply
    B-->>A: BookmarkOpened(LineId)
    A->>L: RowsReveal(LineId)
    Note over L: Seeking
    L-->>A: RowsWanted(LineId)
    A->>E: PostRequest(FetchRows)
    E->>N: FetchRows, waits if the line is not loaded yet
    N-->>A: RowsReady(anchor row, rows)
    A->>L: RowsArrived
    L->>L: select the row, set jumpTo
    Note over L: Showing
```

A click on a search result is the same, starting at `RowsReveal`. Scrolling, or selecting another row, cancels the jump.

Which bookmarks to disable, the app works out itself: there are at most 20, and each keeps a copy of its row. When one is added, and when the engine takes new filters (`BookmarksFiltered`), each is parsed and put to a `FilterEvaluator`, the code the engine uses. Opening or closing files clears them (`BookmarksCleared`).

## 4. The Elm runtime

```mermaid
classDiagram
    direction TB

    class Feature {
        <<concept>>
        +State
        +Msg
        +Out
        +apply(State, Msg)$ Step
    }
    class Step {
        <<struct>>
        +state
        +out
    }
    class Runtime~Root~ {
        +dispatch(Msg) void
        +step() void
        +state() State
        +dispatcher() Dispatch
    }
    class Dispatch~Msg~ {
        +send(Msg) void
        +child() Dispatch
    }
    class Compose {
        +child(slot, Msg)$ outputs
    }
    class EffectRunner {
        <<interface>>
        +run(Cmd, Dispatch) void
    }
    class Source {
        <<interface>>
        +poll(Dispatch) void
    }
    class AppUpdate
    class LogcatEffects
    class EngineSource
    class Host {
        <<interface>>
        +chooseFiles(done) void
        +setClipboard(text) void
    }

    Feature ..> Step : returns
    Runtime ..> Feature : applies the root
    Runtime ..> EffectRunner : runs Cmds with
    Runtime o-- Source : polls
    Runtime ..> Dispatch : gives out
    AppUpdate ..|> Feature : the root, Out is Cmd
    AppUpdate ..> Compose : applies children with
    LogcatEffects ..|> EffectRunner
    EngineSource ..|> Source
    LogcatEffects --> InputManager : posts to
    LogcatEffects --> Host : uses
    EngineSource --> Session : drains
```

```cpp
namespace iv::mvu {

template <class State, class Out>
struct Step {
  State state;
  std::vector<Out> out;  // what is asked of whoever applied it
};

// A C++20 concept: a compile-time check that a type has these members.
// The root is a feature too, whose Out is a command.
template <class F>
concept Feature = requires(typename F::State i_state,
                           const typename F::Msg& i_msg) {
  { F::apply(std::move(i_state), i_msg) }
      -> std::same_as<Step<typename F::State, typename F::Out>>;
};

template <class Msg>
class Dispatch {
 public:
  void send(Msg i_msg) const;
  // For a child view: its messages arrive wrapped in a Wrapper.
  template <class Wrapper>
  Dispatch<decltype(Wrapper::msg)> child() const;
};

class Compose {
 public:
  // Applies a child to its slice of the state, and returns what it asks.
  template <Feature F>
  static std::vector<typename F::Out> child(typename F::State& o_slot,
                                            const typename F::Msg& i_msg);
};

template <class Cmd, class Msg>
class EffectRunner {
 public:
  virtual ~EffectRunner() = default;
  virtual void run(const Cmd& i_cmd, const Dispatch<Msg>& i_dispatch) = 0;
};

// Something that has news of its own, such as an engine.
template <class Msg>
class Source {
 public:
  virtual ~Source() = default;
  virtual void poll(const Dispatch<Msg>& i_dispatch) = 0;
};

template <Feature Root>
class Runtime {
 public:
  // dispatch queues, and wakes the window. Nothing changes during a draw.
  void dispatch(typename Root::Msg i_msg);
  // Polls the sources, then applies messages and runs commands until none
  // are left.
  void step();
  const typename Root::State& state() const;
};

}  // namespace iv::mvu
```

`dispatch` is for the UI thread only. A `Host` that answers on another thread must hand its answer over to the UI thread.

## 5. Features and their state

| Feature | Owns | Phases | Built in |
|---|---|---|---|
| files | paths, their order, progress | Closed, Loading, Loaded, Failed. A new order can be arranged beside any of them | built |
| rows (shared) | row count, scroll, selection, rows held | Showing, Seeking | built |
| log | a rows list, the line for the detail panel | those of rows | built |
| filters | the user's filters, the quick filters, the set the engine has | Editing, Applying, Rejected | built |
| search | pattern, progress, a rows list of results | Idle, Starting, Running, Done, Stopped | built |
| copy | the copy being collected | Idle, Collecting, Done, Incomplete | built |
| bookmarks | up to 20 rows, which of them are hidden, the applied filters | none: a plain list | built |
| device | devices, the chosen one, the stream | Idle, Starting, Running, Stopping, Failed | M4 |

The text of the selected lines is kept by each rows list, which has both the selection and the rows held (`SelectedLines`). A copy takes what is there; the copy feature fetches the rest in one request, and fills the clipboard when it arrives.

```mermaid
stateDiagram-v2
    state "rows list" as rows {
        [*] --> Showing
        Showing --> Seeking : reload or reveal
        Seeking --> Showing : the line arrives
        Seeking --> Showing : the user scrolls
        Seeking --> Seeking : reload or reveal again
    }
```

```mermaid
stateDiagram-v2
    state "filters" as filters {
        [*] --> Editing
        Editing --> Applying : Apply
        Applying --> Editing : accepted
        Applying --> Rejected : refused
        Rejected --> Editing : edit
    }
```

```mermaid
stateDiagram-v2
    state "device stream (M4)" as device {
        [*] --> Idle
        Idle --> Starting : Start
        Starting --> Running : first answer
        Starting --> Failed : error
        Running --> Stopping : Stop
        Running --> Failed : disconnect or full disk
        Stopping --> Idle : stopped
        Failed --> Starting : Start
    }
```

Pause is a flag of `Running`, since it freezes the view only.

## 6. Wiring

### 6.1 The shared rows list

```cpp
// rows/RowListState.h
enum SeekPurpose : uint8_t {
  SEEK_PURPOSE_KEEP_PLACE = 0,  // after new filters
  SEEK_PURPOSE_REVEAL,          // bookmark, search result
  SEEK_PURPOSE_MAX,
};
struct Showing {};
struct Seeking {
  LineId line;
  SeekPurpose purpose;
  uint64_t ticket;
  uint64_t rowCount;  // the newest count heard
  bool stale;         // the rows are being read again: none are shown
};
struct RowListState {
  uint64_t rowCount = 0U;
  ui::ScrollState scroll;
  std::optional<ui::TableSelection> selection;
  ui::RowRange visible;
  uint64_t firstHeld = 0U;
  std::vector<Row> held;
  std::optional<PendingFetch> pending;  // ticket and rows asked for
  std::optional<uint64_t> jumpTo;       // for the table, once
  std::variant<Showing, Seeking> phase;
};

// rows/RowListMsg.h
struct RowsReported { ui::ScrollState scroll; ui::RowRange visible;
                      std::optional<ui::TableSelection> selection; };
struct RowsCounted { uint64_t rowCount; };
struct RowsArrived { uint64_t ticket; uint64_t firstRow; uint64_t rowCount;
                     std::vector<Row> rows; };  // from either kind of answer
struct RowsReload {};
struct RowsReveal { LineId line; };
struct RowsClear {};
using RowListMsg = std::variant<RowsReported, RowsCounted, RowsArrived,
                                RowsReload, RowsReveal, RowsClear>;

// rows/RowListOut.h
struct RowsWanted { std::variant<uint64_t, LineId> start; uint32_t count;
                    uint64_t ticket; };
using RowListOut = std::variant<RowsWanted>;
```

```text
RowListUpdate::apply(state, msg):
  RowsReported   clear jumpTo
                 if Seeking and the user scrolled, or selected a row that
                   is not stale: phase = Showing
                 take scroll, visible, selection; clear jumpTo
                 want(state)
  RowsCounted    if Showing: take the count, or while following keep it
                   as `ahead`; want(state)
                 if Seeking: note it, and show it unless the rows are stale
  RowsReload     if there are rows and not following:
                   drop the held rows, keep count and scroll
                   phase = Seeking(top line, KEEP_PLACE)
                   out RowsWanted(that line)
                 else: drop the held rows, count = 0
  RowsReveal     stop following
                 phase = Seeking(line, REVEAL); out RowsWanted(line)
  RowsArrived    if Showing: hold the rows, unless those held fill the screen
                   and these do not
                   if following and these fill a screen further on: hold them,
                   and take the count up to the last of them
                   if fewer came than were asked for: stop, the next move asks
                   want(state)
                 if Seeking and the ticket is the seek's:
                   hold the rows, take the count, phase = Showing
                   (no line at or after the one sought: show the end)
                   KEEP_PLACE: scroll to the anchor row
                   REVEAL: select it, jumpTo it, stop following
                 if Seeking and another ticket: ignore
  RowsClear      back to the initial state

want(state):
  if Seeking: return
  if the rows in view are not held:
    if not pending either: out RowsWanted(view)
  else if there is an `ahead`:
    if nothing is pending: out RowsWanted(the rows ending at `ahead`)
  else if half a screen on each side is neither held nor pending:
    out RowsWanted(view and a screen on each side)
```

### 6.2 A feature with its own phases

```cpp
// filters/FiltersState.h
struct FilterItem { Filter filter; std::string name;
                    std::optional<uint8_t> color; };
struct FiltersEditing {};
struct FiltersApplying { FilterSet sent; };
struct FiltersRejected { RequestError error; };
struct FiltersState {
  std::vector<FilterItem> items;  // in the user's order
  Predicate quick;                // as entered
  FilterSet applied;              // what the engine has
  std::variant<FiltersEditing, FiltersApplying, FiltersRejected> phase;
  FilterId lastId;
};

// filters/FiltersMsg.h
using FiltersMsg = std::variant<FilterAdded, FilterChanged, FilterRemoved,
                                FilterMoved, FilterToggled, FiltersAllToggled,
                                QuickEdited, LevelToggled,
                                FiltersApplyPressed, FiltersReplied>;
using FiltersOut = std::variant<FiltersSubmitted>;
```

There is one list of filters, not a draft and an applied copy. Whether Apply has anything to do is worked out by `FilterChanges::needsReading`: whether the engine would show different lines, or have a color filter match differently. A level button sends the applied set with the new levels, so other changes keep waiting. `RowColor::of` picks a row's color from the filters that match it.

### 6.3 The root

```cpp
// app/AppState.h
struct AppState {
  FilesState files;
  FiltersState filters;
  LogState log;        // holds a RowListState
  SearchState search;  // holds another
  CopyState copy;
  uint64_t run = 0U;   // newest load asked for or heard of
};

// app/AppMsg.h: a feature is added with one line here and one branch below.
struct ToFiles   { FilesMsg msg; };
struct ToFilters { FiltersMsg msg; };
struct ToLog     { LogMsg msg; };
struct ToSearch  { SearchMsg msg; };
struct EngineEvent    { Event event; };
struct RequestReplied { RequestOrigin origin; bool startedLoad;
                        std::optional<RequestError> error; };
using AppMsg = std::variant<ToFiles, ToFilters, ToLog, ToSearch,
                            EngineEvent, RequestReplied>;

// app/Cmd.h
struct PostRequest  { Request request; RequestOrigin origin;
                      bool startsLoad; };
struct SetClipboard { std::string text; };
struct ChooseFiles  {};
using Cmd = std::variant<PostRequest, SetClipboard, ChooseFiles>;
```

```cpp
// app/AppUpdate.cpp
mvu::Step<AppState, Cmd> AppUpdate::apply(AppState i_state,
                                          const AppMsg& i_msg) {
  std::vector<Cmd> cmds;
  std::visit(
      mvu::Overloaded{  // the build fails if a message type has no branch
          [&](const ToLog& i_to) {
            for (const LogOut& out :
                 mvu::Compose::child<LogUpdate>(i_state.log, i_to.msg)) {
              onLog(out, i_state, cmds);  // RowsWanted -> FetchRows
            }
          },
          [&](const ToFilters& i_to) {
            for (const FiltersOut& out :
                 mvu::Compose::child<FiltersUpdate>(i_state.filters,
                                                    i_to.msg)) {
              // FiltersSubmitted -> SetFilters
              onFilters(out, i_state, cmds);
            }
          },
          [&](const EngineEvent& i_event) {
            // Drops events of a run older than i_state.run.
            onEngine(i_event.event, i_state, cmds);
          },
          // ToFiles and ToSearch likewise. Copy has no view of its own: the
          // lists hand it what to copy.
          [&](const RequestReplied& i_reply) {
            // A load started: count it, files Reloading, log RowsReload.
            onReply(i_reply, i_state, cmds);
          },
      },
      i_msg);
  return {std::move(i_state), std::move(cmds)};
}
```

### 6.4 Views

A view gets its feature's state, what it needs to read from elsewhere, and a dispatcher for its own messages only.

```cpp
class LogView {
 public:
  static void draw(const LogState& i_state,
                   const std::vector<FilterItem>& i_filters,  // row colors
                   const ui::Look& i_look, LogViewMemory& o_memory,
                   const mvu::Dispatch<LogMsg>& i_dispatch);
};

// log/LogView.cpp
const LogSource source(i_state, i_filters);  // implements ui::TableSource
const ui::TableResult result = ui::VirtualTable::draw(
    {.id = "log", .columns = o_memory.columns, .scroll = i_state.rows.scroll,
     .selection = i_state.rows.selection, .jumpTo = i_state.rows.jumpTo},
    source, i_look, o_memory.table);
if (changed(result, i_state.rows)) {
  i_dispatch.send(RowsReported{result.scroll, result.visible,
                               result.selection});
}
if (result.copy) {
  i_dispatch.send(LogCopyPressed{*result.copy});
}

// app/AppView.cpp: lays out the panels and hands each its part.
LogView::draw(i_state.log, i_state.filters.applied, i_look, o_memory.log,
              i_dispatch.child<ToLog>());
FilterPanel::draw(i_state.filters, i_look, o_memory.filters,
                  i_dispatch.child<ToFilters>());
```

Column widths, an unfinished drag and splitter sizes are view memory, not Model.

### 6.5 Main

```cpp
LogcatEffects effects(*input, *host);
EngineSource source(*session);
mvu::Runtime<AppUpdate> runtime({}, effects, {source}, window->waker());

while (window->frame([&] {
  runtime.step();
  AppView::draw(runtime.state(), look, memory, runtime.dispatcher());
})) {
}
```

## 7. Changes this needs elsewhere

| Where | Change | Why it is needed |
|---|---|---|
| engine (built) | `FetchRows` and `FetchResults` carry a ticket, which their answers repeat | the answer to a jump cannot otherwise be told from an older answer still on its way |
| engine (built) | `FetchCopy`, answered by `CopyReady`: several stretches of rows at once | a newer `FetchRows` replaces one still waiting |
| new `modules/ui-table` | `TableTypes`, `TableScroll`, `TableSelect` move there from the UI kit | the app holds these types and must not depend on the kit |
| new `modules/mvu` | section 4 | |
| `VirtualTable` (built) | a click stops following | decided on 2026-12-03 |
| `VirtualTable` (built) | it says which row was clicked | clicking a result again must jump again, which a changed selection does not tell |

**Later, not designed here:** copying by field, and making a filter from a line. They add items to the right-click menu and messages for them. The menu that is built keeps no app state: which menu is open is the widget's own.

## 8. Decisions

Made on 2026-12-03.

| Question | Decided |
|---|---|
| A bookmarked line that the filters hide | its bookmark is greyed out and cannot be clicked |
| Level buttons | apply as they are pressed |
| Selection after new filters | cleared, with the text already taken for copying |
| Bookmarks when other files are opened | cleared, since a line is named by its place in the file list |
