# VSCode: design

This design meets the intent in [INTENT.md](INTENT.md). The extension code is in
[apps/vscode](../../../apps/vscode). Its use and its packaging are in
[apps/vscode/README.md](../../../apps/vscode/README.md).

## 1. Summary

This section gives the main idea of the design.

Each tab pairs a remote engine with an app. The page of the tab runs the app
and its client in WebAssembly. TypeScript draws the state that the app sends.

The engine is a native program, `iv_logcat_host`. The extension starts it for the
tab. The extension host, a Node process, relays the bytes between the two.

The extension does what only VSCode can do: dialogs, the quick pick, the
clipboard, and copying a file.

A **tab** is one viewer panel in VSCode. The **page** is the web view of a tab.
A **source** is what a tab opens. It is files, a device stream, or nothing.

### 1.1 Philosophy

This subsection lists the principles that the design follows.

- The sidebar takes the user to a tab. The tab does the work.
- Each tab has one source, one engine, and one page.
- Use a VSCode widget when one exists.
- The colors, fonts and icons come from the theme.
- The extension relays the bytes of the engine. It never decodes them.
- The page draws the last state. The state of the app lives in the WebAssembly
  app. It does not live in TypeScript.
- Code that does not need the `vscode` module does not import it. This lets
  `node --test` run that code.
- An engine exists only while its tab exists.
- A tab opens only when the user asks.
- A hidden tab keeps its state.

### 1.2 Decisions

This subsection lists the main choices and the reason for each one.

| Question | Answer | Reason |
|---|---|---|
| A file explorer of our own in the sidebar? | No. The design adds a menu item to the Explorer of VSCode. Folders open through the system dialog | VSCode already browses files. A second explorer would browse files worse |
| Does the sidebar follow the active tab? | The sidebar lists every tab. It selects the active tab | When the user clicks into source code, a view that follows the focus becomes empty |
| Does the icon open a tab? | No | A click on the icon, to look around, must not open editors. The view offers buttons |
| Several VSCode windows? | No action is needed | Each window has its own extension host. So each window has its own tabs and tree |
| The app in the page, or in the extension host? | In the page | In the extension host, each scroll would wait for a message in both directions. That thread is shared by all extensions |
| A native engine, or a WebAssembly engine in a Node worker? | Native | A WebAssembly engine needs a platform layer over Node. The layer handles files, caches, captures and `adb`. Such an engine also could not map files into memory |
| Remote windows? | `extensionKind: ["workspace"]`. The engine runs where the files are | The logs are on the remote machine. Streams use the `adb` of the remote machine |

On Linux, `iv_logcat_host` links statically against musl. So one binary for each
CPU runs on every distribution. A build on Ubuntu 24.04 needs a newer glibc
than Ubuntu 20.04 has. macOS and Windows build the same way as the other apps.

The page does not need `SharedArrayBuffer`. So the page does not need
cross-origin isolation. The client in the page has no threads.

## 2. High-level design

This section shows the parts of the design and how they work together.

### 2.1 Blocks

This subsection shows the parts and how they connect.

```mermaid
flowchart LR
    subgraph Window["One VSCode window"]
        subgraph ExtHost["Extension host (Node)"]
            Cmd["Commands"]
            Reg["TabRegistry"]
            Tree["SessionsTree"]
            Tab["ViewerTab + TabRelay"]
            Prog["Program (SDK)"]
        end
        subgraph Page["Page of one tab"]
            Screens["Screens: TS + DOM"]
            Viewer["Viewer (SDK):<br/>client + app in WASM"]
        end
    end
    subgraph Engine["iv_logcat_host, one for each tab"]
        Eng["engine"]
        Cap["CaptureService"]
        Plat["platform: files, caches,<br/>captures, adb"]
    end

    Cmd --> Reg
    Reg --> Tab
    Reg --> Tree
    Tab <-->|"postMessage:<br/>frames, asks, commands"| Screens
    Screens <--> Viewer
    Tab --> Prog
    Prog <-->|"wire, over stdin and stdout"| Eng
    Eng --> Plat
    Cap --> Plat
```

The parts, from the bottom up:

