# App and UI: design

This file explains how the app meets [INTENT.md](INTENT.md).

## 1. Summary

This section gives the layers and the main rules of the design.

The app follows the Elm Architecture. The **Model** is the one object that holds all app state. Update functions change the Model, one message at a time. A **message** says what the user meant or what happened. Views read the Model and send messages. The **engine** holds the log and the filters. The Model holds only what the screen needs, so the log stays in the engine.

| Layer | Module | Knows |
|---|---|---|
| Runtime | `modules/mvu` | Elm only. No logcat. No Dear ImGui. |
| Table model | `modules/table-model` | Table scrolling and selection. No Dear ImGui. |
| UI kit | `modules/ui-kit` | Components and tokens. No logcat. |
| Window | `modules/ui-window` | SDL3, its renderer, and the Dear ImGui frame. |
| App | `modules/logcat/app` | The features: state, messages, and update. No Dear ImGui. |
| Views | `modules/logcat/ui` | Dear ImGui views of the features. Built from the kit. |
| App client | `modules/logcat/client` | The app without views. For a front end in another language, such as VSCode. |

**Philosophy**

- The Model holds all app state. It is a tree of feature states.
- Each feature owns its `State`, `Msg`, `Out`, and update function.
- Each feature's lifecycle is an explicit state machine, held in its `State`.
- A message that does not fit the current state is ignored.
- Only update functions change state. They run one message at a time, on the UI thread.
- Update functions are pure. They take a state and a message, and return a new state and outputs.
- Effects are data. Only the effect runner performs them.
- A message says what the user meant or what happened. It never holds raw mouse or key input.
- Features never call each other. Each feature's parent routes its outputs.
- Views read state and send messages. They change nothing in the Model.
- The Model holds what the screen needs. It never holds the whole log.
- Logcat code groups its files by feature.
- A widget that can be used again is a UI kit component.

## 2. High-level design

This section shows how the parts work together, one action at a time.

### 2.1 Every action

This subsection shows the path of one user action through the app.

```mermaid
sequenceDiagram
    actor U as User
    participant V as View
    participant R as Runtime
    participant A as AppUpdate
    participant F as Feature update
    participant E as LogcatEffects
    participant N as Engine

    U->>V: click, key, wheel
    V->>R: dispatch(Msg), queued
    Note over R: next step, before drawing
    R->>A: apply(state, Msg)
    A->>F: apply(its part, its Msg)
    F-->>A: new part and outputs
    A-->>R: new state and Cmds
    R->>E: run(Cmd)
    E->>N: post request
    E-->>R: dispatch(reply Msg), if one is due
    N-->>R: events, collected by EngineSource at a later step
    R->>V: draw(state)
```

The diagrams below leave out `Runtime` where it only passes a message on.

**The app counts loads.** The engine numbers its loads from 1. Each request that starts a load receives the next number. The app counts the loads in the same way, as it sends the requests. The app drops the events of an older load. So it ignores the rest of a replaced load, even before the new load sends an event. The app also counts the views of each panel (`AppState::views`). The engine numbers these views from 0 in each load. The app also counts the searches. The engine numbers the searches from 1 in each load.

### 2.2 Loading log files

This subsection shows how files open and how rows load.

```mermaid
sequenceDiagram
    actor U as User
    participant V as Views
    participant A as AppUpdate
    participant F as Files
    participant L as Log
    participant E as LogcatEffects
    participant N as Engine

    U->>V: press Open files
    V->>A: FilesBrowsePressed
    A->>E: ChooseFiles
    E-->>A: FilesChosen(files)
    A->>F: sort by name, hold them for ordering
    U->>V: change the order if necessary, confirm
    V->>A: FilesOpenPressed
    F-->>A: FilesOpenWanted
    A->>L: RowsClear, and clear search and bookmarks
    A->>E: PostRequest(OpenFiles)
    E->>N: OpenFiles
    N-->>A: row counts and progress
    A->>L: RowsCounted
    V->>V: the table draws placeholders
    V->>A: RowsReported(scroll, visible rows)
    L-->>A: RowsWanted(rows, ticket)
    A->>E: PostRequest(FetchRows)
    N-->>A: RowsReady
    A->>L: RowsArrived
    V->>V: the table draws the rows
```

