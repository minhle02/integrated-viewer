# Drag and drop: design

This document describes how the design meets [INTENT.md](INTENT.md). The words Log panel, drag, drop, drop sign and order dialog have the meanings that INTENT.md gives.

## 1. Summary

This section gives the main idea of the design.

A drop gives files and folders, as the choosers do. So files go the way of **Open files**, with the message `FilesChosen`. Folders go the way of **Open folder**, with `FoldersDropped`. The app state, the engine and the wire do not change.

| As is | To be |
|---|---|
| `Window` ignores the drop events of SDL. | `DropCollector` joins the events of one drop into one list of paths, with the place of the drop. |
| In the browser, SDL reads each dropped file into memory. | `BrowserFileDrop` takes the drop before SDL sees it. It keeps the `File` object, as the file chooser does, and reads nothing. |
| No part of the view accepts a file. | `AppView` reports the **drop zone**: the rectangle of the Log panel, when the panel accepts a drop. |

### 1.1 Philosophy

This subsection lists the principles that the design follows.

- A drop is a choice of files. It has no path of its own to the engine.
- The view says where a drop is accepted. The platform says what was dropped.
- What the user sees is what counts: no sign, no drop.
- Nothing reads a file before the user presses **Open**.
- The UI thread never waits for the disk.
- One class for all four apps with a window.

### 1.2 Decisions

This subsection lists the choices that the design makes, and why.

| Question | Choice | Why |
|---|---|---|
| Who decides if the panel accepts a drop? | `AppUpdate::canDrop`, a function of the state. | A test checks it without a view. |
| How do the apps learn the drop zone? | `AppViewResult::dropZone`. It is empty when the panel does not accept a drop. | The apps reset the result in each frame. So another page has no drop zone, with no more code. |
| How does a dialog stop a drop? | `LogDrop` has no zone while a modal window of Dear ImGui is open. | All dialogs are modal windows, so no dialog needs to know about drops. |
| How does the web page stop the handler of SDL? | Listeners on `window`, in the capture phase, that stop the event. | SDL listens on the canvas and has no setting to turn this off. `WindowWeb.js` keeps the paste keys from SDL in the same way. |
| Why not use the events of SDL on the web? | SDL gives the path of a copy in memory. | A log can have 10 GB. |
| Who tells a folder from a file on desktop? | `DesktopDrop`, on the pool. | The path can be on a slow network drive. |
| And on the web? | `webkitGetAsEntry().isDirectory`, in the drop event. | The browser gives this only during the event. |
| A path that cannot be read | It is a file. | The load then shows the error, as for any other file. |
| The state changes while the pool looks at the paths | `LogDrop` looks at the zone again before it sends anything. | A load or a stream can start in that time. |
| Who refuses a folder on the web? | `ExplorerUpdate`, when no volume opens folders. | `ExplorerRows::canOpenFolders` already has this rule. The message goes in `ExplorerState::problem`, which the **Files** tab shows. |

### 1.3 Limits

This subsection lists what the design accepts.

- On the web, the sign also shows for a drag of a folder. The browser tells that it is a folder only at the drop.
- On desktop, SDL tells what the user drags only at the drop. So the sign shows for each drag.

## 2. High-level design

This section shows how a drop moves through the app.

### 2.1 Desktop

```mermaid
sequenceDiagram
  actor User
  participant W as Window
  participant D as DesktopDrop
  participant L as LogDrop
  participant V as AppView
  participant A as AppUpdate
  loop each frame
    V-->>L: the drop zone, or none
    L->>W: dragAt
    L-->>User: the drop sign, if there is a zone and a drag
  end
  User->>W: drops
  W->>D: the paths and the place
  D->>L: accepts(place)?
  L-->>D: yes, the place is in the zone
  D->>D: on the pool: file or folder?
  D->>L: DroppedItems, on the UI thread
  L->>A: FilesChosen, if there are files
  A-->>User: the order dialog
  L->>A: FoldersDropped, if there are folders
  A-->>User: a new root in the Files tab
```

### 2.2 Web