| Part | Where | What it does |
|---|---|---|
| `iv_logcat_host` | [apps/logcat-engine](../../../apps/logcat-engine) | The engine program. See the [remote engine](../remote-engine/DESIGN.md) design. With `--streams`, it also holds a `CaptureService` |
| `iv_client.wasm` | [apps/logcat-webview](../../../apps/logcat-webview) | The app and its client, [AppClient.h](../../../modules/logcat/client/include/iv/logcat/client/AppClient.h). It is built to WebAssembly |
| `Program` | [Program.ts](../../../sdk/typescript/src/node/Program.ts) | Starts `iv_logcat_host`. Sends and receives frames. Closes `iv_logcat_host` |
| `Viewer` | [Viewer.ts](../../../sdk/typescript/src/web/Viewer.ts) | Loads `iv_client.wasm`. Sends intents. Gives the state parts |
| The extension | [apps/vscode/src](../../../apps/vscode/src) | Tabs, the tree, commands, dialogs and the status bar |
| The page | [apps/vscode/webview](../../../apps/vscode/webview) | Draws the state. Turns input into intents |

The intents and the state parts are the tables of
[view.fbs](../../../modules/logcat/client/schema/view.fbs). An **intent** is a
request from the page to the app. A **state part** is one part of the state, such as the
files or the log. The type of a state part in `view.fbs` is `Section`.

### 2.2 Opening files from the Explorer

This subsection shows the steps when the user opens files from the Explorer.

```mermaid
sequenceDiagram
    actor U as User
    participant C as Commands
    participant R as TabRegistry
    participant T as ViewerTab
    participant P as Program
    participant W as Page
    participant V as Viewer

    U->>C: Open in Log Viewer (3 files)
    C->>R: open({kind: files, paths})
    R->>T: new ViewerTab(panel, source)
    T->>P: Program.start(program, threads)
    T->>W: html
    W->>V: Viewer.create(wasm, bridge)
    W->>T: ready
    T->>W: command(openPaths)
    W->>V: send(OpenPaths)
    V->>W: host.send(frame)
    W->>T: frame
    T->>P: send(frame)
    P->>T: frame
    T->>W: frame
    W->>V: received(frame)
    V-->>W: state(Files), state(Log)
    W->>T: summary{files, phase, lines}
    T->>R: changed
    R->>C: tree, title and status bar change
```

The relay holds the messages for the page until the page sends `ready`. A
message that comes before `ready` would be lost.

### 2.3 Streaming from a device

This subsection shows the steps when the user streams from a device.

```mermaid
sequenceDiagram
    actor U as User
    participant C as Commands
    participant T as ViewerTab
    participant W as Page
    participant V as Viewer
    participant Q as Quick pick

    U->>C: Stream from Device…
    C->>T: new ViewerTab({kind: stream}), Program with captureFolder
    W->>V: Viewer.create(streams = true)
    V-->>W: state(Stream: devices)
    W->>T: ask chooseDevice(devices)
    T->>Q: showQuickPick
    U->>Q: Pixel 7
    Q-->>T: {serial}
    T-->>W: answer({serial})
    W->>V: send(DeviceChoose), send(StreamStart)
    V-->>W: state(Stream: running, file)
    W->>T: summary{stream: serial, file, running}
    T->>T: "Recording Pixel 7" in the status bar
```

The page asks for a device by itself once. It does so when the stream tab first
knows its devices, or first knows why it cannot know them. After that, the user
can ask again. **Choose Device…** in the tree asks again. So does the device
button in the toolbar. When the user picks **Look again**, the page sends
`DevicesRetry`. Then it asks again when the devices are known.

### 2.4 Switching tabs, and the tree

This subsection shows what happens when the user switches tabs or uses the tree.

```mermaid
sequenceDiagram
    actor U as User
    participant VS as VSCode
    participant T as ViewerTab
    participant R as TabRegistry
    participant S as SessionsTree

    U->>VS: clicks a viewer tab
    VS->>T: onDidChangeViewState(active)
    T->>R: activated(tab, true)
    R->>VS: setContext(ivlogcat.viewerFocused, true)
    R->>S: onDidChange
    S->>VS: refresh, reveal the active tab
    U->>S: clicks the file of another tab
    S->>R: revealTab
    R->>VS: panel.reveal()
```