A **placeholder** is the drawn stand-in for a row that has not arrived yet. A **rows list** holds the rows of one list, such as the log. Section 3.4 describes it. A **ticket** is a number that identifies one request for rows.

The table tells the app how many rows fit. So the first fetch starts from the first report of the view. The app owns the file order. It sorts the files by name first, and the user can then arrange them. When the order changes, the app opens the files again.

### 2.3 Scrolling

This subsection shows how the table asks for rows as the user scrolls.

```mermaid
sequenceDiagram
    actor U as User
    participant V as LogView
    participant L as Log
    participant A as AppUpdate
    participant N as Engine

    U->>V: wheel, drag or key
    V->>V: the table moves, draws held rows or placeholders
    V->>L: RowsReported(scroll, visible, selection)
    alt the rows in view are held, or asked for already
        L-->>A: nothing
    else
        L-->>A: RowsWanted(visible, new ticket)
        A->>N: FetchRows, which replaces one that still waits
        N-->>A: RowsReady
        A->>L: RowsArrived
        L-->>A: RowsWanted(a screen above and below)
    end
```

- The UI never reads the disk. The position moves at once. Rows that have not arrived show as placeholders.
- The newest request wins. A fling does not queue the positions that it passed.
- The rows on screen come first. Then come a screen above and a screen below. The list asks again only when the view comes within half a screen of the edge of the rows it holds.
- A view that follows the newest line works the other way. It fetches the tail first. It takes the new count only when those rows arrive. So it never shows placeholders for new rows. Only one such fetch is on its way at a time.

### 2.4 Changing a filter

This subsection shows what happens when the user applies a filter.

```mermaid
sequenceDiagram
    actor U as User
    participant V as FilterPanel
    participant F as Filters
    participant A as AppUpdate
    participant L as Log
    participant N as Engine

    U->>V: edit a filter
    V->>F: FilterChanged (the user's list only)
    U->>V: Apply or Enter
    V->>F: FiltersApplyPressed
    F-->>A: FiltersSubmitted(layer, filters)
    A->>N: SetLayer
    alt refused, such as a bad pattern
        N-->>A: RequestReplied(error)
        A->>F: FiltersRejected, the user's list stays
    else taken
        N-->>A: RequestReplied(ok)
        A->>A: count the new view
        A->>L: RowsReload
        Note over L: Seeking. The old rows go at once
        L-->>A: RowsWanted(the line at the top of the screen)
        A->>N: FetchRows, which waits until that line is there
        N-->>A: RowsReady(anchor row)
        A->>L: RowsArrived
        Note over L: Showing, with the same line at the top
    end
```

A change of color, order, or name changes only how rows are drawn. So does a color filter that is off. In these cases the app makes no request, and Apply does nothing. `FilterChanges::needsReading` tells whether the engine would show other lines. See [Engine filters](../engine-filters/DESIGN.md) for layers and marks.

### 2.5 Bookmarks and search results

This subsection shows how a bookmark or a search result opens a line.

```mermaid
sequenceDiagram
    actor U as User
    participant V as BookmarkPanel
    participant B as Bookmarks
    participant A as AppUpdate
    participant L as Log
    participant N as Engine

    U->>V: right-click a line, Bookmark line
    V->>B: BookmarkAdded(a copy of the row)
    B->>B: judge it by the applied filters
    U->>V: click a bookmark that is not grey
    V->>B: BookmarkPressed(LineId)
    B-->>A: BookmarkOpened(LineId)
    A->>L: RowsReveal(LineId)
    Note over L: Seeking
    L-->>A: RowsWanted(LineId)
    A->>N: FetchRows, which waits if the line is not loaded yet
    N-->>A: RowsReady(anchor row, rows)
    A->>L: RowsArrived
    L->>L: select the row, set jumpTo
```

