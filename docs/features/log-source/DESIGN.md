# Log source: design

This document describes how the design meets [INTENT.md](INTENT.md). The words log source, local engine, remote engine, helper and temporary file have the meanings that INTENT.md gives.

## 1. Summary

| | As is | To be |
|---|---|---|
| Choice of the engine | One time, when the page starts | At each open, by `EngineSwitch` |
| Link to a remote engine | `window.ivRemote`, JavaScript of the site | A helper of a plugin |
| Files that a plugin downloads | The viewer cannot open them | Temporary files, on desktop and on the web |
| **Save** of such logs | Fixed code of the app | A function of the plugin |

### 1.1 Philosophy

- The platform gives means. The plugin gives the meaning.
- The logcat app sees one engine and a list of files.
- To open is to change the engine.
- A lost remote engine is an event, never a refused request.
- Logs do not pass through Lua. Helpers write files and carry bytes.
- The plugin owns the save and its state. The app shows it.
- One call has one meaning on desktop and on the web.
- On the web, a Worker does the network work alone. The page adds no code for it.

## 2. Lua API

All calls work in a task only.

### 2.1 Temporary files

```lua
local path, reason = tempFiles.create("log01.log")  -- a new, unique place; no file yet
tempFiles.remove(path)
```

- The plugin gives the path to its helper as an argument, or in a message. The helper writes the file.
- On desktop, `path` is a full path. A program writes it as any file.
- On the web, `path` is a path in OPFS, from its root. A Worker writes it with `navigator.storage.getDirectory()`.
- The name that the user sees is the name that the plugin gave. Each file has a folder of its own.
- The helper must close the file before the plugin adds it to a source.
- The name must be good on each system: no folder, no character or name that Windows refuses, and at most 200 bytes. Else the reason is "bad name".
- `remove` removes the folder of the file too. If a program or a Worker holds the file open, the reason is "in use". On macOS, an open file is removed, and its reader continues.
- `saveAs` gives `nil` and "cancelled" if the user closes the dialog, and "busy" if another save is open.

### 2.2 Log sources

```lua
local source, reason = logcat.addSource{
  title  = "AAOS-48213",
  files  = { path1, path2 },       -- local: paths. remote: names on the server
  engine = h,                      -- a helper: the remote engine. Not given: the local one
  onSave = function(saveStatus) end,     -- not given: Save is off for this source
  onClosed = function(reason) end, -- "replaced": the log no longer shows. "lost": the engine is gone
}
source:open()     -- shows the log, and changes the engine
source:remove()   -- closes the log if it shows, and ends the helper of engine
```

