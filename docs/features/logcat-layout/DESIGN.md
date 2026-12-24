# Logcat layout: design

This document describes how the design meets [INTENT.md](INTENT.md). The words side panel, search results, selected line and search have the meanings that INTENT.md gives.

## 1. Summary

This section gives the main idea of the design.

The change is in the view only. `logcat::AppView` draws the selected line in the side panel, under the tab, and draws the search results only while `SearchUpdate::isShown` is true. That function reads the search state that is there now. The feature adds no message, no command and no state. The logcat widget and the device bar do not change.

| As is | To be |
|---|---|
| Under the log, `bottom()` always draws the search results and the selected line side by side, with a splitter between them. | Under the log, `mainArea()` draws the search results, with all the width, only while there is a search. With no search, the log takes all the height. |
| The side panel has the tabs, and the content of the tab takes all its height. | The content of the tab is in a child area. Under it are a stacked splitter and the selected line. |
| The view decides nothing about the search. `SearchPanel` shows **No search yet** while the search is idle. | `SearchUpdate::isShown(state)` says whether there is a search. `AppView` reads it. |
| `AppViewMemory` keeps `detailWidth` and `detailSplitter`. | `AppViewMemory` keeps `detailHeight` and `detailSplitter`, for the stacked splitter in the side panel. |

### 1.1 Philosophy

This subsection lists the principles that the design follows.

- One layout. No setting.
- The state decides what shows. The view draws it.
- Use the state that is there. Add no state for a layout.
- Keep each panel as it is. Change only where it is drawn.
- The log gets the room that nothing else needs.

### 1.2 Decisions

This subsection lists the choices that the design makes, and why.

| Question | Choice | Why |
|---|---|---|
| What is "there is a search"? | `SearchUpdate::isShown(state)`: a search waits to be taken (`sent`), the engine refused the last one (`refusal`), or the phase is not `SearchIdle`. | Enter sets `sent` at once, so the results show in the next frame. A refusal must show its reason. A refusal does not change the phase, so with no search before it, the phase stays idle. **Clear the search** sets `SearchIdle` and clears nothing else, so the results close. |
| Where does that rule live? | In `logcat/app`, beside `StreamUpdate::isShown`. | It is a rule on the state. A test of the app layer checks it without Dear ImGui. |
| Does the × change? | No. `SearchPanel` keeps its **Clear the search** button, which sends `SearchClearPressed`. | The button is there now, and it shows only while the search is not idle. |
| Does the search field keep its text after the ×? | Yes. `SearchClearPressed` does not change `entered`, as now. | Enter can search again. |
| A refused search: which panel says why? | The search results, as now. `SearchPanel` draws the refusal, then **No search yet**. | No new place for an error. |
| The selected line in a narrow side panel | `DetailPanel` does not change. It puts the fields in two columns only when all of them fit. | It does this now. In a side panel of 220 to 480 points, it is mostly one column. |
| The height of the selected line | `detailHeight`, 260 at the start. The splitter keeps it from 120 up to the height of the side panel less 160 for the tab and the splitter. | The tab needs room for its tree, or for its filters and bookmarks. |
| Where are the tab and the selected line? | The tab in a child area `tab`, then `ui::Splitter` with `SPLITTER_KIND_STACKED` and `sizesNext`, then `DetailPanel` in a child area `detail`. | The tab sizes itself from the height that its child area has, as now from the side panel. |
| The splitter of the search results | It keeps `bottomHeight` and `bottomSplitter`, as now. It shows only with the search results. | The user's height comes back with the next search. |
| What happens to the log when the search results open or close? | Its child area gets taller or shorter. `RowTable` keeps its first row, or follows the last row while it follows. | The table does this now when the user drags the splitter. |
| Is the place of the panels saved? | No. `AppViewMemory` lives for the window only, as now. | Not in the intent. |
| The logcat widget | No change. `LogcatWidgetView` does not use `AppView`. | It has no search and no selected line. |
| The VSCode extension and the remote clients | No change. They send the same messages and read the same state. | The change is in `logcat/ui` only. |

## 2. High-level design

This section shows how the data moves between the main parts.