- A click on a search result works the same way. It starts from `RowsReveal`. Scrolling, or a click on another row, cancels the jump.
- The app decides which bookmarks are grey. There are at most 20 bookmarks (`MOST_BOOKMARKS`). Each bookmark keeps a copy of its row.
- Each row goes through a `FilterEvaluator` when a bookmark is added. It also does so when the engine takes new filters (`BookmarksFiltered`). The `FilterEvaluator` is the code that the engine uses.
- Opening or closing files clears the bookmarks (`BookmarksCleared`). A line is named by its place in the file list.

## 3. Low-level design

This section describes the runtime, the root, the features, and the rows list in detail.

### 3.1 The Elm runtime

This subsection describes the runtime types and their rules.

```mermaid
classDiagram
    class Feature {
        <<concept>>
        State
        Msg
        Out
        apply(State, Msg)$ Step
    }
    class Step {
        state
        out
    }
    class Runtime~Root~ {
        dispatch(Msg)
        step()
        state() State
        dispatcher() Dispatch
    }
    class Dispatch~Msg~ {
        send(Msg)
        child() Dispatch
    }
    class Compose {
        child(part, Msg)$ outputs
    }
    class EffectRunner {
        <<interface>>
        run(Cmd, Dispatch)
    }
    class Source {
        <<interface>>
        poll(Dispatch)
    }
    class Host {
        <<interface>>
        chooseFiles(done)
        setClipboard(text)
    }
    class FileDialogs {
        <<interface>>
        chooseFolder(done)
        chooseSaveFile(name, done)
    }
    Feature ..> Step : returns
    Runtime ..> Feature : applies the root
    Runtime ..> EffectRunner : runs Cmds with
    Runtime o-- Source : polls
    AppUpdate ..|> Feature : the root, Out is Cmd
    AppUpdate ..> Compose : applies children with
    LogcatEffects ..|> EffectRunner
    EngineSource ..|> Source
    StreamSource ..|> Source
    LogcatEffects --> Engine : posts to
    LogcatEffects --> Host
    LogcatEffects --> FileDialogs
    LogcatEffects --> Volumes
    LogcatEffects --> Streamer
```

The headers are in [modules/mvu](../../../modules/mvu/include/iv/mvu/). The main shapes are:

```cpp
template <class State, class Out>
struct Step {
  State state;
  std::vector<Out> out;  // what is asked of whoever applied it
};

// A type with State, Msg, Out and a static apply. The root is a feature too,
// whose Out is a command.
template <class F>
concept Feature = requires(typename F::State i_state,
                           const typename F::Msg& i_msg) {
  { F::apply(std::move(i_state), i_msg) }
      -> std::same_as<Step<typename F::State, typename F::Out>>;
};
```

- `Runtime::dispatch` queues a message and wakes the window. Nothing changes during a draw. `step` polls the sources. Then it applies messages and runs commands. It repeats this until no messages or commands remain.
- Call `dispatch` on the UI thread only. A `Host` or volume that answers on another thread first hands its answer to the UI thread.
- `Dispatch::child<Wrapper>()` gives a child view a dispatcher. Its messages arrive wrapped, such as in `ToLog`.
- `Compose::child` applies a child feature to its part of the state. It returns what the child asks of the parent.

### 3.2 The root

This subsection lists the root files and what each one holds.