- With `engine`, the app owns the input and output of the helper from then on, as with [`registerAdbSource`](../remote-adb/DESIGN.md#2-lua-api). A plugin that also talks to its server, such as for a sign-in, does this before, or with a second helper.
- Without `engine`, each file is a temporary file of the plugin. On desktop, it can also be any full path.
- `source:open()` also shows a page that has the log, if the page shown has not. So the user of a rail page of a plugin sees the log immediately.
- "replaced" comes when another log shows, and when the user closes this one. To change the order of its files, or to leave some out, is not a change of the log.
- After "replaced", the helper continues. So `source:open()` can show the log again.
- After "lost", `source:open()` gives `nil` and "lost". The plugin adds a new source.
- When the plugin reloads or stops, its sources are removed.

### 2.3 Saves

The app calls `onSave` when the user presses **Save**. The function is a task. The plugin decides what to do. `saveStatus` does not save. It only tells the app what to show in the status bar:

```lua
saveStatus:progress(0.4)      -- from 0 to 1, or nothing for "busy"
saveStatus:done("log01.log")  -- "Saved to log01.log"
saveStatus:fail("no access")  -- "Not saved: no access"
saveStatus:cancel()           -- the user gave up: no message
```

A task that ends with no report is `done`. An error in the task is `fail`, and the plugin continues. Only the first `done`, `fail` or `cancel` counts.

- `onSave` waits as each task does, so it does not block the window. The helper does the long work.
- One save runs at a time. **Save** is off while `onSave` runs.
- If the source is removed, or the plugin reloads or stops, the task ends, and the save shows as failed.
- If the user opens another log, the save continues. It belongs to the source, not to the log on screen.

These parts do the work that a helper cannot do:

| Call | Desktop | Web |
|---|---|---|
| `tempFiles.saveAs(paths, name)` | The save dialog, then a copy of the files, joined | The files, joined, as a download |
| `dialog.chooseSaveFile(name)` | The save dialog. Gives the path, and the helper writes the file | `nil` and "no dialog": a browser has none |
| `system.openUrl(url)` | Opens the URL in the browser of the system | Opens the URL in a new tab |

There are two kinds of save, and each has its own call:

- **A temporary file: `tempFiles.saveAs`.** The file has no URL on a server. On the web, the page makes a link to the file in OPFS and clicks it, because a browser has no other way to save a file of a page. This link is internal to `saveAs`.
- **A file on a server: `system.openUrl`.** The app opens the URL as it is, and does nothing more. The browser, or the download tool of the user, gets the file from the server. So a tool with many connections can take the download.

Rules of `system.openUrl`:

- It takes only `https` and `http` URLs. It gives `true`, or `nil` and a reason: "bad url", "blocked", or the message of the system.
- It always opens a new tab, so the viewer stays open also when the server does not send the file as an attachment.
- It is not only for saves. A plugin can open a sign-in page with it.
- The app does not know how the download goes on. `saveStatus:done` then means that the download started.

For a tool with many connections, the server must do this:

- Accept `Range` requests, and send `Content-Length` and `Content-Disposition: attachment`.
- Accept more than one request for the same URL. A link that works one time is not sufficient.
- Permit the URL without a cookie or a header, such as with a signed URL that expires. A tool outside the browser does not have the cookies.

### 2.4 The two uses

```lua
-- Download, then read with the local engine
local path = tempFiles.create("log01.log")
local h <close> = start("download", link, path)  -- of the plugin: spawnProcess or spawnWorker
for line in h:lines() do
  bar:setValue(tonumber(line))                   -- a ui.Progress
end
logcat.addSource{
  title = ticket, files = { path },
  onSave = function(saveStatus)
    local name = tempFiles.saveAs({ path }, ticket .. ".log")
    if name then saveStatus:done(name) else saveStatus:cancel() end
  end,
}:open()

-- Read on the server
local names = askServer("prepare", link)         -- of the plugin
logcat.addSource{
  title = ticket, files = names, engine = start("engine", link),
  onSave = function(saveStatus)
    local ok, reason = system.openUrl(askServer("url", link))
    if ok then saveStatus:done(ticket .. ".log") else saveStatus:fail(reason) end
  end,
}:open()
```

## 3. The bytes of a remote engine

The helper in `engine` carries the messages of [`logcat.fbs`](../../../modules/logcat/wire/schema/logcat.fbs), both ways, and nothing else:

```
[u32 length, little-endian] [a message of that length]
```

- The helper does not read the messages. It passes each one to `iv_logcat_host` through the server of the site.
- A Worker gets and gives the same bytes. One of its messages can hold a part of a message of the engine, or many.
- The end of the helper is the loss of the engine. So a helper that loses its server ends, with the reason on its error output. The last line with text is the reason that the user sees. Each line goes to the log of the plugin.
- A length above 256 MB ends the helper.

### 3.1 The network of a helper on the web

The app does not use the network. A Worker uses these two means of the browser:

| Use | Means | How |
|---|---|---|
| Read on the server | `WebSocket` | One binary message is one message of the engine. The Worker adds the length in front of it for the app, and removes it for the server |
| Download, then read | `fetch` | The Worker reads the body of the response in parts, and writes each part to the temporary file. It sends the progress to Lua |

- **No WebRTC.** A Worker cannot make an `RTCPeerConnection`, so the page would need code of the site. Only the rows in view cross the network, so a WebSocket is sufficient. The ADB connection of `host.js` runs on the page, and keeps WebRTC.
- **Full URLs.** A Worker starts from a blob, so a relative URL does not work. The Worker uses `self.location.origin`, or an address from an option of the plugin.
- **Sign-in.** The cookies of the site go with a request to the same origin. `fetch` can also send a token in a header. A `WebSocket` cannot send its own headers, so a token goes in its URL or in its first message.
- **Another origin.** For `fetch`, the server must permit the site with CORS. A `WebSocket` has no CORS, so the server must check the `Origin` header.
- **A download never holds a whole log in memory.** If it fails, the Worker closes the file, and the plugin calls `tempFiles.remove`.

On desktop, the helper is a program, and it can use any network.

## 4. High-level design

```mermaid
flowchart LR
  Lua["Lua plugin<br/>page, ticket, sign-in"] -- "addSource, open" --> Src["WindowLogSources"]
  Lua -- "create" --> Temp["PluginTempFiles"]
  Lua --> H1["helper: download"]
  H1 -- "writes" --> Temp
  Src -- "SourceOpened" --> App["logcat app"]
  App --> Gate["ScanGate"] --> Switch["EngineSwitch"]
  Switch --> Local["local engine"]
  Switch --> Rpc["RpcBridge"]
  Local -- "reads" --> Temp
  Rpc <-- "bytes" --> H2["helper: engine"]
  H2 <--> Server["server of the site"]
```

### 4.1 Open a source of a remote engine

```mermaid
sequenceDiagram
  participant P as Lua plugin
  participant W as WindowLogSources
  participant S as EngineSwitch
  participant A as Logcat app
  participant L as Local engine
  participant R as Remote engine
  P->>W: addSource with engine
  W->>W: HelperEngine on the helper
  P->>W: source open
  W->>S: setRemote
  W->>A: SourceOpened (title, files, can save)
  A->>S: OpenFiles, files of HOST (load 4 of the app)
  S->>L: CloseSession
  S->>R: SetLayer, for each layer that is kept
  S->>R: OpenFiles (load 1 of this engine)
  R-->>S: LoadProgress, run 1
  S-->>A: LoadProgress, run 4
```

When the user then opens a file or starts a stream, the switch goes back to the local engine in the same way, and the plugin gets `onClosed("replaced")`.

### 4.2 Save

```mermaid
sequenceDiagram
  actor U as User
  participant A as Logcat app
  participant W as WindowLogSources
  participant P as onSave of the plugin
  participant D as Dialogs, copy, browser
  U->>A: Save
  A->>W: SaveSource
  W->>P: a task, with saveStatus
  P->>D: saveAs, chooseSaveFile or openUrl
  D-->>P: the result
  P->>W: progress, done, fail or cancel
  W->>A: SourceSaveChanged
  A-->>U: the status bar shows the state
```

## 5. Low-level design

### 5.1 Classes

```mermaid
classDiagram
  class Engine {
    <<interface>>
    post(Request)
    drain() Events
  }
  class EngineSwitch {
    setRemote(Engine)
    removeRemote(Engine, why)
  }
  class RpcBridge
  class WindowLogSources {
    add(SourceSpec) SourceId
    open(SourceId)
    remove(SourceId)
    poll()
  }
  class LogSources {
    <<interface>>
  }
  class TempFiles {
    <<interface>>
    create(request) FileJob
    remove(file) FileJob
    saveAs(save) FileJob
  }
  Engine <|.. EngineSwitch
  Engine <|.. RpcBridge
  EngineSwitch --> Engine : local and remote
  LogSources <|.. WindowLogSources
  WindowLogSources --> EngineSwitch
  class HelperEngine {
    poll() reason of the loss
  }
  WindowLogSources --> HelperEngine : one for each remote source
  HelperEngine --> RpcBridge
```

| Part | Where |
|---|---|
| `EngineSwitch` | `modules/bridge/switch`. It knows only `logcat/api`. All calls are on the UI thread |
| `LogSources`, `TempFiles`, `SystemAccess` | Ports in `modules/plugin/core`, beside `LogAccess` |
| `tempFiles`, `logcat.addSource`, `dialog`, `system.openUrl` | `modules/plugin/lua` |
| `WindowLogSources` | `apps/window-common`, beside `WindowLogAccess`. `HelperEngine` there puts the bytes of one helper together to messages, and has its `RpcBridge` |
| `WindowSystemAccess` | `apps/window-common`. It checks the URLs, and opens one dialog at a time. `DesktopSystemCalls` and `WebSystemCalls` do the work of each target |
| `FolderStore` | A port in `modules/ports`. `DiskFolderStore` and `OpfsFolderStore` in `modules/platform` implement it |
| `PluginTempFiles` | `apps/window-common`, the same for both targets, on a `FolderStore`. `DesktopTempSave` and `WebTempSave` do the work of `saveAs`, with `FileConcat`, `ConcatToTemp` and `BrowserDownload` |

### 5.2 `EngineSwitch`

Each engine counts its loads from 1, and the app drops the events of earlier loads. Each engine also keeps its own filter layers. So the switch changes `run` in each event, and it gives the kept layers to the engine that it changes to. It does not keep the time and search layers, because an open starts them empty.

```text
post(request):
  if RequestCheck refuses it: return the error
  if it is SetLayer, not of time or search: kept[layer] = request
  if it is OpenFiles or CloseSession: return start(request)
  if no active engine:
    if it is a scan: own events += ScanDone(ticket, error)
    return ok                          # the app knows of the loss
  if it is a scan: scans += ticket
  active.post(request)                 # a refusal of a remote engine: end its scans, return ok

start(request):
  end each scan in scans with an error
  run += 1                             # as the app counts
  target = remote if the files are of HOST, else local
  if target is remote and there is none:
    close the active engine, active = null
    own events += EngineError(run, "not connected"), return ok
  if target is not active:
    if active: active.post(CloseSession), active.loads += 1
    for each layer in kept: target.post(layer)
    active = target
  target.loads += 1                    # as that engine counts
  return target.post(request)

drain():
  drop the events of engines that are not active
  drop the events with event.run < active.loads
  event.run += run - active.loads
```

- **Files of a host with other files** in one open are refused.
- **Scans always end.** A task of a plugin waits for `ScanDone`. A closed or lost engine cannot answer, so the switch does.
- **A loss is not a refusal.** `LogcatEffects` asserts that the engine takes the requests of the app, but `RpcBridge` refuses them after a loss. The switch stands between the two.

### 5.3 The logcat app

The app gets three small changes. None of them names a plugin:

- `SourceOpened{number, title, files, canSave}` opens files with no dialog, in the order that the plugin gave. The app keeps the source that shows, and the status line shows its title. `SourceClosed{number}` closes the log of that open, if it still shows. `WindowLogSources` compares the numbers to know that another log shows.
- `SaveSource` is a command, and `SourceSaveChanged` is its answer. **Save** in the top bar is on for a source with `canSave`. `SaveWriting` gets a progress.
- `VOLUME_ID_TEMP` is a new volume for temporary files. `RoutedFileSystem` sends it to `PluginTempFiles`. The Explorer does not show it.

### 5.4 Temporary files

| | Desktop | Web |
|---|---|---|
| Folders | `DiskFolderStore` | `OpfsFolderStore`, on the thread of the store of `temp-save` |
| Folder of a file | `temp-plugin/<plugin>/<number>/` beside the program, as `temp-live-run` | The same, in OPFS |
| Written by | The helper, as a normal file | The Worker, with a sync access handle |
| Read by | The local engine, through the disk | The local engine, as a capture |
| Removed | By the plugin, or after 3 days at a start | The same |

- `<number>` is the time when the file was made, in milliseconds since 1970. The removal after 3 days compares only this number.
- On the web, `saveAs` gives one file to the browser as it is, with no copy. It joins more files into a file of `temp-save` first. So the plugin must not remove the file immediately after `saveAs`.
- The app refuses a name with a folder in it, and a path that it did not give to this plugin.
- `saveAs` refuses a destination that is also a source, as [Save](../save/INTENT.md) does.

### 5.5 `window.ivRemote`

A plugin replaces it, so there is one way to a remote engine. These parts go away: `BrowserRemote`, `RemoteFilePicker`, `RemoteHostFiles`, `RemoteWiring`, and the root of the host in the Explorer. A page that still sets `window.ivRemote` gets an error in the console.

The example plugin `remote-logs` shows both uses with the example host of the Python SDK, [host.py](../../../sdk/python/examples/host.py). Its Worker takes over the WebSocket code of [remote.ts](../../../apps/web-common/server/src/remote.ts). For the download it gets the URL of a save from the host, and uses `fetch`. The host does not change. Its save link works one time and has no `Range`, so it does not work with a tool that uses many connections.

## 6. Limits and risks

- **Downloads after a wait.** A browser can block a download or a new tab that comes long after the click. This must be tested in each browser.
- **Space in OPFS.** The browser limits it. The Worker gets the error, and the plugin shows it.
- **A lost WebSocket.** The Worker ends, and the source is lost. The plugin can add the source again, and the server opens it from its caches.
- **Large messages.** A helper stream holds at most 16 MB that waits. A copy of many rows can be larger in one message of a Worker. This must be tested.
- **Memory.** A page that reads from a server now also has an idle local engine. This must be measured.

## 7. Tests

| Test | What it shows |
|---|---|
| `EngineSwitch` with two fake engines | Run numbers, kept layers, late events, scans that end, loss |
| `EngineSwitch` with a local engine, and `HostEngine` over `RpcBridge` | The same log gives the same rows, filters and search in both |
| `WindowLogSources` | Messages in parts, the end of the helper, two sources, a reload of the plugin |
| `WindowSystemAccess` | Which URLs it opens, one dialog at a time, a browser with no dialog |
| `PluginTempFiles` with a fake store | Names, paths of another plugin, the removal after 3 days, `saveAs` |
| `DiskFolderStore`, `OpfsFolderStore` | Folders that are made, listed, removed and in use, files of a folder |
| The Worker of the example | Binary messages to and from a WebSocket, a download in parts, a failed download, a lost connection |
| Lua | Each call, `onSave` with each report, an error in `onSave` |
| By hand | Both uses on macOS, Windows and in the browser |