```mermaid
sequenceDiagram
  actor User
  participant J as BrowserFileDrop.js
  participant B as BrowserFileDrop
  participant P as PickedFiles
  participant L as LogDrop
  participant A as AppUpdate
  User->>J: drags over the page
  J->>J: stop the event, so SDL does not see it
  J->>B: the place of the drag
  L-->>User: the drop sign, if there is a zone
  User->>J: drops
  J->>B: the place
  B->>L: accepts(place)?
  L-->>J: yes
  J->>J: keep each File object in ivFiles
  J->>B: each file: id, name, size, time. Each folder: name
  B->>P: add
  P-->>B: /picked/id/name
  B->>L: DroppedItems
  L->>A: FilesChosen, if there are files
  A-->>User: the order dialog
  L->>A: FoldersDropped, if there are folders
  A-->>User: the message in the Files tab
```

When `LogDrop` does not accept the place, the page keeps no `File` object.

### 2.3 When there is a drop zone

```mermaid
flowchart LR
  A{Logcat page shows?} -->|yes| B{stream starts or runs?}
  B -->|no| C{files load?}
  C -->|no| D{dialog open?}
  D -->|no| Z[drop zone: the Log panel]
  A -->|no| N[no zone: no sign, a drop does nothing]
  B -->|yes| N
  C -->|yes| N
  D -->|yes| N
```

## 3. Low-level design

This section shows the classes and the modules.

| Module | What it gets |
|---|---|
| `ui-window` | `DropCollector`, private. `Window::onDrop` and `Window::dragAt` |
| `platform` | `BrowserFileDrop`, web only, beside `BrowserFilePicker` |
| `ui-kit` | `DropSign`, the box over a panel. `Dialog::isOpen` |
| `logcat/app` | `AppUpdate::canDrop`. `FoldersDropped` in `ExplorerMsg` |
| `logcat/ui` | `DropPoint`, `DropZone`, `DroppedItems` and `AppViewResult::dropZone` |
| `apps/window-common` | `LogDrop`, for the four apps |
| `apps/desktop-common` | `DesktopDrop`: a `LogDrop` with the drops of the window |
| `apps/logcat-web` | `WebDrop`: a `LogDrop` with the drops of the page. Both web apps use it |

```mermaid
classDiagram
  class DropCollector {
    +begin()
    +move(x, y)
    +add(path)
    +complete() WindowDrop
    +dragAt() optional~WindowPlace~
  }
  class Window {
    +onDrop(dropped)
    +dragAt() optional~WindowPlace~
  }
  class DesktopDrop {
    +DesktopDrop(window, pool, send, showFilesTab)
    +draw(zone, look)
    +sorted(paths)$ DroppedItems
  }
  class WebDrop {
    +WebDrop(files, send, showFilesTab, wake)
    +draw(zone, look)
  }
  class BrowserFileDrop {
    +BrowserFileDrop(files, accepts, done, wake)
    +dragAt() optional~BrowserPlace~
  }
  class LogDrop {
    +LogDrop(dragAt, send, showFilesTab)
    +draw(zone, look)
    +accepts(point) bool
    +dropped(items)
  }
  class DroppedItems {
    vector~FileRef~ files
    vector~path~ folders
  }
  class DropZone {
    float left, top, right, bottom
    +contains(point) bool
  }
  class DropSign {
    +draw(spec, look)$
  }
  class AppViewResult {
    optional~DropZone~ dropZone
  }
  class AppUpdate {
    +canDrop(state)$ bool
  }
  Window *-- DropCollector
  DesktopDrop --> Window
  DesktopDrop *-- LogDrop
  WebDrop *-- LogDrop
  WebDrop *-- BrowserFileDrop
  BrowserFileDrop --> PickedFiles
  LogDrop --> DropZone : of the last frame
  LogDrop ..> DropSign
  LogDrop ..> DroppedItems
  LogDrop ..> FilesChosen : sends it
  LogDrop ..> FoldersDropped : sends it
  AppViewResult --> DropZone
  AppView ..> AppUpdate : canDrop
  AppView ..> AppViewResult
```

`BrowserFileDrop` does not know `LogDrop`, because `platform` does not know about the app. `WebDrop` gives it two functions: one says if a place accepts a drop, and one takes the items.

## 4. Pseudocode

This section gives the main interfaces as short sketches.

### 4.1 The rule and the zone

```cpp
// AppUpdate.cpp
bool AppUpdate::canDrop(state) {
  return !StreamUpdate::isActive(state.stream) &&
         !holds<FilesLoading>(state.files.phase);
}

// AppView.cpp, after the child window of the log
if (AppUpdate::canDrop(i_state)) {
  result.dropZone = the rectangle of that child window;
}
```

### 4.2 The drop in an app