`TabRegistry` sets `ivlogcat.viewerFocused`, because `activeWebviewPanelId`
does not cover custom editors.

### 2.5 A command into the tab

This subsection shows how a command reaches the tab.

```mermaid
sequenceDiagram
    actor U as User
    participant VS as VSCode
    participant T as ViewerTab
    participant W as Page
    participant V as Viewer

    U->>VS: Ctrl+F, when ivlogcat.viewerFocused
    VS->>T: ivlogcat.focusSearch
    T->>W: command(focusSearch)
    W->>W: focus the search field
    U->>VS: Stop Streaming in the tree
    VS->>T: ivlogcat.stopStream
    T->>W: command(streamStop)
    W->>V: send(StreamStop)
```

The same path carries the other commands of the tree. Some commands turn into
intents. Others act only on the page.

## 3. Low-level design

This section gives the details of the messages, the classes of the extension
and the page, and the engine.

### 3.1 Messages over `postMessage`

This subsection describes the messages between the page and the extension.

Both sides import [Protocol.ts](../../../apps/vscode/src/core/Protocol.ts). A
`Uint8Array` crosses `postMessage` as bytes. It is not converted to JSON.

```ts
// From the page to the extension.
type FromView =
  | {type: 'ready'}
  | {type: 'frame'; kind: FrameKind; bytes: Uint8Array}
  | {type: 'ask'; id: number; ask: Ask}
  | {type: 'clipboard'; text: string}
  | {type: 'summary'; summary: TabSummary}
  | {type: 'timings'; text: string};

type Ask =
  | {kind: 'chooseFiles'}
  | {kind: 'chooseSaveFile'; suggestedName: string}
  | {kind: 'copyFile'; source: string; destination: string}
  | {kind: 'chooseDevice'; devices: DeviceChoice[]};

// From the extension to the page.
type ToView =
  | {type: 'frame'; kind: FrameKind; bytes: Uint8Array}
  | {type: 'closed'; why: string}
  | {type: 'answer'; id: number; value?: unknown; error?: string}
  | {type: 'command'; command: TabCommand};
```

An `Ask` is a request from the page for something that only the extension can
do. A `TabCommand` is plain data. An object of `view.fbs` does not survive
`postMessage`. The page turns each command into intents in
[Commands.ts](../../../apps/vscode/webview/core/Commands.ts):

| Command | From | Intents, or what the page does |
|---|---|---|
| `openPaths{paths, arrange}` | The first command of a tab of files. Also **Add Files…** and **Remove from Viewer** | `OpenPaths` |
| `closeFiles` | **Remove from Viewer** on the last file | `FilesClose` |
| `arrangeFiles` | **Put Files in Order…** | `FilesArrange` |
| `streamStop` | **Stop Streaming** | `StreamStop` |
| `saveCapture` | **Save Capture As…** | `StreamSave` |
| `focusSearch` | Ctrl+F | The page focuses the search field |
| `chooseDevice` | **Choose Device…** | The page asks for a device |
| `timings` | **Show Scroll Timings** | The page sends the scroll times as `timings` |

**Add Files…** sends the files of the tab and the new files. It sets `arrange`.
**Remove from Viewer** sends the other files of the tab. For the last file, it
sends `closeFiles` instead. The `FilesRemove` of the app acts only on the files
that the arrange dialog puts in order. So this design does not use it.

`TabSummary` holds what the tree, the title of the tab and the status bar show.
It holds the files of the tab, the phase, and the line count. It also holds the
serial, file and state of its stream.

### 3.2 What the extension holds

This subsection shows the classes of the extension and what each one does.