| Part | Holds |
|---|---|
| [AppState.h](../../../modules/logcat/app/include/iv/logcat/app/AppState.h) | The state of each feature: explorer, files, filters, log, search, save, bookmarks, copy, and stream. It also holds the load count `run`, the view count of each panel, and the rules of the row marks. |
| [AppMsg.h](../../../modules/logcat/app/include/iv/logcat/app/AppMsg.h) | `AppStarted` (the volumes), one wrapper for each feature (`ToBookmarks`, `ToExplorer`, `ToFiles`, `ToFilters`, `ToLog`, `ToSave`, `ToSearch`, `ToStream`), `EngineEvent`, and `RequestReplied` |
| [Cmd.h](../../../modules/logcat/app/include/iv/logcat/app/Cmd.h) | `PostRequest`, `ChooseFiles`, `ChooseFolder`, `ListFolder`, `DeleteFolder`, `DeleteFiles`, `ChooseSaveFile`, `SaveFiles`, `SetClipboard`, `StartStream`, `StopStream`, `RetryDevices` |
| [AppUpdate.cpp](../../../modules/logcat/app/src/AppUpdate.cpp) | It routes each message to its feature. It routes each output to a command or to another feature. It uses a `std::visit` with one branch for each type. So the build fails if a branch is missing. |
| [LogcatEffects.cpp](../../../modules/logcat/app/src/LogcatEffects.cpp) | It runs the commands. It uses the engine, the `Host`, the `FileDialogs`, the volumes, and the streamer. |
| `EngineSource`, `StreamSource` | They collect the events of the engine and the streamer between frames. |

Adding a feature takes one wrapper in `AppMsg` and one branch in `AppUpdate`.

### 3.3 Features

This subsection lists the features, what each owns, and their phases.

| Feature | Owns | Phases |
|---|---|---|
| files | The paths, their order, and their progress. | closed, loading, loaded, failed. A new order can be arranged beside any of them. |
| rows (shared) | The row count, scroll, selection, held rows, and their marks. | showing, seeking |
| log | A rows list, and the line for the detail panel. | those of rows |
| filters | The user's filters, the quick filters, and the set that the engine has. | editing, applying, rejected |
| search | The pattern, the progress, and a rows list of results. | idle, starting, running, done, stopped |
| copy | The copy that is collected. | idle, collecting, done, incomplete |
| bookmarks | Up to 20 rows, which of them are hidden, and the applied filters. | none: a plain list |
| explorer | The tree, the ticks, and the deletions. See [Explorer](../explorer/DESIGN.md). | listing of each folder |
| save | The volumes, and the save that runs. See [Save](../save/DESIGN.md). | idle, choosing, writing, saved, failed |
| stream | The devices, and the stream that shows. See [ADB streaming](../adb-streaming/DESIGN.md). | none, starting, running, stopped |

**Seeking** is the phase in which a rows list waits for one line to load. **Following** means a view stays at the newest row as rows arrive.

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
        Applying --> Editing : taken
        Applying --> Rejected : refused
        Rejected --> Editing : edit
    }