### 2.1 A frame of the logcat view

```mermaid
flowchart TB
  F["AppView::fill"] --> T["TopBar: the search field, Enter, ⌘F"]
  F --> B["body"]
  B --> S["sidePanel"]
  S --> ST["child 'tab': explorerTab or filterTab"]
  S --> SS["stacked splitter: detailHeight"]
  S --> SD["child 'detail': DetailPanel"]
  B --> M["mainArea"]
  M --> Q{"SearchUpdate::isShown<br/>(state.search)"}
  Q -- "no" --> L1["child 'log': all the height"]
  Q -- "yes" --> L2["child 'log': the height less bottomHeight"]
  L2 --> MS["stacked splitter: bottomHeight"]
  MS --> SP["child 'search': SearchPanel, all the width"]
  F --> SL["StatusLine"]
```

### 2.2 A search opens and closes the search results

```mermaid
sequenceDiagram
  actor User
  participant T as TopBar
  participant R as logcat runtime
  participant U as SearchUpdate
  participant V as AppView
  User->>T: Enter in the search field
  T->>R: SearchPressed
  R->>U: apply
  Note over U: sent = pattern
  V->>U: isShown(search): true
  V-->>User: the search results, under the log
  Note over R: SearchReplied, SearchProgressed, SearchEnded:<br/>the phase is not idle, the results stay
  User->>V: × (Clear the search)
  V->>R: SearchClearPressed
  R->>U: apply
  Note over U: phase = SearchIdle, the hits go.<br/>entered stays.
  V->>U: isShown(search): false
  V-->>User: the log, with all the height
```

### 2.3 A search that the engine refuses

```mermaid
sequenceDiagram
  actor User
  participant R as logcat runtime
  participant U as SearchUpdate
  participant V as AppView
  User->>R: SearchPressed, with Re on and "(Failed|camera"
  Note over U: sent = pattern
  R->>U: SearchReplied with a refusal
  Note over U: sent = none, refusal = why.<br/>The phase does not change: here it stays SearchIdle
  V->>U: isShown(search): true, because of refusal
  V-->>User: the search results: "Not searched: ..."
  User->>R: SearchEdited (a new text) or SearchRegexSet
  Note over U: refusal = none
  V->>U: isShown(search): false (true if an earlier search is still shown)
```

## 3. Low-level design

This section shows the classes and the modules.

### 3.1 Modules

No module is added or removed. Two modules change:

- `logcat/app`: `SearchUpdate` gets `isShown`.
- `logcat/ui`: `AppView` and `AppViewMemory` change.

### 3.2 Classes

```mermaid
classDiagram
  class SearchUpdate {
    +apply(state, msg)$ Step
    +isShown(state)$ bool
  }
  class SearchState {
    TextMatch entered
    optional~TextMatch~ sent
    optional~RequestError~ refusal
    SearchPhase phase
  }
  class AppViewMemory {
    RowTableMemory log
    RowTableMemory results
    SplitterMemory sideSplitter
    SplitterMemory bottomSplitter
    SplitterMemory detailSplitter
    SideTab sideTab
    float sideWidth
    float bottomHeight
    float detailHeight
    AppViewOffers offers
  }
  class AppView {
    +fill(state, look, memory, dispatch)$ AppViewResult
  }
  class SearchPanel {
    +draw(input, look, memory, search, bookmarks)$ bool
  }
  class DetailPanel {
    +draw(log, files, look)$
  }
  AppView ..> SearchUpdate : isShown
  AppView ..> SearchPanel
  AppView ..> DetailPanel
  AppView --> AppViewMemory
  SearchUpdate ..> SearchState
```

### 3.3 Changes to the logcat view

- `AppViewMemory::detailWidth` goes. `detailHeight` (260) comes in its place. `detailSplitter` stays, for the new splitter.
- `bottom()` goes. `mainArea()` draws the search panel itself, with all the width.
- The constants `NARROWEST_DETAIL` and `NARROWEST_RESULTS` go. `LOWEST_DETAIL` (120) and `LOWEST_TAB` (160) come.
- `sidePanel()` opens the child area `tab` for the tab. `explorerTab()` and `filterTab()` do not change: they size from the height that is there.
- `SearchPanel`, `DetailPanel`, `TopBar` and `StatusLine` do not change.