```mermaid
classDiagram
    class TabRegistry {
        +open(source) ViewerTab?
        +adopt(panel, source) ViewerTab?
        +tabs() ViewerTab[]
        +active() ViewerTab?
        +byId(id) ViewerTab?
        +answerWith(answerer)
        +onDidChange
    }
    class TabParent {
        <<interface>>
        +programFor(source)
        +answer(tab, ask)
        +changed(tab)
        +activated(tab, active)
        +closed(tab)
        +reopen(tab)
    }
    class ViewerTab {
        +panel
        +source
        +command(TabCommand)
        +reveal()
    }
    class TabRelay {
        <<core>>
        +fromView(FromView)
        +fromProgram(kind, bytes)
        +programClosed(why)
        +command(TabCommand)
        -messages that wait for ready
    }
    class TabHost {
        <<interface>>
        +post(ToView)
        +toProgram(kind, bytes)
        +answer(Ask) Promise
        +setClipboard(text)
        +summary(TabSummary)
        +timings(text)
    }
    class SessionsTree
    class TreeModel {
        <<core>>
        +tabNode(entry) TabNode
        +fileNodes(entry) FileNode[]
    }
    class Commands
    class LogFileEditor {
        +resolveCustomEditor(document, panel)
    }
    class ViewerSerializer {
        +deserializeWebviewPanel(panel, state)
    }
    class RecordingItem
    class Program {
        <<SDK>>
    }

    TabRegistry ..|> TabParent
    TabRegistry *-- "n" ViewerTab
    ViewerTab *-- TabRelay
    ViewerTab ..|> TabHost
    TabRelay ..> TabHost
    ViewerTab *-- Program
    ViewerTab ..> TabParent
    SessionsTree ..> TabRegistry
    SessionsTree ..> TreeModel
    Commands ..> TabRegistry
    LogFileEditor ..> TabRegistry
    ViewerSerializer ..> TabRegistry
    RecordingItem ..> TabRegistry
```

`<<core>>` marks code in [src/core](../../../apps/vscode/src/core). That code
does not import `vscode`.

| Part | File | What it does |
|---|---|---|
| `TabRegistry` | [TabRegistry.ts](../../../apps/vscode/src/vscode/TabRegistry.ts) | Holds the tabs of the window and the active tab. Finds the engine. Gives each source its program settings |
| `ViewerTab` | [ViewerTab.ts](../../../apps/vscode/src/vscode/ViewerTab.ts) | One tab. It has its panel, its `Program` and its relay. It answers the asks of the page |
| `TabRelay` | [TabRelay.ts](../../../apps/vscode/src/core/TabRelay.ts) | Passes messages between the page and the program. Holds the messages that wait for `ready` |
| `SessionsTree`, `TreeModel` | [SessionsTree.ts](../../../apps/vscode/src/vscode/SessionsTree.ts), [TreeModel.ts](../../../apps/vscode/src/core/TreeModel.ts) | The **Viewers** view |
| Commands | [Commands.ts](../../../apps/vscode/src/vscode/Commands.ts) | The commands of the palette, the view, the Explorer, and the keys |
| `chooseDevice`, `RecordingItem` | [Streams.ts](../../../apps/vscode/src/vscode/Streams.ts) | The quick pick of a device. Also **Recording** in the status bar |
| `ViewerSerializer`, `LogFileEditor` | [Restore.ts](../../../apps/vscode/src/vscode/Restore.ts) | Tabs that VSCode creates. This happens after a reload, and from **Open With…** |
| `viewerHtml` | [ViewerHtml.ts](../../../apps/vscode/src/vscode/ViewerHtml.ts) | The HTML of the page and its content security policy |
| `threadsFor` | [Threads.ts](../../../apps/vscode/src/core/Threads.ts) | Gives the threads of an engine, from `ivlogcat.threads` |
| `OpenTimes` | [OpenTimes.ts](../../../apps/vscode/src/core/OpenTimes.ts) | Records when the first rows came, and when the load ended |

A tab has one of three sources:

```ts
type TabSource =
  | {kind: 'files'; paths: string[]}
  | {kind: 'stream'}
  | {kind: 'empty'};
```

### 3.3 The engine of a tab

This subsection gives the settings of the engine for each tab.

`TabRegistry.programFor` gives the settings of `Program.start`:

- `program`: `IV_ENGINE_PROGRAM`, when it is set. This is for development.
  Otherwise, `bin/iv_logcat_host` (or `bin/iv_logcat_host.exe`) of the extension.
- `threads`: `threadsFor(ivlogcat.threads, availableParallelism())`. A number
  gives that number, from 1 to 256. The value `auto`, or any other value, gives
  `max(2, min(6, cores))`.