```

### 3.4 The rows list

This subsection lists the messages of the rows list and what each one does.

The log and the search results each hold a rows list. Its code is in [RowListState.h](../../../modules/logcat/app/include/iv/logcat/app/rows/RowListState.h), [RowListMsg.h](../../../modules/logcat/app/include/iv/logcat/app/rows/RowListMsg.h), and [RowListUpdate.cpp](../../../modules/logcat/app/src/rows/RowListUpdate.cpp).

| Message | What the list does |
|---|---|
| `RowsReported` | It takes the scroll, the visible rows, and the selection. If it seeks, and the user scrolled or selected a row, it returns to the showing phase. Then it asks for what it needs. |
| `RowsCounted` | It takes the new count. While it follows, it keeps the count as `ahead`. It fetches the tail first. |
| `RowsArrived` | It holds the rows and their marks. If it seeks, and the ticket is the one that the seek has, it shows the rows. `SEEK_PURPOSE_KEEP_PLACE` scrolls to the anchor row. `SEEK_PURPOSE_REVEAL` selects it and sets `jumpTo`. It ignores another ticket. |
| `RowsReload` | It handles new filters. If it has rows and does not follow, it drops them. It keeps the count and the scroll. Then it seeks the line at the top. |
| `RowsReveal` | It stops following. Then it seeks the line. |
| `RowsCopyPressed` | It gives `RowsCopy`, which has the selected rows it holds, the spans it must read, and `CopyAs`. |
| `RowsMarked` | The filters changed the marks of the held rows. |
| `RowsFollow` | It follows the newest row, or it stops. |
| `RowsClear` | It goes back to the start. |

- The list keeps each selected row that it held, as the selection grows (`SelectedLines`). It keeps only the first 10,000 selected rows. `RowsCopyPressed` has all the runs of the selection.
- `CopyAs` says what a copy takes of each line: the whole line or one field (`CopyField`), and whether the text is a filter.
- The copy feature makes the text when all rows are there ([CopyText.h](../../../modules/logcat/app/include/iv/logcat/app/copy/CopyText.h)). So rows that the list held and rows that it read give the same text.
- For a copy of file names, `AppUpdate` gives the names of the files that the log shows (`ShownFiles`). A stream is one file.
- At ⌘C, the copy feature reads only the lines that the list never held. It reads them in one `FetchCopy`. A newer `FetchRows` does not replace a `FetchCopy`.
- A copy takes at most 10,000 lines.
- If some lines cannot be read, nothing is copied.
- A new filter or file list clears the selection and the lines kept with it.
- During a load, rows are added only at the end. So positions and selections keep their meaning. A new filter or file list changes that. The app then finds the line again.

## 4. Views

This section lists the views and how they draw the app.

A view receives its feature's state. It also receives what it must read from other features, and a dispatcher for its own messages only. Column widths, a drag, and splitter sizes are view memory (`AppViewMemory`, in [AppView.h](../../../modules/logcat/ui/include/iv/logcat/ui/AppView.h)). They are not part of the Model.

| View | Shows |
|---|---|
| `TopBar` | The four groups of the top bar. |
| `StreamControls`, `StreamPanel` | The device group, and the stream's file in the side panel. |
| `ExplorerPanel`, `FilterPanel`, `BookmarkPanel`, `FilesPanel` | The side panel, in the tabs **File Explorer** and **Filter & Bookmark**. |
| `LogView`, `SearchPanel` | The log and the search results. Both use `RowTable` and the kit's `VirtualTable`. |
| `DetailPanel` | The whole selected line. Each value is a `SelectableText`. Two columns when `SelectableText::width` says that every value fits on one line in a column, else one field on each line. |
| `RowMenu` | The right-click menu. |
| `FilterDialog`, `CacheCheckDialog` | The filter editor, and the cache question when files open. |
| `StatusLine` | The results of load, stream, copy, and save. |

The app redraws only when something happens. It also draws a few extra frames for Dear ImGui to settle. `Window::frame` waits for input or a wake. While a text field has the cursor, the app also draws every 250 ms, so that the cursor blinks. A view that waits for time asks for a frame with `Window::redrawWithin`. For example, the quick filter waits for the typing to stop.

### 4.1 The top bar

This subsection describes the top bar and its sizes.

```
┌─────────────┬──────────────────────────┬─────────────────────────────────────────────────────────────┬──────────────────┐
│ Open files  │ ▯ R5CT4021ABC         ▾  │ [PID ][Aa] [TID ][Aa] [Tag   ][Aa] [Message     ][Aa] V D I W E F S │ [◐ Graphite Dark▾│
│ Save        │ [▷ Start ] [⏸]           │ [ Fuzzy word search of the line, Enter searches    ][Aa][Re]        │                  │
└─────────────┴──────────────────────────┴─────────────────────────────────────────────────────────────┴──────────────────┘
```

- `ui::Toolbar::begin` takes a number of rows. A divider is as high as the rows.
- Each group is as wide as it needs to be. The exception is the filter and search group. It takes the width that is left. Its two rows end together.
- When the window is narrow, the quick-filter boxes become narrower. The tag box narrows first. The smallest widths are 52 px for PID and TID, 96 px for the tag, and 100 px for the message. So the bar fits in about 1,170 px with devices. Without devices, it fits in about 980 px. These numbers are computed from the widths. They are not measured on a window.
- The bar is about 72 px high. It has two controls of 24 px, a gap of 4 px, and 8 px above and below.
- The theme column has `ui::ThemeDropdown` in the first row, 170 px wide. The pick goes into `TopBarMemory::theme`. The main loop keeps it in the settings. See the [themes design](../themes/DESIGN.md).

## 5. The table

This section describes the table that shows the log and the search results.

`VirtualTable` shows the log and the search results. **It holds no rows.** It asks for the rows in view. So its cost does not grow with the log. `table-model` has the arithmetic (`TableScroll`) and the selection (`TableSelect`). The kit has the drawing, the scrollbar, the column drags, the cut text (`TextCut`), and the highlights. A row can have more than one line of text: see [Logcat wrap](../logcat-wrap/DESIGN.md).

```cpp
class TableSource {
 public:
  virtual uint64_t rowCount() const = 0;
  // Empty if the row has not arrived yet: it is drawn as a placeholder.
  virtual std::optional<RowStyle> style(const uint64_t i_row) const = 0;
  virtual TableCell cell(const CellId& i_cell) const = 0;  // row and column
};
```

- **Custom virtual scrolling is necessary.** Dear ImGui scroll positions are `float`. A `float` cannot tell rows apart long before tens of millions of rows. So a position is a 64-bit row, plus the part of the position above the top edge.
- The source answers at once from memory. It never reads the disk or waits for the engine.
- The table takes the position, the selection, and the column widths. It returns what changed, the rows in view, and any request to copy.
- A cell's highlights are byte ranges of its text, in order. If cut text hides a highlight, then the "…" of the cut text is highlighted.
- A click selects a row. The table reports it as `pressed`, also on a row that is already selected, but not with Shift or Ctrl. A shift-click or a drag selects a range.
- A selection (`TableSelection`) is the run being made, from the anchor to the cursor, and the runs kept from before (`kept`). A Ctrl-click (⌘-click on macOS, which Dear ImGui reports as Ctrl) puts the run being made into `kept`, then starts a new run at the row. On a selected row it takes the row out, and the run being made is not selected (`running` is false). Shift, a drag and Shift with an arrow key move the cursor, and keep `kept`. A click or an arrow key without Shift clears `kept`. `TableSelect::ranges` gives all the selected rows, as runs in row order. A drag above or below the rows scrolls them. It scrolls by less than a screen a frame, so that every row passed shows. While it scrolls, the table asks for more frames (`animating`).
- The arrow keys move the selection. With no selection, they scroll instead. ⌘↑ and ⌘↓ go to the ends. ⌘C asks to copy.
- A right-click asks for a menu (`menu`). If the selection does not have the clicked row, the table first selects that row alone. The view draws the menu, with the kit's `ContextMenu`.
- A `ContextMenu` is as wide as its widest item, and 220 at least. An item can have a sub-menu (`MenuItem::items`). The sub-menu opens beside the item while the mouse is on the item. A move of the mouse toward the open sub-menu does not change it. The result gives the item, and `chosenInside` for an item of a sub-menu.
- `jumpTo`, given for one frame, brings a row to the middle if it is out of view. It also stops following. The app handles Go to a line number. It asks the engine which row holds the line.
- **Following:** a view at the last row stays there as rows come. It stays until the user moves it. Where every row fits, a move changes nothing. While it follows a stream, the source counts only up to the newest row whose text arrived. So the bottom of the screen shows no placeholders. A click on a line stops following. A drag also stops following.
- **The scrollbar.** Its range is frozen while the user drags it. Dragging the thumb to the bottom goes to the newest row. A press on the track brings the thumb there. There is no scrollbar when `total <= visible`.

  ```
  thumbHeight = max(MIN_HEIGHT, track * visible / total)
  thumbTop    = (track - thumbHeight) * firstRow / (total - visible)
  dragging:     firstRow = thumbTop / (track - thumbHeight) * (total - visible)
  ```

  On a 1,000-pixel scrollbar with 75 million rows, one pixel is 75,000 rows. So the wheel, the keyboard, go to line, and search results give the fine movement.
- **Wheel and trackpad.** Neither Dear ImGui nor SDL says which device sent an event. So `TableWheel` tells them apart by their values. A mouse wheel gives whole numbers. It scrolls 3 rows a notch. A gesture with a fraction comes from a trackpad. It follows the fingers. This holds for macOS only.
- The table keeps what it needs between frames, such as a drag, in a `TableMemory`. The caller keeps the `TableMemory`.

## 6. UI kit

This section describes the design tokens, the components, the fonts, and the window.

All views use one set of design tokens and components. They are in `iv_ui_kit` ([modules/ui-kit](../../../modules/ui-kit/include/iv/ui/)).

**The rule:** a view takes every color, size, font, and widget from the kit. A view can call Dear ImGui directly for layout, such as to put items on one line. A view gives Dear ImGui no color or size of its own. If a token or component is missing, add it to the kit, not to the view. The build does not enforce this rule. Review checks it.

**Tokens** are `constexpr` data in [Tokens.h](../../../modules/ui-kit/include/iv/ui/Tokens.h). There is no file to load. Views name a purpose. They never name a color of their own.

| Tokens | Holds |
|---|---|
| `ColorToken` | 16 colors, each named by its purpose: table, panel, bar, raised, line, strong, hover, text, dim, faint, selected, focus, accent, on accent, hit, hit text |
| `MarkColor` | 10 theme colors with a meaning, such as a level, in `table-model`. Errors are red, warnings are yellow, and success is green. |
| `UserColor`, `UserLook` | The 40 colors of filters and quick command groups, and a filter's style, in `table-model`. They do not depend on the theme. See [user colors](../user-colors/INTENT.md). |
| sizes | spacing steps, corner radius, the heights of rows, controls, bars, and the status bar, font and icon sizes |

- Each of the ten palettes (`PALETTES`, one per `ThemeId`) gives values to the same names, and its own corner radii. `Theme` returns those values. `Theme::apply` puts them into the style of Dear ImGui. So what Dear ImGui draws on its own matches the rest. A switch only redraws.
- Text and marks have a contrast of at least 4.5 against what they are drawn on, in every theme. `ThemeTest` checks it. `faint` is for disabled things only.
- Sizes are in logical units. The screen scale multiplies them, so no view assumes the scale of a Mac.
- The kit knows nothing of logcat. `logcat/ui` maps log levels and filters to marks.

**Components:**

| Group | Components |
|---|---|
| Layout | toolbar, side panel with section headers, tab bar, splitter, status bar |
| Controls | button (text, icon, or both), toggle button, segmented control, drop-down, color picker with **More colors**, the **Text** box of a look, checkbox, text field with an error state, selectable text, tooltip |
| Composite | list row, tree row, dialog, context menu, progress, empty state |
| Data | `VirtualTable` |

- A component takes values. It returns what happened, such as a click or a changed text. It keeps no app state. So views can turn what happened into messages.
- Each component is a class. It has a static `draw`, or `begin` and `end` around what it holds (dialog, toolbar, status bar, side panel). It receives a spec struct and a `Look`.
- A component is placed at the cursor of Dear ImGui. So views lay components out with `SameLine` and child windows.
- The state that must last between frames of a drag, such as for a splitter or the table, goes in a memory struct. The caller keeps that struct.
- The text field uses Dear ImGui's own text field underneath. So input methods work.
- `SelectableText` is a read-only field of Dear ImGui with word wrap, and no frame, border or cursor. So a drag selects and the copy key copies, as in any field. It counts its lines with the steps of the field itself, and it is as high as those lines. So it never shows a scrollbar. Dear ImGui shows a selection only in the active field. The menu takes the focus when it opens, and that makes the field let go. So at a right-click on a selection, the field stays active until the next click. The field also keeps a copy of the selection, because the click on **Copy** makes the field let go before the menu reports the click.

### 6.1 Fonts and Korean text

This subsection describes the fonts and how they show Korean and Arabic text.

- Inter is the interface font, and JetBrains Mono is the log font. Each comes in two weights. Lucide gives the icons. All are in `assets/fonts`, with their licences. `Fonts::load` adds them to Dear ImGui.
- Two more fonts supply the letters that those lack. They come after the icons:
  - Noto Sans CJK KR, cut down to Hangul, kana, and symbols (1.6 MB). `scripts/subset_hangul_font.py` makes it. Chinese characters, including Hanja, are left out for size. If the file is missing, the app uses the system font: AppleGothic on macOS, or Malgun Gothic on Windows.
  - Noto Sans Arabic (0.14 MB).
- Dear ImGui sizes a font by its line height, not by its em square. These fonts are taller than Inter and JetBrains Mono. So `Fonts` sizes each one so that its em matches. It reads the height from its `head` and `hhea` tables. The system font is sized correctly too.
- When Dear ImGui looks up a character, it checks the icons first. The reason is that Inter and the system font have their own characters at the same codes.
- The app maps a font file into memory (`platform::MappedFile`). The file is in `assets/`, beside the program. The app gives the kit the bytes. The bytes must outlive the window. Mapping is not yet written for Windows.
- Dear ImGui loads glyphs when they are first drawn. So the thousands of Hangul syllables need no list beforehand.
- A Hangul syllable is wider than a Latin letter. So widths are measured, never counted from characters. Text is cut between characters, not between bytes.
- Dear ImGui does no shaping. It does no right-to-left layout. Arabic letters show in their isolated forms, left to right.
- Typing Korean goes through the input method of the system. On macOS, neither SDL nor Dear ImGui shows the syllable while it is composed. So `Window` draws it, underlined, at the text cursor. It covers the text to the right of the cursor until the syllable is finished.

### 6.2 Window and gallery

This subsection describes the window and the gallery app.

- `iv_ui_window` holds the SDL3 window, its renderer, and the Dear ImGui frame. The gallery and the viewer use it. It knows nothing of `Runtime`. Its `frame` takes a function that draws. Its header names SDL and Dear ImGui types. It does not include them.
- SDL3 draws with its 2D renderer. The renderer uses the graphics of the system: Metal on macOS. OpenGL needed more memory. So the app does not use it.
- `apps/ui-gallery` has three pages. The first shows the tokens, fonts, and icons, with Korean sample text. The second shows the table with 75 million made-up rows. The third shows the other components. The gallery can switch between the themes.
- `--screenshot FILE.png` draws in a hidden window and saves the frame. The tests use it.

## 7. Measured results

This section gives the measured memory of the window.

**Memory of the window.** These numbers come from an Apple M4 with a Retina screen. They measure the physical footprint of the debug gallery.

| Window | Memory | Peak |
|---|---|---|
| Starting size, 2560 by 1600 pixels | 133 MB | 160 MB |
| Full screen, 2940 by 1846 pixels | 124 MB | 199 MB |

- At full screen, four screen buffers of 20.7 MB each took 83 MB. The program's own part was about 40 MB.
- The buffers grow with the window, so a large window needs more.
- In small release programs, when idle, SDL's renderer on Metal with the font mapped took 74 MB. OpenGL with the font copied took 126 MB. An empty window took 17 MB.
- Limiting Metal to two drawables did not help. The gallery still held three buffers.
- About 130 MB is accepted as the cost of the window.
