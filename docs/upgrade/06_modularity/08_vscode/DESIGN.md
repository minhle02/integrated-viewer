# Phase 6, step 8: the VSCode extension — design

**Status:** approved. Parts A to E are built and committed. The package
installs, but nothing was tried in VSCode by hand yet: the checks and the
measures taken in VSCode are in
[docs/features/vscode/CHECKLIST.md](../../features/vscode/CHECKLIST.md). §12
has where the code differs from this design.

Step 8 of [../ARCHITECTURE.md §5](../ARCHITECTURE.md#5-order-of-work): row 12
of its table. It uses what step 7 built: the app in WASM behind `Viewer`, and
the engine program behind `Program`
([07_app_client/DESIGN.md](../07_app_client/DESIGN.md)).

**The goal:** a VSCode extension that opens log files and device streams in
editor tabs. Each tab has its own engine and draws the app's state with
VSCode's look. A sidebar lists the tabs and their files.

Mockup: [ui-mockup/index.html](ui-mockup/index.html), also at
https://claude.ai/artifact/Hj2zHNNYm6myqLTJjZdSgz. The code below is
pseudocode: it fixes names and shapes.

## 1. Summary

### 1.1 Why

| | As-is | To-be |
|---|---|---|
| VSCode | Nothing | An extension, `apps/vscode` |
| Way in | — | An icon in the Activity Bar; a command; **Open in Log Viewer** in the Explorer's menu; **Open With…** on a `.log` |
| Sidebar | — | A tree: one item per viewer tab, its files under it. Buttons when nothing is open |
| A viewer | A window of the desktop app, or a web page | An editor tab: a webview that draws the app's state |
| Engine | One per window or page | One `iv_engine` process per tab, started and closed with it |
| Threads | `--threads`, 4 by default | `ivlogcat.threads`: `auto` gives `max(2, min(6, cores))` |
| Choosing files | The app's own dialog | The system's dialog (`showOpenDialog`) |
| Choosing a device | A combo in the stream controls | VSCode's quick pick |
| Row menu | ImGui popup | VSCode's own context menu for webviews |
| Look | Graphite tokens | The theme's `--vscode-*` variables and codicons |
| Status line | At the bottom of the window | At the bottom of each tab. VSCode's status bar shows only a recording |
| A hidden tab | — | Kept alive (`retainContextWhenHidden`), so its app state stays |
| After a window reload | — | Tabs of files come back with their files. Streams do not |
| `Program` | No thread count | `threads`, passed as `--threads` |

### 1.2 Questions answered

| Question | Answer | Reason |
|---|---|---|
| Our own file explorer in the sidebar? | No. A menu item in VSCode's Explorer, and folders through the system dialog | VSCode already browses files. A second explorer would be worse at it |
| Does the sidebar follow the active tab? | It lists **every** tab and selects the active one | When the user clicks into source code, a view that follows focus goes empty |
| Does the icon open a tab? | No | Clicking an icon to look around must not open editors. The sidebar offers buttons |
| Several VSCode windows? | Nothing to do | Each window has its own extension host, so its own tabs and tree |
| App in the webview, or in the extension host? | In the webview, as step 7 measured | In the host, every scroll would wait for a message both ways, on a thread shared with all extensions |
| Remote (SSH, WSL, containers)? | `extensionKind: ["workspace"]`: the engine runs where the files are | The logs are on the remote machine. Streams use the remote machine's `adb`, so its emulators and devices work; a device plugged into the laptop is not seen there (§11) |

### 1.3 Philosophy

- The sidebar takes you to a tab; the tab does the work.
- One tab: one source, one engine, one webview.
- Use VSCode's own widget wherever one exists.
- Colors, fonts and icons come from the theme.
- The extension relays engine bytes and never decodes them.
- The webview draws the last state; it keeps no state of the app.
- Code that needs no `vscode` module does not import it.
- A tab's engine lives and dies with the tab.
- Nothing opens a tab unless the user asked.
- A hidden tab keeps its state.

## 2. High-level design

### 2.1 Blocks

```mermaid
flowchart LR
    subgraph Window["One VSCode window"]
        subgraph ExtHost["Extension host (Node)"]
            Cmd["Commands<br/>open, stream, focus search"]
            Reg["TabRegistry"]
            Tree["SessionsTree"]
            Tab1["ViewerTab"]
            Prog1["Program"]
        end
        subgraph Wv1["Webview of one tab"]
            Ui["Screens: TS + DOM"]
            View["Viewer: WASM app"]
        end
    end
    Eng1["iv_engine<br/>one per tab"]

    Cmd --> Reg
    Reg --> Tab1
    Reg --> Tree
    Tab1 <-->|"postMessage:<br/>frames, asks, commands"| Ui
    Ui <--> View
    Tab1 --> Prog1
    Prog1 <-->|"stdin, stdout"| Eng1
```

### 2.2 Opening files from the Explorer

```mermaid
sequenceDiagram
    actor U as User
    participant C as Commands
    participant R as TabRegistry
    participant T as ViewerTab
    participant P as Program
    participant W as Webview
    participant V as Viewer

    U->>C: Open in Log Viewer (3 files)
    C->>R: open(FilesSource{paths})
    R->>T: new ViewerTab
    T->>P: start(threads, program)
    T->>W: createWebviewPanel(html)
    W->>V: Viewer.create(wasm, host)
    W->>T: ready
    T->>W: command(OpenPaths{paths})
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
    R->>Tree: refresh
```

Frames that come before `ready` wait in the tab.

### 2.3 Streaming from a device

```mermaid
sequenceDiagram
    actor U as User
    participant C as Commands
    participant T as ViewerTab
    participant W as Webview
    participant V as Viewer
    participant Q as Quick pick

    U->>C: Stream from Device…
    C->>T: new ViewerTab(StreamSource), Program with captureFolder
    W->>V: Viewer.create(streams = true)
    V-->>W: state(Stream: devices)
    W->>T: ask chooseDevice(devices)
    T->>Q: showQuickPick
    U->>Q: Pixel 7
    Q-->>T: serial
    T-->>W: answer(serial)
    W->>V: send(DeviceChoose), send(StreamStart)
    V-->>W: state(Stream: running, file)
    W->>T: summary{streaming, serial, file}
    T->>T: show "Recording Pixel 7" in the status bar
```

The webview asks for a device by itself once, when the stream tab first
lists its devices. After that the **Device** button in the toolbar asks again.

### 2.4 Switching tabs, and the tree

```mermaid
sequenceDiagram
    actor U as User
    participant VS as VSCode
    participant T as ViewerTab
    participant R as TabRegistry
    participant S as SessionsTree

    U->>VS: clicks a viewer tab
    VS->>T: onDidChangeViewState(active)
    T->>R: activated(tab)
    R->>VS: setContext(ivlogcat.viewerFocused, true)
    R->>S: refresh, reveal(tab)
    U->>S: clicks another tab's file
    S->>R: reveal(tab)
    R->>VS: panel.reveal()
```

### 2.5 A command into the tab: Ctrl+F

```mermaid
sequenceDiagram
    actor U as User
    participant VS as VSCode
    participant T as ViewerTab
    participant W as Webview

    U->>VS: Ctrl+F, when ivlogcat.viewerFocused
    VS->>T: ivlogcat.focusSearch
    T->>W: command(FocusSearch)
    W->>W: focus the search field
```

The same path carries **Remove from Viewer**, **Add Files…**, **Copy** and
**Bookmark Line** from the tree and the row menu.

## 3. The screens

What the mockup shows. Each part reads one section of step 7's state.

| Part | Reads | Sends |
|---|---|---|
| Toolbar: Open or the device, levels, quick filter, search, follow, pane toggle | `Files`, `Filters`, `Search`, `Stream`, `Log.following` | `FilesBrowse`, `LevelToggle`, `QuickEdit` then `QuickApply` after 300 ms of no typing, `SearchEdit`, `SearchRegex`, `Search`, `TableToEnd`, the stream intents |
| Log table | `Log.rows`, `Log.emptiness`, `Log.building` | The table intents of `PanelId.Log` |
| Side pane, Filters | `Filters` | `FilterAdd`, `FilterChange`, `FilterRemove`, `FilterMove`, `FilterToggle`, `FiltersToggleAll`, `FiltersApply` |
| Side pane, Bookmarks | `Bookmarks` | `BookmarkPress`, `BookmarkRemove` |
| Search results | `Search.rows`, phase, counts | The table intents of `PanelId.Search` |
| Line | `Log.detail` | — |
| Status line | `Files`, `Stream`, `Log`, `Notices` | — |
| Arrange dialog, over the tab | `Files.arranging`, `ordering` | `FilesMove`, `FilesOpen`, `FilesCancel` |
| Cache check dialog | `Files.check`, after 300 ms as in phase 4 | — |

### 3.1 Tables

- One pool of row elements, as many as fit plus one, moved by
  `top_offset`. A row in view that is not held draws as a placeholder.
- Text: the bytes of a cell are cut at its spans, and each part is decoded
  with `TextDecoder`. A span becomes a `<mark>`. Only `textContent` is set.
- The scrollbar is drawn from `Thumb`. Dragging it sends `ThumbDragged`, and
  releasing it `ThumbReleased`.
- Wheel: `deltaY` over the row height, as `TableScrolled{rows}`.
- Keys: arrows `SelectionStepped`, with Shift to extend; Page Up and Down
  `TablePaged`; Ctrl+Home and Ctrl+End `TableToEnd`.
- Mouse: press `RowPressed`, with Shift to extend; drag `RowDragged`.
- The row height comes from the editor's font: `--vscode-editor-font-family`
  and `--vscode-editor-font-size`, measured once and again on resize.
- `TableResized` is sent from a `ResizeObserver`.

### 3.2 Row menu

VSCode's `webview/context` menu, so the menu looks like every other menu in
VSCode. On `contextmenu`, the webview first sends `RowMenuOpened`. The state
comes back in the same call (step 7, §2.3), and the webview writes `RowMenu`
into the row's `data-vscode-context` before VSCode reads it:

```json
{"webviewSection": "row", "panel": 0, "row": 1204386,
 "canCopy": true, "canBookmark": true, "preventDefaultContextMenuItems": true}
```

The menu's items are commands with `when` clauses on those keys. They come
back to the tab as `CopySelection` and `BookmarkRow`.

### 3.3 Copy

VSCode turns Ctrl+C in a webview into the page's `copy` event. The webview
stops the event and sends `CopySelection`. The app's text comes back through
`ViewerHost.setClipboard`, and the extension writes it with
`vscode.env.clipboard`.

### 3.4 Theme

| App | VSCode variable |
|---|---|
| Table and panes | `editor-background`, `sideBar-background`, `panel-border` |
| Text, dim, faint | `foreground`, `descriptionForeground`, `disabledForeground` |
| Selection | `list-activeSelectionBackground`, or `list-inactiveSelectionBackground` when the table has no focus |
| Highlighted span | `editor-findMatchHighlightBackground` |
| Mark red, orange, yellow, green, blue, violet | `charts-red`, `-orange`, `-yellow`, `-green`, `-blue`, `-purple` |
| Mark olive, teal, pink, brown | `terminal-ansiGreen`, `terminal-ansiCyan`, `terminal-ansiMagenta`, `color-mix()` of `charts-orange` and `foreground` |
| Buttons, fields | `button-*`, `input-*`, `focusBorder` |
| Table font | `editor-font-family`, `editor-font-size` |
| Icons | codicons, shipped in the extension |

The theme changes the variables while the tab is open, and nothing has to be
told. The Webview UI Toolkit is not used: Microsoft has deprecated it.

## 4. The two sides of a tab

### 4.1 Messages over `postMessage`

```ts
// src/core/Protocol.ts: both sides import it.

// From the webview to the extension.
export type FromView =
  | {type: 'ready'}
  | {type: 'frame', kind: FrameKind, bytes: Uint8Array}
  | {type: 'ask', id: number, ask: Ask}
  | {type: 'clipboard', text: string}
  | {type: 'summary', summary: TabSummary}
  | {type: 'remember', paths: string[]};   // for the restore after a reload

export type Ask =
  | {kind: 'chooseFiles'}
  | {kind: 'chooseSaveFile', suggestedName: string}
  | {kind: 'copyFile', source: string, destination: string}
  | {kind: 'chooseDevice', devices: DeviceChoice[]};

// From the extension to the webview.
export type ToView =
  | {type: 'frame', kind: FrameKind, bytes: Uint8Array}
  | {type: 'closed', why: string}
  | {type: 'answer', id: number, value: unknown}
  | {type: 'command', command: TabCommand};

// What the extension may ask of a tab. Plain data: a view.fbs object does not
// survive postMessage. The webview turns each into intents.
export type TabCommand =
  | {kind: 'openPaths', paths: string[], arrange: boolean}
  | {kind: 'removeFile', index: number}
  | {kind: 'arrangeFiles'}
  | {kind: 'focusSearch'}
  | {kind: 'copy', panel: Panel}
  | {kind: 'bookmarkRow', panel: Panel, row: number}
  | {kind: 'streamStop'}
  | {kind: 'saveCapture'};

// What the tree and the status bar show of a tab.
export interface TabSummary {
  files: string[];
  phase: 'closed'|'loading'|'loaded'|'failed';
  lines: number;
  stream?: {serial: string, file: string, running: boolean};
}
```

`Uint8Array` crosses `postMessage` without being turned into JSON.

### 4.2 What the extension holds

```mermaid
classDiagram
    class TabRegistry {
        +open(source) ViewerTab
        +adopt(panel, source) ViewerTab
        +tabs() TabEntry[]
        +active() ViewerTab?
        +reveal(id)
        +onDidChange
    }
    class TabEntry {
        <<core>>
        +id
        +label
        +source
        +summary
        +active
    }
    class ViewerTab {
        +panel
        +command(TabCommand)
        +dispose()
    }
    class TabRelay {
        <<core>>
        +fromView(FromView)
        +fromProgram(kind, bytes)
        +programClosed(why)
        -queued frames until ready
    }
    class TabHost {
        <<interface>>
        +post(ToView)
        +toProgram(kind, bytes)
        +answer(Ask) Promise
        +setClipboard(text)
        +summary(TabSummary)
    }
    class SessionsTree {
        +getChildren(item)
        +getTreeItem(item)
    }
    class TreeModel {
        <<core>>
        +itemsOf(TabEntry[]) Item[]
    }
    class Commands
    class LogFileEditor {
        +resolveCustomEditor(document, panel)
    }
    class ViewerSerializer {
        +deserializeWebviewPanel(panel, state)
    }
    class RecordingItem {
        +update(TabEntry[])
    }
    class Program {
        <<SDK>>
    }

    TabRegistry *-- "n" ViewerTab
    TabRegistry *-- "n" TabEntry
    ViewerTab *-- TabRelay
    ViewerTab ..|> TabHost
    TabRelay ..> TabHost
    ViewerTab *-- Program
    SessionsTree ..> TabRegistry
    SessionsTree ..> TreeModel
    Commands ..> TabRegistry
    LogFileEditor ..> TabRegistry
    ViewerSerializer ..> TabRegistry
    RecordingItem ..> TabRegistry
```

`<<core>>` marks code in `src/core`, which does not import `vscode`, so that
`node --test` runs it.

### 4.3 What the webview holds

```mermaid
classDiagram
    class Main {
        +start()
    }
    class WebviewHost {
        <<ViewerHost>>
        +send(kind, bytes)
        +chooseFiles()
        +chooseSaveFile(name)
        +copyFile(source, destination)
        +setClipboard(text)
    }
    class Screens {
        +render(Section)
        +command(TabCommand)
    }
    class Toolbar
    class RowTable {
        +render(RowsView)
        -pool of row elements
    }
    class FilterPane
    class BookmarkPane
    class DetailPane
    class StatusLine
    class Overlays {
        arrange, cache check
    }
    class CellText {
        <<core>>
        +parts(bytes, spans) Part[]
    }
    class RowSlots {
        <<core>>
        +slots(RowsView, fit) Slot[]
    }
    class Summary {
        <<core>>
        +of(Files, Stream, Log) TabSummary
    }
    class Viewer {
        <<SDK>>
    }

    Main *-- Viewer
    Main *-- WebviewHost
    Main *-- Screens
    Screens *-- Toolbar
    Screens *-- "2" RowTable
    Screens *-- FilterPane
    Screens *-- BookmarkPane
    Screens *-- DetailPane
    Screens *-- StatusLine
    Screens *-- Overlays
    RowTable ..> CellText
    RowTable ..> RowSlots
    Main ..> Summary
```

`RowSlots` only says which held row goes in which element. It does no scroll
or selection arithmetic: those stay in C++.

## 5. Pseudo code

### 5.1 Extension

```ts
// src/extension.ts
export function activate(context: vscode.ExtensionContext) {
  const registry = new TabRegistry(context, output);
  const tree = vscode.window.createTreeView('ivlogcat.sessions',
                                            {treeDataProvider: new SessionsTree(registry)});
  registry.onDidChange(() => tree.reveal(registry.activeEntry(), {select: true}));
  registerCommands(context, registry);
  vscode.window.registerCustomEditorProvider('ivlogcat.logFile',
      new LogFileEditor(registry),
      {webviewOptions: {retainContextWhenHidden: true}});
  vscode.window.registerWebviewPanelSerializer('ivlogcat.viewer',
      new ViewerSerializer(registry));
  new RecordingItem(registry);
}

// src/vscode/Commands.ts
'ivlogcat.openFiles':  paths = showOpenDialog({canSelectMany: true}); if any: registry.open(files(paths))
'ivlogcat.openFolder': folder = showOpenDialog({canSelectFolders: true});
                       paths = folderFiles(await readDirectory(folder))   // core: files only, no dotfiles, by name
                       if none: showInformationMessage('No files in …') else registry.open(files(paths))
'ivlogcat.openInViewer'(uri, uris): paths = expand((uris ?? [uri]).filter(isFileScheme))
                                     registry.open(files(paths))
'ivlogcat.streamDevice': registry.open({kind: 'stream'})
'ivlogcat.addFiles'(item):   more = showOpenDialog(...); tab.command(openPaths(item.files ++ more, arrange: true))
'ivlogcat.removeFile'(item): tab.command({kind: 'removeFile', index: item.index})
'ivlogcat.focusSearch', 'ivlogcat.copy', 'ivlogcat.bookmarkRow': registry.active()?.command(...)

// src/vscode/ViewerTab.ts
class ViewerTab implements TabHost {
  constructor(panel, source, settings) {
    this.program = Program.start({
      program: settings.engine,  // extension's bin/, or IV_ENGINE_PROGRAM
      threads: threadsFor(settings.threads, os.availableParallelism()),
      captureFolder: source.kind === 'stream' ? storage/captures : undefined,
    });
    this.relay = new TabRelay(this, source);
    this.program.onMessage((k, b) => this.relay.fromProgram(k, b));
    this.program.onLog(r => output.log(r, this.label));
    this.program.onClose(why => this.relay.programClosed(why));
    panel.webview.html = viewerHtml(panel.webview, source);
    panel.webview.onDidReceiveMessage(m => this.relay.fromView(m));
    panel.onDidChangeViewState(() => registry.viewState(this, panel.active));
    panel.onDidDispose(() => this.dispose());
  }
  dispose() { this.program.close(); registry.remove(this); }
  answer(ask) {
    chooseFiles:    showOpenDialog → fsPaths
    chooseSaveFile: showSaveDialog({defaultUri: home/suggestedName}) → fsPath
    copyFile:       fs.copyFile, then stat → size
    chooseDevice:   showQuickPick(devices as items, {placeHolder: 'Choose a device'}) → serial
  }
}

// src/core/TabRelay.ts: no vscode.
class TabRelay {
  fromView(m) {
    ready:     this.ready = true; flush queued; post(command(source.firstCommand()))
    frame:     host.toProgram(m.kind, m.bytes)
    ask:       host.answer(m.ask).then(v => host.post({type: 'answer', id: m.id, value: v}))
    clipboard: host.setClipboard(m.text)
    summary:   host.summary(m.summary)
  }
  fromProgram(kind, bytes) { ready ? post frame : queue.push(frame) }
  programClosed(why)       { post({type: 'closed', why}) }  // the tab shows it, and offers Reopen
}

// src/core/Threads.ts
threadsFor(setting, cores) = setting === 'auto' ? max(2, min(6, cores)) : clamp(setting, 1, 256)
```

### 5.2 Webview

```ts
// webview/Main.ts
const vscode = acquireVsCodeApi();
const asks = new Asks(vscode);   // id → resolve, answered by 'answer'
const host: ViewerHost = {
  send: (kind, bytes) => vscode.postMessage({type: 'frame', kind, bytes}),
  chooseFiles: () => asks.ask({kind: 'chooseFiles'}),
  chooseSaveFile: name => asks.ask({kind: 'chooseSaveFile', suggestedName: name}),
  copyFile: (s, d) => asks.ask({kind: 'copyFile', source: s, destination: d}),
  setClipboard: text => vscode.postMessage({type: 'clipboard', text}),
};
const viewer = await Viewer.create(config.wasmUri, host, {streams: config.stream});
const screens = new Screens(document.body, viewer, asks);
viewer.onState(section => {
  screens.render(section);
  const summary = Summary.of(screens.latest);
  if (changed(summary)) vscode.postMessage({type: 'summary', summary});
  if (section is Files) vscode.setState({paths: section.open});  // for the serializer
});
window.addEventListener('message', ({data}: {data: ToView}) => {
  frame:   viewer.received(data.kind, data.bytes)
  closed:  viewer.closed(data.why)
  answer:  asks.resolve(data.id, data.value)
  command: screens.command(data.command)   // openPaths → OpenPaths, focusSearch → focus, ...
});
vscode.postMessage({type: 'ready'});

// webview/RowTable.ts
render(rows: RowsView) {
  for (const slot of RowSlots.slots(rows, this.fit)) {
    const element = this.pool[slot.index];
    element.style.transform = `translateY(${(slot.index - rows.topOffset()) * this.rowHeight}px)`;
    slot.row ? this.fill(element, slot.row) : this.placeholder(element);
  }
  this.thumb.draw(rows.thumb());
}
fill(element, row) {
  for each column: cell.replaceChildren(...CellText.parts(bytes, spans).map(
      p => p.marked ? mark(p.text) : text(p.text)));
  element.className = rowClass(row.mark(), row.wholeRow(), row.dim(), row.faint(), selected);
}
```

### 5.3 `package.json` contributions

```jsonc
{
  "extensionKind": ["workspace"],
  "engines": {"vscode": "^1.90.0"},
  "activationEvents": [],  // VSCode infers them from the contributions
  "contributes": {
    "viewsContainers": {"activitybar": [
      {"id": "ivlogcat", "title": "Log Viewer", "icon": "media/logo.svg"}]},
    "views": {"ivlogcat": [{"id": "ivlogcat.sessions", "name": "Viewers"}]},
    "viewsWelcome": [{"view": "ivlogcat.sessions", "contents":
      "Open log files to view, filter and search them.\n[Open Files…](command:ivlogcat.openFiles)\n[Open Folder…](command:ivlogcat.openFolder)\n[Stream from Device…](command:ivlogcat.streamDevice)"}],
    "customEditors": [{"viewType": "ivlogcat.logFile", "displayName": "Log Viewer",
      "selector": [{"filenamePattern": "*.log"}, {"filenamePattern": "*.logcat"}],
      "priority": "option"}],
    "menus": {
      "explorer/context": [{"command": "ivlogcat.openInViewer", "group": "navigation"}],
      "view/title": [/* openFiles, openFolder, streamDevice */],
      "view/item/context": [/* addFiles, removeFile, arrangeFiles, close, saveCapture */],
      "webview/context": [
        {"command": "ivlogcat.copy", "when": "webviewId == 'ivlogcat.viewer' && webviewSection == 'row' && canCopy"},
        {"command": "ivlogcat.bookmarkRow", "when": "webviewId == 'ivlogcat.viewer' && webviewSection == 'row' && canBookmark"}]
    },
    "keybindings": [
      {"command": "ivlogcat.focusSearch", "key": "ctrl+f", "mac": "cmd+f", "when": "ivlogcat.viewerFocused"}],
    "configuration": {"properties": {
      "ivlogcat.threads": {"type": ["string", "number"], "default": "auto",
        "description": "Threads that read and parse, for each tab. auto: between 2 and 6, by the cores."}}}
  }
}
```

The custom editor uses the same `webviewId`, so both kinds of tab get the same
menu and keys. `ivlogcat.viewerFocused` is set by `TabRegistry`, because
`activeWebviewPanelId` does not cover custom editors.

### 5.4 Webview HTML

```html
<meta http-equiv="Content-Security-Policy" content="
  default-src 'none';
  script-src ${cspSource} 'nonce-${nonce}' 'wasm-unsafe-eval';
  style-src ${cspSource};
  font-src ${cspSource};
  connect-src ${cspSource};">
<link rel="stylesheet" href="${dist}/codicon.css">
<link rel="stylesheet" href="${dist}/viewer.css">
<script nonce="${nonce}">window.config = ${JSON.stringify({wasmUri, stream})};</script>
<script nonce="${nonce}" src="${dist}/webview.js"></script>
```

`localResourceRoots` is the extension's `dist` only. The `.wasm` is fetched
from `asWebviewUri`.

## 6. Engines and memory

- One process per tab. Closing the tab closes its stdin; `Program.close` kills
  it after 10 s.
- `auto` threads: `max(2, min(6, cores))`. Three tabs loading at once share
  the cores. An idle engine's threads wait and cost nothing.
- Each tab also costs a webview with the WASM app in it. Hidden tabs are kept
  (`retainContextWhenHidden`): rebuilding one would need its app state, which
  lives only in that webview.
- What a tab costs, shown and hidden, is measured in part E with Activity
  Monitor. No figure is given before then.

## 7. Files to change

| Where | What |
|---|---|
| `sdk/typescript/src/node/Program.ts` | `threads` in `ProgramOptions`, passed as `--threads` |
| `sdk/typescript/tests/program.test.ts` | A program started with `threads: 2` |
| `apps/vscode/package.json` | §5.3. Dev: `@types/vscode`, `@vscode/vsce`, `esbuild`, `@vscode/codicons`. Runtime: `ivlogcat` as `file:../../sdk/typescript` |
| `apps/vscode/src/extension.ts` | `activate` |
| `apps/vscode/src/core/` | `Protocol`, `TabRelay`, `TabEntry`, `TreeModel`, `Threads`, `FolderFiles`, `Labels` (a tab's title from its files) |
| `apps/vscode/src/vscode/` | `TabRegistry`, `ViewerTab`, `SessionsTree`, `Commands`, `LogFileEditor`, `ViewerSerializer`, `RecordingItem`, `ViewerHtml`, `Output` |
| `apps/vscode/webview/` | `Main`, `Asks`, `Screens`, `Toolbar`, `RowTable`, `FilterPane`, `FilterForm`, `BookmarkPane`, `DetailPane`, `StatusLine`, `Overlays`, `viewer.css` |
| `apps/vscode/webview/core/` | `CellText`, `RowSlots`, `Summary`, `MarkColors` |
| `apps/vscode/media/logo.svg` | The Activity Bar icon, one color |
| `apps/vscode/scripts/build.mjs` | Two esbuild bundles (Node, browser); copies `iv_client.wasm`, codicons |
| `apps/vscode/scripts/package.mjs` | Copies `iv_engine` of `macos-release` into `bin/`, then `vsce package --target darwin-arm64` |
| `apps/vscode/tests/` | §9 |
| `apps/vscode/.vscode/launch.json` | Runs the Extension Development Host, with `IV_ENGINE_PROGRAM` set |
| `docs/upgrade/06_modularity/ARCHITECTURE.md` | Row 12, §5 |

Nothing in C++ changes.

### 7.1 Order

Each part builds and passes on its own, and can be one commit.

| Part | What | How you see it |
|---|---|---|
| A | `Program.threads`; the extension shell: `ViewerTab`, `TabRelay`, the HTML and its CSP, a plain log table, **Open Files…** | Opening a file shows its rows. Scroll time measured in VSCode |
| B | The screens of §3: toolbar, both tables, panes, line, status line, dialogs, row menu, copy, keys, theme | The mockup, working |
| C | Sidebar tree, Explorer menu, **Open Folder…**, custom editor, restore after reload | The way in, and the tree |
| D | Streams: **Stream from Device…**, quick pick, save, status bar item, output channel | A device streams into a tab |
| E | Packaging for `darwin-arm64`; memory and opening time measured | A `.vsix` that installs |

## 8. What is left out

| What | Why |
|---|---|
| Packages for Linux and Windows, tried | `scripts/package.mjs` takes `--target` (`linux-x64`, `linux-arm64`, `win32-x64`) and `--engine`; it was run only for `darwin-arm64`. Linux takes the musl build of step 5; Windows waits on a build machine. ARCHITECTURE.md §6 |
| Filters restored after a reload | Only paths are kept. Filters come in a later sprint, the one that keeps user data |
| Past captures: listing and deleting | Step 7, §11: a command, later |
| Streaming from a laptop's device in a remote window | The engine uses the remote machine's `adb` server. A tunnel of the laptop's `adb` port is a manual setup, and then the remote's own emulators are not seen |
| Column widths, sideways scroll of long messages | The line pane shows the whole line. Later |
| A tab given more files keeping its filters | `OpenPaths` replaces the files. The app keeps its filters, so this may hold already: checked in part C |

## 9. Verification

| What | How |
|---|---|
| `Threads` | `auto` with 1, 4, 16 cores gives 2, 4, 6; a number is clamped |
| `FolderFiles` | A fake listing: folders and dotfiles left out, sorted by name |
| `TabRelay` | A fake `TabHost`: frames wait until `ready` and keep their order; an ask is answered with its id; a closed program reaches the view once |
| `TreeModel`, `Labels` | Tabs of one file, several files and a stream give the items and titles of the mockup |
| `CellText` | ASCII, UTF-8 cut at spans, bytes that are not UTF-8, spans at the ends |
| `RowSlots` | Rows held, rows not held, a view past the held rows |
| `Summary` | Each phase of files and stream |
| Relay end to end | `node --test`: a `TabRelay` joined to a real `Program` and a real `Viewer`, with a fake webview in between that passes messages through `structuredClone`; open a file, read rows |
| No `vscode` in core | A test that reads the imports of `src/core` and `webview/core` |
| Builds | `tsc` for both bundles, `npm test`, and the SDK's tests |

`vscode` itself is not faked: the code that calls it is thin, and the parts
under it are tested.

**By hand, by you, in VSCode** (part by part, with a checklist in
`docs/features/vscode/CHECKLIST.md`):

- Open three files from the Explorer; the tree shows one tab with three files.
- Scroll, select with Shift, copy, right-click and bookmark, Ctrl+F.
- Switch to a source file: the tree still lists the tab. Back again: it is
  selected.
- Hide a tab and show it: same rows, same selection.
- Change the theme to a light one, and a high-contrast one.
- **Developer: Reload Window**: the tab of files comes back.
- Stream from a device; hide the tab; the status bar shows the recording.
- In a Remote-SSH window, stream from the remote machine's emulator.
- Kill `iv_engine` from a terminal: the tab says so and offers Reopen.
- Activity Monitor: memory of one tab, and of three, shown and hidden.

## 10. Measures to take

| What | Where |
|---|---|
| One scroll, from wheel to drawn | Part A, in VSCode (step 7 measured 0.6 ms median under node) |
| From the command to the first rows | Part E: the tab writes it to the output channel; taken by hand, §12.4 |
| Memory: extension host, each webview, each `iv_engine` | Part E, by hand with Activity Monitor; §12.4 |
| `.vsix` size | Part E: 1.39 MB, §12.3 |

## 11. Risks and open points

| What | Note |
|---|---|
| Row menu context written during `contextmenu` | Relies on the state coming back in the same call, and on VSCode reading the attribute after the page's handler. Checked first in part B. If it fails: a menu drawn in the webview with the `menu-*` colors |
| VSCode takes Ctrl+F for its own find in webviews | The keybinding with `ivlogcat.viewerFocused` wins; the webview's find widget is off |
| Windows paths | Step 7, §11: the SDK sends `/`. Not tried until Windows is packaged |
| Several tabs streaming one device | Each engine runs its own `adb logcat`. `adb` allows it. Not tried |
| `retainContextWhenHidden` memory | Measured in part E. If it is too much, a hidden tab could drop its webview and keep its engine, at the cost of the app's state |
| Remote windows | The extension and the engine run remote. Files work, and so do the remote machine's emulators and devices, if the remote VSCode server's environment finds `adb` (`ANDROID_HOME`, `PATH`, or the SDK under the home folder). Not tried |

## 12. As built (parts A to E)

### 12.1 Where the code differs

| What | Designed | Built | Why |
|---|---|---|---|
| Taking a file out of a tab | `TabCommand` `removeFile`, sent as `FilesRemove` | The extension sends `openPaths` with the other files, or `closeFiles` for the last one | `FilesRemove` only acts on the files being put in order |
| `copy` | Always names a panel | May name none: the page copies from the table that has the focus | Ctrl+C has no row to name |
| The device's quick pick | A serial, or nothing | Also **Look again**, which sends `DevicesRetry` and asks again once the devices are known | The desktop app's Retry, in the pick |
| `TabRegistry.adopt` | Always makes a tab | Makes none, and says so in the panel, when there is no `iv_engine` | A restored tab or a custom editor with no program |
| A tab's icon | A codicon | `media/logo.svg` | `@types/vscode` 1.90 takes only a file for a panel's icon |
| An empty filter | The app's `FilterRules::isBlank` | The dialog's Apply is off when it has no level and no pattern, as the desktop dialog's | `view.fbs` does not say it of a filter not yet sent |
| Words of the status line and the search | In the screens | `webview/core/Status.ts`, without the DOM | So that the tests run them |
| Scroll time | Measured once | **Log Viewer: Show Scroll Timings** writes it for the active tab | To measure in VSCode, in part E or at any time |
| Test dependencies | — | `flatbuffers` 25.9.23, as the SDK's, to pack sections in tests | |
| Opening time | Measured once | A tab made with files writes, to the output channel, when its first rows came and when the load ended (`OpenTimes`) | So that it is read at every opening, as the scroll time |
| `package.mjs` | `vsce package --target darwin-arm64` | Also `--no-dependencies` (the bundles hold the SDK), `--allow-missing-repository` and `--no-rewrite-relative-links` (no public repository); copies the repository's `LICENSE` in | vsce asks, or fails, without them |
| The toolbar | One row of groups, which wrapped | Two rows, as the desktop app's top bar: the quick filter and the levels over the search, which end together; a stream's device over Start, Pause and Save | The user found the one row hard to read. Wrapping also changed the bar's height when the quick filter's clear button showed, which resized the table |
| Row menu | VSCode's menu, with `data-vscode-context` written during `contextmenu` (§3.2) | A menu drawn by the page in VSCode's `menu-*` colors (`ContextMenu`, `RowMenuItems`), worded as the desktop's: **Copy N lines** or **Copy first 10,000 lines**, and **Bookmark line**, **Already bookmarked** or **Bookmarks full** | VSCode's menu titles are fixed: it cannot say how many lines a copy takes. The fallback §11 named |
| Columns | Fixed widths | Each edge between titles is dragged, as on desktop, down to 16 px; the message takes the rest. Per table, not kept after a reload | Asked for |
| Line numbers | Plain | Grouped by thousands, 1,234,567 | Asked for |
| The by-hand checklist | `docs/features/vscode/CHECKLIST.md`, part by part | Written in part E, for the package | It was not written with A to D |

### 12.2 Tests

`npm test` in `apps/vscode`: 48 tests, of which three run `iv_engine` of
`macos-release`: a tab that opens files and asks the extension; a tab given
more files that keeps its filters; and a tab that streams a fake device and
saves its log. The webview's DOM and VSCode's API are not run: they are for
the by-hand checks of §9.

### 12.3 Sizes

`dist/` of a release build: `webview.js` 164 KB, `extension.cjs` 32 KB,
`iv_client.wasm` 902 KB, `viewer.css` 14 KB, and the codicons.

The package, `ivlogcat-vscode-darwin-arm64-0.1.0.vsix`, is 1.39 MB (13
files): `iv_engine` 2.49 MB and `iv_client.wasm` 880 KB before compression,
the bundles, the codicons and the logo. The source maps stay out.

### 12.4 The package, tried

- `code --extensions-dir <a scratch folder> --install-extension` installs it;
  `bin/iv_engine` keeps its mode, `rwxr-xr-x`.
- The three tests that run the engine pass with the installed `iv_engine`
  (`IV_ENGINE_PROGRAM` pointing to it).
- `iv_engine` of `macos-release` links only system libraries, but is built
  for macOS 26.0 and later (`minos` of `LC_BUILD_VERSION`): the package does
  not run on an older macOS.
- `vsce-sign`'s install script was not run (npm's `allowScripts`). It only
  signs for the Marketplace, which `vsce package` does not need.
- Opening time and memory need VSCode: the checklist's measures, not yet
  taken.