- `captureFolder`: only for a stream tab. It is the folder `captures` in the
  global storage of the extension. `Program` then starts the engine with
  `--streams --capture-folder <folder>`.

If the engine is not there, `open` and `adopt` make no tab. An error message
gives the path. A panel that VSCode made says "The engine is not there."

When the tab closes, `Program.close` closes the stdin of the engine. It kills
the engine after 10 s if the engine is still there. When the engine stops by
itself, the relay tells the page once. The error message offers **Reopen** and
**Show Log**. **Reopen** disposes of the panel. It opens a new tab on the same
source.

Each engine writes its log records to the output channel **Log Viewer**, with
the title of its tab.

### 3.4 What the page holds

This subsection shows the classes of the page and what each one does.

```mermaid
classDiagram
    class Main {
        +start()
    }
    class ViewBridge {
        <<ViewerHost>>
        +send(kind, bytes)
        +chooseFiles()
        +chooseSaveFile(name)
        +copyFile(source, destination)
        +setClipboard(text)
        +ask(Ask) Promise
        +received(ToView)
    }
    class Screens {
        +state(part)
        +command(TabCommand)
    }
    class Toolbar
    class StreamControls
    class RowTable {
        -pool of row elements
    }
    class SidePane
    class FilterForm
    class FileDialogs {
        arrange, cache check
    }
    class ContextMenu
    class CellText {
        <<core>>
    }
    class RowSlots {
        <<core>>
    }
    class Status {
        <<core>>
    }
    class Summary {
        <<core>>
    }
    class Viewer {
        <<SDK>>
    }

    Main *-- Viewer
    Main *-- ViewBridge
    Main *-- Screens
    ViewBridge ..> Viewer
    Screens *-- Toolbar
    Toolbar *-- StreamControls
    Screens *-- "2" RowTable
    Screens *-- SidePane
    SidePane ..> FilterForm
    Screens *-- FileDialogs
    Screens *-- ContextMenu
    RowTable ..> CellText
    RowTable ..> RowSlots
    Screens ..> Status
    Screens ..> Summary
```

`<<core>>` marks code in [webview/core](../../../apps/vscode/webview/core).
That code does not use the DOM, so `node --test` runs it.

- [Main.ts](../../../apps/vscode/webview/Main.ts) reads the configuration of
  the page. It makes the `Viewer` and the screens. It sends `ready`.
- [ViewBridge.ts](../../../apps/vscode/webview/core/ViewBridge.ts) is the host
  that the `Viewer` is given. It sends frames, asks the extension, and settles
  the answers.
- [Summary.ts](../../../apps/vscode/webview/core/Summary.ts) makes the
  `TabSummary` from the files and stream state parts. The page sends the
  `TabSummary` when it changes.
- The page keeps the paths of a tab of files with `setState`. `ViewerSerializer`
  uses them. A stream tab keeps no paths. So it does not come back.
- [Status.ts](../../../apps/vscode/webview/core/Status.ts) and
  [Words.ts](../../../apps/vscode/webview/core/Words.ts) make the words of the
  status line and of the search.
- `RowSlots` only says which row that the app holds goes in which element. The
  scroll and selection arithmetic stays in C++.

## 4. The screens

This section lists the screen parts of the page. Each part reads one section of
the state and sends intents.

| Part | Reads | Sends |
|---|---|---|
| Toolbar | `Files`, `Filters`, `Search`, `Stream`, `Log.following` | `FilesBrowse`, `LevelToggle`, `QuickEdit` then `QuickApply` after 300 ms with no typing, `SearchEdit`, `SearchRegex`, `Search`, `TableToEnd`, the stream intents |
| Log table | `Log.rows`, `Log.emptiness`, `Log.building` | The table intents of the log panel |
| Side pane, filters | `Filters` | `FilterAdd`, `FilterChange`, `FilterRemove`, `FilterMove`, `FilterToggle`, `FiltersToggleAll`, `FiltersApply` |
| Side pane, bookmarks | `Bookmarks` | `BookmarkPress`, `BookmarkRemove` |
| Search results | `Search.rows`, phase, counts | The table intents of the results panel |
| Line | `Log.detail` | Nothing |
| Status line | `Files`, `Stream`, `Log`, `Notices` | Nothing |
| Arrange dialog | `Files.arranging`, `ordering` | `FilesMove`, `FilesOpen`, `FilesCancel` |
| Cache check dialog | `Files.check`. Shown after 300 ms | Nothing |