```cpp
// LogDrop.cpp, in apps/window-common. Called at the end of each frame.
void LogDrop::draw(zone, look) {
  m_zone = ui::Dialog::isOpen() ? std::nullopt : zone;
  const auto at = m_dragAt();
  if (m_zone && at) {
    ui::DropSign::draw({.area = *m_zone, .text = "Drop to open logs",
                        .over = m_zone->contains(*at)}, look);
  }
}

bool LogDrop::accepts(point) const { return m_zone && m_zone->contains(point); }

void LogDrop::dropped(items) {
  if (!m_zone) return;
  if (!items.folders.empty()) {
    m_showFilesTab();
    m_send(logcat::ToExplorer{logcat::FoldersDropped{std::move(items.folders)}});
  }
  if (!items.files.empty()) {
    m_send(logcat::ToFiles{logcat::FilesChosen{std::move(items.files)}});
  }
}

// ExplorerUpdate.cpp
void on(const FoldersDropped& i_msg, ExplorerState& o_state, Outs& o_out) {
  if (!ExplorerRows::canOpenFolders(o_state)) {
    o_state.problem = Error{"Folders cannot be opened here. ..."};
    return;
  }
  for (const auto& path : i_msg.paths) on(FolderChosen{path}, o_state, o_out);
}
```

### 4.3 The drop of a window

```cpp
// Window.cpp, handle()
case SDL_EVENT_DROP_BEGIN:    m_drag->begin(); break;
case SDL_EVENT_DROP_POSITION: m_drag->move({i_event.drop.x, i_event.drop.y}); break;
case SDL_EVENT_DROP_FILE:     m_drag->add(path of i_event.drop.data); break;
case SDL_EVENT_DROP_COMPLETE: {
  // SDL sends this too when the drag leaves the window: then there is no path.
  const WindowDrop drop = m_drag->complete();
  if (!drop.paths.empty() && m_dropped) m_dropped(drop);
  break;
}
```

### 4.4 The drop of a page

```js
// BrowserFileDrop.js
const hasFiles = (event) => event.dataTransfer?.types.includes('Files');
const take = (event) => {
  // A drag without files is left to the text fields of the site.
  if (!hasFiles(event) && event.target !== Module.canvas) return;
  event.preventDefault();             // the browser must not open the file
  event.stopImmediatePropagation();   // SDL must not read it
};
window.addEventListener('dragover', (event) => {
  take(event);
  if (hasFiles(event)) moved(placeOf(event));
}, {capture: true});
window.addEventListener('dragleave', (event) => {
  take(event);
  if (event.relatedTarget === null) ended();  // it left the page
}, {capture: true});
window.addEventListener('drop', (event) => {
  take(event);
  ended();
  if (!hasFiles(event) || !accepts(placeOf(event))) return;
  for (const item of event.dataTransfer.items) {
    if (item.kind !== 'file') continue;
    const entry = item.webkitGetAsEntry();
    if (entry?.isDirectory) addFolder(entry.name);
    else addFile(item.getAsFile());   // the File object only, no bytes
  }
  done();
}, {capture: true});
```

## 5. Tests

This section lists what the automatic tests check.

- `AppUpdate::canDrop`: yes with nothing open, with loaded files, after a load that failed and with a stopped stream. No while files load, and while a stream starts or runs.
- `DropCollector`: several files in one drop, with the last place. A drag that leaves gives no path. A second drop does not hold the paths of the first.
- `Window`, hidden, with events that the test pushes: one call for one drop. A drop with no file gives no call. A name in Korean stays whole.
- `AppView`, driven: the zone is the Log panel. It does not include the search results or the side panel.
- `DesktopDrop`, on a hidden window with the events of SDL: files in the zone give `FilesChosen`, also a file that is not there. Folders give `FoldersDropped` and show the **Files** tab. Files alone do not. A drop outside the zone, with no zone or with an open dialog sends nothing. So does a drop when the zone goes before the items arrive.
- `ExplorerUpdate`: each dropped folder becomes a root and is listed. A folder that is a root already is not added. Without a volume that opens folders, the message shows and no root is added.
- `BrowserFileDrop.js`, under node with a fake page: the listener of SDL is not called, no bytes are read, a folder gives only its name, and a place that is not accepted keeps no file. `dragleave` between two elements does not end the drag.

A person checks the real drag on macOS, on Windows and in the browser, because a test cannot make a drag of the system.