## 4. Pseudocode

This section gives the main interfaces as short sketches.

### 4.1 The rule of the search

```cpp
// SearchUpdate.h
// Whether there is a search for the view to show: one that waits to be
// taken, one that the engine refused, or one that runs, is done or stopped.
static bool isShown(const State& i_state);

// SearchUpdate.cpp
bool SearchUpdate::isShown(const State& i_state) {
  return i_state.sent.has_value() || i_state.refusal.has_value() ||
         !std::holds_alternative<SearchIdle>(i_state.phase);
}
```

### 4.2 The side panel

```cpp
void sidePanel(state, look, memory, features) {
  ui::SidePanel::begin({.id = "side", .width = memory.sideWidth}, look);
  tabs(memory);                                    // as now
  const float height = ImGui::GetContentRegionAvail().y;
  const float highest = std::max(LOWEST_DETAIL, height - LOWEST_TAB - SPLITTER);
  const float detail = std::clamp(memory.detailHeight, LOWEST_DETAIL, highest);
  ImGui::BeginChild("tab", {0, std::max(1.0F, height - detail - SPLITTER)});
  memory.sideTab == SIDE_TAB_EXPLORER ? explorerTab(...) : filterTab(...);
  ImGui::EndChild();
  memory.detailHeight = ui::Splitter::draw({.id = "detail-edge",
                                            .kind = ui::SPLITTER_KIND_STACKED,
                                            .size = detail,
                                            .smallest = LOWEST_DETAIL,
                                            .largest = highest,
                                            .sizesNext = true},
                                           look, memory.detailSplitter)
                            .value_or(memory.detailHeight);
  ImGui::BeginChild("detail", {0, 0});
  DetailPanel::draw(state.log, ShownFiles::of(state.stream, state.files), look);
  ImGui::EndChild();
  ui::SidePanel::end();
}
```

### 4.3 The main area

```cpp
bool mainArea(state, look, memory, features) {
  const float height = ImGui::GetContentRegionAvail().y;
  const bool searched = SearchUpdate::isShown(state.search);
  const float highest = std::max(LOWEST_BOTTOM, height - LOWEST_LOG);
  const float lower =
      searched ? std::clamp(memory.bottomHeight, LOWEST_BOTTOM, highest) : 0;
  ImGui::BeginChild("log", {0, std::max(1.0F, searched ? height - lower - SPLITTER : height)});
  bool animating = LogView::draw(...);             // as now
  ImGui::EndChild();
  if (!searched) {
    return animating;
  }
  memory.bottomHeight = ui::Splitter::draw({.id = "bottom-edge", ...})  // as now
                            .value_or(memory.bottomHeight);
  ImGui::BeginChild("search", {0, 0});
  animating = SearchPanel::draw({state.search, state.filters, state.bookmarks},
                                look, memory.results, features.search,
                                features.bookmarks) || animating;
  ImGui::EndChild();
  return animating;
}
```

## 5. Tests

This section lists what the automatic tests check.

- `SearchUpdate::isShown`: false at the start. True after `SearchPressed` with a text, before any reply. True while the search runs, when it is done, and when it stopped with an error. True after a refusal. False after `SearchClearPressed`. False after a refusal and then `SearchEdited` or `SearchRegexSet`.
- The desktop UI tests, driven:
  - With files open and no search, the window has no search results, and the log goes down to the status line.
  - Enter in the search field shows the search results in the next frame. The × closes them, and the search field keeps its text.
  - A regular expression that is not valid shows the search results with the reason.
  - A click on a line shows it in the selected line at the bottom of the side panel. The line stays shown after a change to the other tab.
  - The tests that click the bookmarks, the search results and the fields of the selected line find them at their new places.
- Each app draws its window with `--screenshot`. The pictures of the Logcat page show the new layout.

The by-hand checks for this feature go into [development.md](../../development.md), under the logcat view: a search opens and closes the search results, a refused search, the splitter of the selected line, and a change of tab with a line selected.