The toolbar has two rows, as the top bar of the desktop app does. The quick
filter and the levels sit above the search. The two rows end together. A stream
tab shows its device above **Start**, **Pause**, and **Save**. A single row that
wraps was hard to read. Its height changed when the clear button of the quick
filter showed. That resized the table.

The **Apply** button of the filter dialog is off when the filter has no level
and no pattern. The desktop app works the same way. `view.fbs` does not say
whether a filter that is not yet sent is blank.

### 4.1 Tables

This subsection describes how the row table works.

[RowTable.ts](../../../apps/vscode/webview/RowTable.ts):

- The table has one pool of row elements. The pool has as many elements as fit,
  plus one. `top_offset` moves the pool. A visible row that the app does not
  hold yet draws as a placeholder.
- Text: [CellText.ts](../../../apps/vscode/webview/core/CellText.ts) cuts the
  bytes of a cell at its spans. `TextDecoder` decodes each part. A span becomes
  a `<mark>`. The page sets only `textContent`.
- The scrollbar draws from `Thumb`. A drag sends `ThumbDragged`. A release sends
  `ThumbReleased`.
- Wheel: the table adds up `deltaY`, in rows. It sends the total once for each
  animation frame, as `TableScrolled{rows}`.
- Keys: the arrow keys send `SelectionStepped`. With Shift, they extend the
  selection. Page Up and Page Down send `TablePaged`. Ctrl+Home and Ctrl+End
  send `TableToEnd`.
- Mouse: a press sends `RowPressed`. With Shift, the press extends the
  selection. With Ctrl (⌘ on macOS), `toggle` adds the row or takes it out. A
  drag sends `RowDragged`. A drag past the edge scrolls the table.
- The state gives the selected rows as `Selection.runs`, in row order.
  [Selected.ts](../../../apps/vscode/webview/core/Selected.ts) finds the run of
  a row by a binary search.
- The row height comes from `--vscode-editor-font-family` and
  `--vscode-editor-font-size`. The page measures the row height at the start
  and when the table is resized.
- A `ResizeObserver` sends `TableResized`.
- The user drags the edge between two column titles to change a width. The
  width can go down to 16 px ([ColumnWidths.ts](../../../apps/vscode/webview/core/ColumnWidths.ts)).
  The message column takes the rest. Each table has its own widths. A reload
  does not keep them.
- Line numbers are grouped by thousands.

### 4.2 Row menu

This subsection describes the menu of a row.

The page draws the row menu itself. It uses the `menu-*` colors of VSCode
([ContextMenu.ts](../../../apps/vscode/webview/ContextMenu.ts)). The menu of
VSCode has fixed titles. So it cannot say how many lines a copy takes.

On the `contextmenu` event, the page sends `RowMenuOpened`. The app returns the
state, with its `RowMenu`. [RowMenuItems.ts](../../../apps/vscode/webview/core/RowMenuItems.ts)
makes the items. It uses the words of the desktop app:

- The item is **Copy N lines**. Past the copy limit, it is **Copy first 10,000
  lines**. Both send `CopySelection`.
- **Bookmark line**, **Already bookmarked** or **Bookmarks full (20 of 20)**,
  only when one row is selected. It sends `BookmarkRow`.
- The copies of fields and the filters, each with a sub-menu. Each sends
  `CopySelection` with its `field` and `filter`. The app says what the copy
  gave in `NoticesSection` (`copy_field`, `copy_filter`, `copy_values`).

The sub-menu is a second element of the page, beside its item. The mouse on an
item opens its sub-menu. A move toward the open sub-menu does not change it.
The page uses no timer for this.

### 4.3 Copy

This subsection describes how Ctrl+C copies rows.

In a page, VSCode turns Ctrl+C into the `copy` event of the page. The page stops
the event. It sends `CopySelection` for the table that has the focus. The app
returns the text through `ViewerHost.setClipboard`. The extension writes that
text with `vscode.env.clipboard`.

### 4.4 Theme

This subsection shows how the page uses the theme of VSCode.

[viewer.css](../../../apps/vscode/webview/viewer.css) maps the parts of the
app to the theme variables:

| App | VSCode variable |
|---|---|
| Table and panes | `editor-background`, `sideBar-background`, `panel-border` |
| Text, dim, and faint | `foreground`, `descriptionForeground`, `disabledForeground` |
| Selection | `list-activeSelectionBackground`. When the table has no focus, `list-inactiveSelectionBackground` |
| Highlighted span | `editor-findMatchHighlightBackground` |
| Marks red, orange, yellow, green, blue, violet | `charts-red`, `-orange`, `-yellow`, `-green`, `-blue`, `-purple` |
| Marks olive, teal, pink, brown | Use `terminal-ansiGreen`, `terminal-ansiCyan`, and `terminal-ansiMagenta`. Use `color-mix()` of `charts-orange` and `foreground` |
| Buttons, fields | `button-*`, `input-*`, `inputOption-*`, `focusBorder` |
| Row menu | `menu-*` |
| Table font | `editor-font-family`, `editor-font-size` |
| Icons | The codicons, in the extension |

When the theme changes, the variables change while the tab is open. No message
is needed. The Webview UI Toolkit is not used. The reason is that Microsoft
deprecated it.

### 4.5 The icon of a tab

A tab shows `media/logo.svg`. For the icon of a panel, `@types/vscode` 1.90
takes only a file, not a codicon.

## 5. VSCode contributions

This section lists what the extension adds to VSCode.

The manifest is [package.json](../../../apps/vscode/package.json). This is a
short sketch:

```jsonc
{
  "extensionKind": ["workspace"],
  "engines": {"vscode": "^1.90.0"},
  "activationEvents": ["onWebviewPanel:ivlogcat.viewer"],
  "contributes": {
    "viewsContainers": {"activitybar": [{"id": "ivlogcat", "title": "Log Viewer"}]},
    "views": {"ivlogcat": [{"id": "ivlogcat.sessions", "name": "Viewers"}]},
    "viewsWelcome": [/* Open Files…, Open Folder…, Stream from Device… */],
    "customEditors": [{"viewType": "ivlogcat.logFile",
      "selector": [{"filenamePattern": "*.log"}, {"filenamePattern": "*.logcat"}],
      "priority": "option"}],
    "menus": {
      "explorer/context": [{"command": "ivlogcat.openInViewer"}],
      "view/title": [/* openFiles, openFolder, streamDevice */],
      "view/item/context": [/* by viewItem: tab.files, tab.stream,
        tab.stream.recording, file, file.capture */]
    },
    "keybindings": [{"command": "ivlogcat.focusSearch", "key": "ctrl+f",
      "mac": "cmd+f", "when": "ivlogcat.viewerFocused"}],
    "configuration": {"properties": {"ivlogcat.threads": {"default": "auto"}}}
  }
}
```

- The custom editor and the panels use the same page. So both kinds of tab get
  the same keys and commands.
- **Open in Log Viewer** takes the item that the user clicked, and all selected
  items. It takes only `file` and `vscode-remote` URIs, because the engine opens
  paths beside the extension host. A folder gives its files
  ([FolderFiles.ts](../../../apps/vscode/src/core/FolderFiles.ts)). The rule:
  files only, no names that start with a dot, by name.
- The commands that need a tree item are hidden from the palette.
- The panels set `retainContextWhenHidden` and `enableFindWidget: false`. The key
  binding with `ivlogcat.viewerFocused` takes Ctrl+F before the VSCode find.

### 5.1 The page and its policy

This subsection shows the HTML of the page and its security policy.

`viewerHtml` writes the page:

```html
<meta http-equiv="Content-Security-Policy" content="
  default-src 'none';
  script-src ${cspSource} 'nonce-${nonce}' 'wasm-unsafe-eval';
  style-src ${cspSource}; font-src ${cspSource};
  img-src ${cspSource} data:; connect-src ${cspSource};">
<link rel="stylesheet" href="${dist}/codicons/codicon.css">
<link rel="stylesheet" href="${dist}/viewer.css">
<script type="application/json" id="config">{"wasmUri": …, "stream": …}</script>
<script type="module" nonce="${nonce}" src="${dist}/webview.js"></script>
```

`localResourceRoots` is only the `dist` folder of the extension. The page gets
`iv_client.wasm` from its `asWebviewUri`.

## 6. Engines and memory

This section describes the cost of engines and pages in memory.

- There is one engine process for each tab. Three tabs that load at the same
  time share the cores. The threads of an idle engine wait. They cost nothing.
- Each tab also adds a page with the app in WebAssembly. The extension keeps
  hidden tabs (`retainContextWhenHidden`). To rebuild a page, the extension
  would need the app state. That state lives only in that page.
- A tab of files writes two times to the output channel: when its first rows
  came, and when the load ended. A stream tab and an empty tab are not timed.
- **Log Viewer: Show Scroll Timings** writes the median and the maximum time of
  one scroll. It measures from the wheel to the drawn rows, for the active tab.

## 7. Packaging

This section describes how the package for each platform is made.

[package.mjs](../../../apps/vscode/scripts/package.mjs) packages the extension
for one platform. It builds `dist/`. It puts the `iv_logcat_host` of that platform in
`bin/`. It makes the `.vsix` with `vsce`.

| Target | Engine preset |
|---|---|
| darwin-arm64 | `macos-release` |
| linux-x64, linux-arm64 | `linux-musl-release` |
| win32-x64 | `windows-release` |

- For another machine, use `--engine <path>` to set its `iv_logcat_host`.
- The script runs `vsce` with `--no-dependencies`, because the bundles hold the
  SDK. It also runs `vsce` with `--allow-missing-repository` and
  `--no-rewrite-relative-links`, because the repository is not public. The
  script copies the `LICENSE` of the repository into the package.
- `iv_logcat_host` keeps its mode, `rwxr-xr-x`, in the installed extension.
- The source maps stay out of the package.
- The `iv_logcat_host` of `macos-release` links only system libraries. It is built
  for macOS 26.0 and later, so the package does not run on an older macOS.
- Only the darwin-arm64 package has been made and installed. The other
  targets are not tried.

## 8. Tests

This section describes the tests of the extension.

`npm test` in `apps/vscode` runs the code of `src/core` and `webview/core` with
`node --test`. Three tests run a real `iv_logcat_host`:

- A tab that opens files and asks the extension.
- A tab that gets more files and keeps its filters.
- A tab that streams from a fake device and saves its log.

The tests pack state parts with `flatbuffers`. The SDK does the same. The DOM of
the page and the API of VSCode do not run in the tests.

## 9. Measured results

This section lists the measured figures.

| What | Value |
|---|---|
| One scroll, from the wheel to the drawn rows, under Node | 0.6 ms median |
| `ivlogcat-vscode-darwin-arm64-0.1.0.vsix` | 1.39 MB, 13 files |
| `iv_logcat_host` in the package, before compression | 2.49 MB |
| `iv_client.wasm` in the package, before compression | 880 KB |
| `dist/` of a release build | `webview.js` 164 KB, `extension.cjs` 32 KB, `iv_client.wasm` 902 KB, `viewer.css` 14 KB, and the codicons |

No figure exists yet for the memory of a tab, shown and hidden. No figure
exists yet for the time from a command to the first rows in VSCode.

## 10. Risks

This section lists the risks, and the state of each one.

| What | Note |
|---|---|
| Several tabs that stream from one device | Each engine runs its own `adb logcat`. `adb` permits this. Not tried |
| `retainContextWhenHidden` memory | Not measured. If it is too much, a hidden tab can drop its page and keep its engine. But then it loses its app state |
| Remote windows | The extension and the engine run on the remote machine. Files work. Emulators and devices of the remote machine work if the remote VSCode server finds `adb`. The server can find `adb` through `ANDROID_HOME`, `PATH`, or the SDK under the home folder. A device that is plugged into the local computer is not seen. Not tried |
| Windows paths | The SDK sends `/`. Not tried until a Windows package is made |
