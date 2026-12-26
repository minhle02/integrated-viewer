# Plugins, API 2: design

> The [plugin platform](../plugin-platform/DESIGN.md) replaces the API and the device port of this file. Read this file for the history of tasks, the overlay, streams and assets. Where the two differ, the plugin platform is correct.

This file gives how plugin API 2 works. [INTENT.md](INTENT.md) says what it does. The design of API 1, which stays, is in [plugins/DESIGN.md](../plugins/DESIGN.md). This file uses its names: `LuaPlugin`, `PluginHost`, `ExtensionPanel`, `PluginDevice`, `MirrorPluginDevice`, `PanelOverlay`.

## 1. Summary

A **scheduler** in each plugin runs tasks. A task is a Lua coroutine. A call that waits registers what it waits for, and yields. Once in each frame, the scheduler continues each task whose wait is over. All Lua still runs on the UI thread.

One **overlay** over the picture holds the shapes that the plugins keep, apart for each plugin. The app draws them over the picture: with Dear ImGui on desktop, and on a canvas of its own on the web. Any plugin can watch the input on the picture. One plugin at a time can capture it, and then the device gets none of it.

**Streams** are ADB connections of their own, which the mirror hub reads on the device loop. Their bytes go into a buffer that the loop fills and a task empties. **Assets** come from a port that the platform gives: a folder on desktop, a fetch on the web.

| | As-is (API 1) | To-be (API 2) |
|---|---|---|
| Run steps in order | A callback of `dev.exec` for each step | A task waits at each step: `task.sleep`, `dev.exec` |
| A handler | Runs to its end, and cannot wait | Runs as a task, and can wait |
| Draw | Only in a `Custom` of the panel | Also on the overlay over the picture |
| Input on the picture | Always goes to the device | Any plugin can watch it. One plugin at a time can capture it, or ask for a selection |
| Positions | Fractions of the screen | Display pixels |
| Output of a command | All of it, at the end, within 500 ms | Also as it comes, with no time limit, on a connection of its own |
| Ports of the device | None | `dev.connect("tcp:<port>")` |
| Files of the plugin | Only Lua modules | Declared assets: read, or push to the device |

### 1.1 Philosophy

- All Lua of a plugin runs on the UI thread, inside the frame.
- A call that waits yields. It never blocks the thread.
- Calls that wait look like plain calls. A plugin has no `async` word.
- The scheduler checks waits once in each frame. It needs no lock.
- Bytes cross threads in buffers that a C++ object owns. Lua sees only full values.
- A plugin keeps shapes. The app draws them each frame.
- Lua sees display pixels. Only the app knows the picture's rectangle.
- The mouse goes to the device, or to one capture. Never to both.
- The user can always hide the overlay, and get the mouse back.
- Each limit stops one plugin, never the app.
- The plugin modules still know nothing of scrcpy.

### 1.2 Decisions

| Question | Answer | Why |
|---|---|---|
| How does a task wait? | A Lua coroutine of Lua 5.4. The C function of a call that waits returns `lua_yield` | Lua's coroutines keep their whole stack. So a helper that a task calls can wait too, with no `async` word. Lua has this built in: no runtime to write |
| Can a plugin use `coroutine` itself? | No. The library stays closed | A `coroutine.yield` of the plugin would reach the scheduler as a wait that it does not know |
| Does each handler run as a task? | Yes. A new task starts at once, in the frame of the event | A handler can wait. One that does not wait ends in the same call, as in API 1 |
| Which calls are not tasks? | The load, `draw` of `Custom`, `onInput`, `release_all`, and the callback of `dev.exec` in API 1 | They must give an answer at once, or they run in each frame |
| When does `task.spawn` start its task? | At the next run of the scheduler: in this frame if it did not run yet, if not in the next | The caller goes on first, as with `launch` in Kotlin |
| What happens to an error in a task? | The plugin stops | The same rule as API 1. A plugin that is half broken is hard to understand |
| Lua on a thread of its own? | No | `draw` and the handlers touch the same Lua state as the tasks, and ImGui needs them in the frame. The slow work is on the device loop and in the pools already |
| How does a long task not stop the frame? | The count hook yields the task when the frame budget is used. It continues in the next frame | A coroutine can yield from a count hook. This gives a smooth UI with no thread |
| What ends a loop that does not end? | 5 s of Lua time in a task with no wait of its own | A task that the budget yields still runs. A limit of instructions for each call cannot see it |
| Do tasks end when the mirror stops? | No. Waits for the device end with `"no device"` | A task that watches the device can wait for the next mirror. `dev.ready()` tells |
| How does `dev.exec` get a longer time? | An option `timeout`, at most 10 s. It stays in the ordered queue | The order of shell commands must stay. A command with no end goes to `dev.spawn` |
| Does API 2 keep the callback of `dev.exec`? | No. API 1 plugins keep it | A task that calls `dev.exec` does the same. One way to get an answer is easier to learn, and to write for an AI |
| How does a stream read? | The hub reads each stream on the device loop, into a buffer of at most 1 MB (`MirrorStream`). When it is full, the hub pauses the channel, and it reads again when the buffer has room | ADB then stops the device. No byte is lost, and the memory has a limit |
| Do stream bytes go through `MirrorMsg`? | No. Only the open and the end go through it. The bytes go through the stream's own buffer | A message for each piece of a fast stream costs too much. The update must still check that a mirror runs, and give the serial |
| How does a plugin reach a port? | An ADB stream to `tcp:<port>` or `localabstract:<name>` | It is what `adb forward` does after its socket on the computer. It works on the web, and opens no port on the computer |
| How does Lua get the result of a long C++ job? | A handle (`DeviceStream`, `DeviceJob`, `AssetJob`) that C++ fills, and that the scheduler checks each frame | One way for streams, pushes, assets and, later, computer vision |
| Retained or immediate shapes on the overlay? | Retained: each plugin keeps its shapes until it clears them | On the web the overlay is a canvas in JS, and gets the shapes only when they change. No Lua runs for each frame |
| Where is the overlay on the web? | A third canvas, over the video canvas, with the same holes | ImGui draws under the video canvas. A hole as large as the picture would hide the video |
| Which unit for positions? | Display pixels, with the rotation. Widths and text in UI units | Display pixels are the unit of `input tap`, `uiautomator` and the results of computer vision. Text in UI units stays readable |
| Where does the display size come from? | The display list (`real <w> x <h>`). Width and height swap when the picture's orientation differs. With no size, the video size | The video can be smaller than the display (`max_size`) |
| Which pointer ids do plugin fingers use? | `10 × slot + finger`, where the slot is the plugin's place in the host. On the device, 1000 more (`POINTER_ID_PLUGIN`) | Each plugin has its own fingers. The mouse keeps −2, and the swipe of three fingers 100 to 102 |
| How many layers? | One overlay for all plugins, with no layer objects. The app keeps the shapes of each plugin apart | `clear` takes out only the caller's shapes, and a reload or an error only that plugin's shapes. Layers can come later. To take them away later is not possible |
| Who gets the input on the picture? | The device, or one capture. Any plugin can watch the input that goes to the device | Rules for each layer, such as claims and their order, give results that the user cannot see or guess. With one owner, a note on the picture can say who has the mouse |
| How does a selection take the mouse? | It is a capture that the app draws and ends | One rule for all input. The device never sees half a gesture |
| Where do assets come from? | An `AssetSource` port: a folder, or a fetch on the web | The plugin modules do not open files of the platform. The web fetches only on first use |
| How do the bytes of a push travel? | A `base::ByteSource` gives them in pieces of 64 KB, read by a task of the file worker, to `SyncPush` in the hub | Lua never holds them, and a large file is never all in memory on the desktop |

## 2. High-level design

This section shows the parts and how they work together.

### 2.1 Blocks

```mermaid
flowchart LR
    subgraph Plugin["plugin modules"]
        Host["PluginHost<br/>tick, budget"]
        Lua["LuaPlugin"]
        Sched["TaskScheduler<br/>tasks and waits"]
        Scene["OverlayScene<br/>shapes of each plugin,<br/>the capture"]
        Panel["ExtensionPanel"]
        Painter["OverlayPainter (port)"]
        Assets["AssetSource (port)"]
    end
    subgraph App["apps/integrated-common and the app"]
        PO["PanelOverlay<br/>implements Overlay"]
        Dev["MirrorPluginDevice"]
        Fold["FolderAssetSource /<br/>FetchAssetSource"]
        Paint["ImGuiOverlayPainter /<br/>BrowserOverlayPainter"]
    end
    subgraph Scrcpy["scrcpy feature"]
        View["ScrcpyWidgetView"]
        Update["MirrorUpdate"]
        Service["MirrorService<br/>+ MirrorHub: shell queue, streams, pushes"]
    end

    View -- "frame, pointer, key" --> PO
    PO --> Host
    PO --> Panel
    Host --> Lua --> Sched
    Lua -- "overlay.*" --> Scene
    PO -- "paint" --> Painter
    Painter -. implements .- Paint
    Assets -. implements .- Fold
    Lua -- "assets.*" --> Assets
    Lua -- "dev.*" --> Dev
    Dev -- "MirrorMsg" --> Update
    Update -- "RunShell, RunExec,<br/>OpenStream, RunPush" --> Service
    Service -- "bytes, results" --> Dev
```

### 2.2 A handler that waits

```mermaid
sequenceDiagram
    actor U as User
    participant P as ExtensionPanel
    participant L as LuaPlugin
    participant S as TaskScheduler
    participant D as PluginDevice

    U->>P: press "Hold 3 s"
    P->>L: call(onPressed)
    L->>S: start(onPressed, dev)
    S->>S: lua_resume(new thread)
    Note over S: dev.touch("down", x, y, 1)
    S->>D: touch(DOWN, x/w, y/h, pointer 10·slot+1)
    Note over S: task.sleep(3000): Wait{until now+3000}, lua_yield
    S-->>P: the task waits. The frame goes on
    loop each frame
        P->>S: tick(now): not yet
    end
    U->>U: clicks the picture with the mouse (pointer −2)
    P->>S: tick(now ≥ until)
    S->>S: lua_resume
    S->>D: touch(UP, ...)
    S->>S: the task ends
```

- `LuaPlugin::call` gives the id of the task when it did not end at once. `ExtensionPanel` keeps it for the button, and draws the button lit while `LuaPlugin::runs(id)` is true: for the 3 s of the hold, or while the user selects.
- A press of a lit button is a toggle: `LuaPlugin::cancel(id)` ends the task, as `t:cancel()` does, and its `<close>` variables run. Nothing else runs at that press or at its release. A button whose `onPressed` loops, such as one that selects regions one after the other, is turned on and off this way.
- So a handler that holds something down across a wait releases it in a `<close>` variable: a cancel stops the task at its wait.

The device sees two pointers at once: the plugin's finger and the mouse. Both go through the mirror's control channel.

### 2.3 One frame of the scheduler

`PanelOverlay::draw` runs in each frame, also while the panel is hidden. It calls `PluginHost::tick` once. For each plugin, in turns that start at a different plugin in each frame:

```mermaid
sequenceDiagram
    participant H as PluginHost
    participant L as LuaPlugin
    participant S as TaskScheduler
    participant D as PluginDevice
    participant W as Window

    H->>D: takeExecDone()
    H->>L: finishExec(done): a callback (API 1), or a task that waits for the ticket
    H->>L: tick(now, budget end)
    L->>S: tick
    S->>S: each waiting task: is its wait over?<br/>time, ticket, stream, job, task, capture
    S->>S: each ready task: lua_resume with the results of its wait
    alt the task yields with a wait
        S->>S: keep the wait
    else the hook yields it (budget used)
        S->>S: ready again in the next frame
    else it ends
        S->>S: keep its results for t:await()
    else an error
        S->>L: the plugin stops
    end
    H->>W: redrawWithin(the nearest time of a sleep), or the next frame if a task is ready
```

- A wait for a stream, a job or a capture asks the handle each frame. A stream that gets bytes, or a job that ends, asks the window for a frame, as the reader of the terminal does. So the scheduler runs soon after.
- The work of a tick with no ready task is a check of each wait: 64 tasks at most for each plugin.

### 2.4 Input over the picture

`MirrorParts::input` asks the overlay before it sends a `Pointer` or a `Wheel`.

```mermaid
sequenceDiagram
    actor U as User
    participant M as MirrorParts::input
    participant O as PanelOverlay
    participant C as The capture (one plugin)
    participant W as Watchers (each plugin)
    participant A as MirrorUpdate

    U->>M: press on the picture
    M->>O: pointer(PRESS, at, picture)
    O->>O: to display pixels
    alt a capture is on
        O->>C: put the event in its queue
        O-->>M: taken
        M->>M: sends nothing
    else no capture
        O->>W: onInput{kind = "press", x, y}, a plain call for each
        O-->>M: not taken
        M->>A: Pointer(DOWN, ...)
    end
    U->>M: move, release
    M->>O: pointer(MOVE or RELEASE)
    O-->>M: the answer that the press got
```

- The answer for a gesture is fixed at its press. A capture that starts while the button is down takes the next press. A capture that ends during a gesture drops the rest of the gesture: the device never got its press.
- Watchers see only the input that goes to the device. `onInput` is a plain call, not a task, and its return value is ignored. It can call `dev` and `task.spawn`.
- A move with no button is `"hover"`, at most once a frame. It goes to the capture when there is one, if not to the watchers.
- A wheel step goes to the capture when there is one. If not, it goes to the device and the watchers.
- When the overlay is hidden, there is no capture, `pointer` returns "not taken", and no Lua runs.

### 2.5 A capture and a selection

```mermaid
sequenceDiagram
    actor U as User
    participant T as Task
    participant O as PanelOverlay
    participant V as ScrcpyWidgetView

    T->>O: overlay.capture()
    O-->>T: a Capture, or nil and "busy"
    O->>V: statusNote: "(the plugin) has the mouse. Esc gives it back."
    T->>O: cap:next(): Wait{capture event}, yield
    U->>O: press
    O->>T: {kind = "press", x, y}
    T->>O: cap:release()
    O->>O: input goes to the device again
```

- One capture at a time, for all plugins. A second `overlay.capture()`, `selectRegion` or `selectPoint` gives `nil, "busy"`.
- These end a capture: `cap:release()`, its `<close>`, Lua's collection of it, the end of the task that made it, Esc, the overlay button, a reload, and a stop of its plugin. Then `cap:next()` gives `nil, "cancelled"`. The end of the mirror ends it with `nil, "no device"`.
- The queue of a capture holds at most 256 events. The moves of one frame join into one. When the queue is full, the oldest moves go. A press, a release and a wheel step never go.
- Esc during a capture does not go to the device.
- `overlay.selectRegion()` is a capture that the app runs. The app draws the rectangle of the drag over the shapes of all plugins, and the note at the bottom of the picture says "Select a region for (the plugin). Esc cancels." At the release, the capture ends and the call gives `{ x, y, w, h }`. A drag shorter than 4 UI units is a click: `selectRegion` waits for a new drag. `selectPoint` takes the release point.

### 2.6 A stream

```mermaid
sequenceDiagram
    participant T as Task
    participant D as MirrorPluginDevice
    participant A as MirrorUpdate
    participant S as MirrorService
    participant R as MirrorHubUpdate (device loop)
    participant B as MirrorStream (buffer)

    T->>D: dev.spawn("getevent -lt")
    D->>B: new, OPENING
    D->>A: PluginOpenStream{stream, target}
    alt a mirror runs
        A->>S: OpenStream{serial, stream, target}
        S->>R: post(HubOpenStream)
        R->>R: ask for the features, then open "shell,v2,raw:getevent -lt"
        R->>B: opened: OPEN
    else no mirror
        A->>B: RefuseStream: ENDED, NO_DEVICE
    end
    T->>T: Wait{stream open}, yield
    T-->>T: the Process
    loop
        R->>R: the channel gives bytes, ShellPacketReader cuts them
        R->>B: append: stdout or stderr
        Note over R,B: when 1 MB waits, R pauses the channel
        T->>B: readLine(): a line, or Wait{stream line}
    end
    R->>B: exited(code), then ENDED
    T->>B: p:wait(): the exit code
```

- The hub asks the adb server for the `features` of the device (`host-serial:<serial>:features`). A device with no `shell_v2` gets `shell:<command>`. Then `stderr` is in `stdout`, `p.stderr` ends at once, and `p:wait()` gives `nil`.
- A write puts bytes in the stream's send queue. The hook `toSend` makes the service take the bytes and post one write. The hub posts the next write when the first one is done. Shell v2 wraps the bytes as `STDIN`. `p:closeInput()` sends `CLOSE_STDIN`. A write that takes more than 5 s (`MirrorTimes::streamWrite`) fails the stream.
- `close` ends the stream, and the hub closes its channel. No call waits.
- The stop of the mirror (`EndDeviceWork`), or of the plugin, ends each of its streams. The hub closes their channels.
- `dev.connect` is the same, with `tcp:<port>` or `localabstract:<name>` and no packets. The device closes the stream at once when no one listens on the port: the open gives `nil, "failed"` with the device's message.
- At most 16 streams are open at once, for all plugins. `dev.spawn` and `dev.connect` give `nil, "busy"` past that.

### 2.7 An asset to the device

```mermaid
sequenceDiagram
    participant T as Task
    participant L as LuaPlugin
    participant AS as AssetSource
    participant D as MirrorPluginDevice
    participant S as MirrorHubUpdate (device loop)

    T->>L: dev.push("assets/server.apk", "/data/local/tmp/s.apk")
    L->>L: declared? If not: a Lua error
    L->>AS: open(folder, path)
    AS-->>L: AssetJob
    alt desktop, or a plugin in the page's data
        AS->>AS: open the file. READY at once
    else web, a plugin from a site
        AS->>AS: fetch(the plugin's URL + /assets/server.apk) into memory
        T->>T: Wait{asset}, yield. The host looks again every 50 ms
    end
    L->>D: push(ByteSource, path, mode)
    D-->>L: DeviceJob
    D->>S: PluginPush, then RunPush (or RefusePush with no mirror)
    T->>T: Wait{job}, yield
    S->>S: SyncPush: SEND, DATA pieces of 64 KB (read by a task of the file worker from ByteSource::read), DONE
    S->>D: MirrorPush ends: OK, or FAILED with the device's reason. The app wakes
    T-->>T: true, or nil and the reason
```

- `assets.read` is the same up to the `AssetJob`. Then it reads the bytes into a Lua string.
- On the web, the page names the URL of each plugin folder that it fetched in `Module.ivPluginUrls`. A folder with no URL (the app's own plugins) is in the page's data: `FetchAssetSource` opens it as a folder.
- On the web, the bytes of a fetched asset stay in memory only until the last job that holds them ends. The browser's cache keeps the file for the next time.
- The copies of a mirror run one after the other in the hub. A task of the file worker (`PieceTask`) reads each piece of 64 KB. The next piece is read after the one before is written. The stop of the mirror ends each copy with `NO_DEVICE`, and the hub closes its channel. A piece that the device does not take in `MirrorTimes::copyLimit` (30 s) fails the copy.

### 2.8 The overlay on the web

- `BrowserOverlay.js` makes `<canvas id="iv-overlay-<n>">` after the canvas `iv-video-<n>` of its video, with `position: fixed` and `pointer-events: none`. Each video has its own overlay canvas. Mouse and keys still go to ImGui.
- Each time `BrowserVideo` places or hides a video canvas, its overlay canvas takes the same rectangle, the same holes and the same `display`. So the panel and the pop-ups show through it. A video that goes removes its overlay canvas.
- Its pixel size is its CSS size times `devicePixelRatio`. It draws with the 2D context. A new size clears the canvas, so it draws the last commands again.
- The desktop and the web draw with the same code: `paintOverlay` draws on an `OverlayCanvas`. On the desktop, the canvas is the ImGui draw list. On the web, it is `OverlayCommands`, which writes a list of numbers: the picture's size in UI units, then a code and its numbers for each line, rectangle, circle, text and tag. The colors are ImGui's packed colors, made from the look in C++.
- `BrowserOverlayPainter` makes the list in each frame, and sends it to the page only when it is not the same as the last one: a change of the scene, the rectangle, the look, the selection or the cross.
- Text uses the CSS font `sans-serif`, weight 600 for the strong font. The page measures the text of a tag.

## 3. Low-level design

This section gives the modules, the Lua API and the C++ interfaces.

### 3.1 Modules

| Module | Gets |
|---|---|
| `iv_base` | `ByteSource`: bytes of a known size that a reader takes in pieces, on any thread. `SpanSource` and `MemorySource` |
| `iv_plugin_core` | `OverlayScene`, `Drawing`, `Shape`, `Capture`. `DeviceStream`, `DeviceJob` and their states. `AssetSource`, `AssetJob`, `DoneAsset`. `ScreenInfo`. In `PluginDevice`: a pointer id in `touch`, `exec` with a time limit, `spawn`, `connect`, `push`. In `Manifest`: `assets` |
| `iv_plugin_lua` | `TaskScheduler` (inside the module). The bindings of `task`, `overlay`, `assets`, and the new `dev` calls. The hook with the frame budget. The record of fingers and keys that are down |
| `iv_plugin_ui` | `OverlayPainter`, `OverlayCanvas`, `paintOverlay`, `ImGuiOverlayPainter`, `OverlayCommands`. `ExtensionPanel` no longer reads the answers of `dev.exec` |
| `iv_platform` | `BrowserOverlay` and `BrowserOverlay.js` (web only): the overlay canvas, which follows the video canvas. `BrowserAsset` and `BrowserAsset.js` (web only): the fetch of a file of a site's plugin |
| `iv_adb` | `ServiceName::shellRaw` (`shell,v2,raw:`), `ServiceName::tcp` and `ServiceName::features`. `ShellPacketReader`: the packets of shell protocol 2. `FeatureList`: the features of a device. `SyncPush::addSend`, `addData` and `addDone`, for a file in pieces |
| `iv_scrcpy_api` | `MirrorStream`: the buffer of a stream that the device loop fills and the app reads, with no call that waits, and `StreamTarget`. `MirrorPush`: the state of a copy, which the device loop ends once. In `Mirror`: `openStream`, `push`, `endDeviceWork` |
| `iv_plugin_host` | `PluginHost::tick`, the frame budget, `FolderAssetSource`. `PluginHost` owns the `AssetSource`: `FolderAssetSource` when the app gives none |
| `iv_scrcpy_app` | Messages to open streams and to push. `MirrorPluginDevice` makes the stream and job objects. `overlayShown` in the state |
| `iv_scrcpy_mirror` | `HubStreamSteps`: the streams of the hub, side by side. `HubCopySteps`: the copies, one after the other, with `PieceTask` on the file worker. `MirrorService` posts them and takes their news |
| `iv_scrcpy_ui` | `Overlay` gets `pointer`, `key`, `paint` and `statusNote`. `MirrorParts::input` asks it. The overlay button |
| `apps/integrated-common` | `PanelOverlay` ticks the host each frame, holds the scene and the capture |
| `apps/integrated-web` | `BrowserOverlayPainter`, `FetchAssetSource`. The streams and pushes need no thread: the device loop runs on the main thread. The page writes `Module.ivPluginUrls` |

### 3.2 A plugin's files

```toml
id = "touch-lab"
name = "Touch lab"
api = 2
entry = "panel.lua"
files = ["panel.lua", "geometry.lua"]       # Lua modules: the web fetches them at start
assets = ["assets/server.apk", "data/keys.txt"]  # the web fetches them on first use
```

| Rule of `assets` | Error at load |
|---|---|
| Needs `api = 2` or more | `plugin.toml: assets needs api 2` |
| Each path: parts of letters, digits, `.`, `_` and `-`, joined by `/`. No empty part, no `.` or `..` part, no `/` at the start | `plugin.toml: assets must be paths in the folder` |
| At most 64, with no path twice | `plugin.toml: at most 64 assets, each once` |

When it opens an asset, `FolderAssetSource` also checks that the real path, with its links followed, is inside the plugin's folder.

### 3.3 The Lua API

These tables add to section 3.3 of [plugins/DESIGN.md](../plugins/DESIGN.md). A plugin with `api = 1` gets none of them. "Waits" means: only in a task; outside a task, it is a Lua error `<call> can wait only in a task`.

**Tasks.**

| Call | Does |
|---|---|
| `task.spawn(f, ...)` | Makes a task that calls `f(...)`. Gives a `Task`. With 64 tasks: `nil, "busy"` |
| `task.sleep(ms)` | Waits. `ms` is a number, 0 or more. 0 waits for the next frame |
| `task.now()` | An integer of milliseconds from a fixed point. It only goes up |
| `t:await()` | Waits for `t` to end. Gives the values that its function returned, or `nil, "cancelled"`. A task that awaits itself is an error |
| `t:cancel()` | Ends `t`, and runs its `<close>` variables. The tasks that await it get `nil, "cancelled"`. A task that cancels itself is an error. On a task that ended: nothing |
| `t:done()` | `true` when `t` ended |

**The device.** `dev` is also a global for `api = 2`. `dev.key`, `dev.text` and `dev.shell` do not change.

| Call | Does |
|---|---|
| `dev.ready()` | `true` while a mirror runs |
| `dev.touch(action, x, y, finger)` | `x`, `y` in display pixels. Out of the display: moved to the edge. With no display size (no mirror): dropped |
| `dev.exec(command, options)` | Waits. Gives the output, or `nil` and the reason, as the callback of API 1 gets them. `options` is optional: `{ timeout = ms }`, from 1 to 10 000, default 500 |
| `dev.exec(command, f)` | API 1 only. In API 2, a function as the second argument is the error `dev.exec takes no callback in API 2: call it in a task` |
| `dev.spawn(command)` | Waits for the connection. Gives a `Process`, or `nil` and `"busy"`, `"no device"` or `"failed"` |
| `dev.connect(address)` | `address` is `"tcp:<1-65535>"` or `"localabstract:<name>"`. Another form is an error. Waits for the connection. Gives a `Socket`, or `nil` and a reason as for `spawn`. `"failed"` comes with the device's message: `nil, "failed", "connection refused"` |
| `dev.push(asset, path, options)` | Waits. Copies a declared asset to `path` on the device. `options` is optional: `{ mode = "755" }`, octal, default `"644"`. Gives `true`, or `nil` and `"no device"`, `"not found"` or `"failed"` and the device's message |

**Streams.** A `Process` has two readers, `p.stdout` and `p.stderr`. A `Socket` is a reader itself. Each one also closes with `<close>`, and when Lua collects it.

| Call | Does |
|---|---|
| `r:read(max)` | Waits for at least one byte. Gives at most `max` bytes (default 65 536) as a string. At the end: `nil`. On an error: `nil` and `"no device"` or `"failed"` |
| `r:readLine()` | Waits for a whole line. Gives it with no `\n` and no `\r` before it. A line longer than 64 KB comes in pieces of 64 KB. The last line can have no `\n`. At the end: `nil` |
| `r:lines()` | For `for line in r:lines() do`. Stops at the end, and at an error |
| `p:write(s)` / `s:write(s)` | Puts the bytes in the write queue. Waits while the queue holds more than 1 MB. Gives `true`, or `nil` and the reason |
| `p:closeInput()` | Ends the command's input |
| `p:wait()` | Waits for the end. Gives the exit code, or `nil` with no shell v2 or on an error |
| `p:close()` / `s:close()` | Closes the connection at once. Later reads give `nil` |

**Assets.**

| Call | Does |
|---|---|
| `assets.read(name)` | Waits. Gives the bytes as a string, or `nil` and `"too large"` (more than 1 MB), `"not found"` or `"failed"`. A name that is not declared is an error |

**The overlay.** All plugins draw on one overlay. Each call works on the shapes of the plugin that calls it.

| Call | Does |
|---|---|
| `overlay.size()` | The display's width and height in display pixels, or `nil` with no picture |
| `overlay.pointer()` | The mouse position in display pixels, or `nil` when the mouse is not over the picture |
| `overlay.onResize(f)` | `f(w, h)` runs as a task when the display size changes, after the app cleared the shapes of all plugins. A second call replaces `f` |
| `overlay.clear()` | Takes out all the shapes of this plugin. The shapes of other plugins stay |
| `overlay.line(x1, y1, x2, y2, style)`, `overlay.rect(x, y, w, h, style)`, `overlay.circle(x, y, r, style)`, `overlay.text(x, y, s, style)` | Adds a shape. Positions and the radius in display pixels. `text` puts its top left corner at `x`, `y`. With 4096 shapes of this plugin: an error |
| `overlay.setVisible(shown)` | Shows or hides the shapes of this plugin |
| `overlay.onInput(f)` | Watches. `f(event)` is a plain call for each event that goes to the device. Its return value is ignored. A second call replaces `f`. `nil` stops the watch |
| `overlay.capture()` | Waits. Gives a `Capture`, or `nil` and `"busy"` or `"no device"` |
| `cap:next()` | Waits for the next event of the capture. Gives the `event`, or `nil` and `"cancelled"` or `"no device"` |
| `cap:release()` | Ends the capture. On a capture that ended: nothing |
| `overlay.selectRegion()` | Waits. Gives `{ x, y, w, h }` in display pixels, or `nil` and `"busy"`, `"cancelled"` or `"no device"` |
| `overlay.selectPoint()` | Waits. Gives `x, y`, or `nil` and a reason as above |

`style` is the style of `Custom`: `fill`, `stroke` (the color of text, too), `width`, `radius`, `size`, with the same names of colors. API 2 adds `alpha`, from 0 to 1, default 1. `width` and `size` are in UI units.

`event` has `kind`: `"press"`, `"move"`, `"release"`, `"wheel"` or `"hover"`; `x` and `y` in display pixels, held at the edge of the picture during a gesture; and `steps` for `"wheel"`, as `ui.mouse()` gives them.

The shapes are drawn plugin by plugin, in the order of load, and in each plugin in the order of the calls. The rectangle of a selection is on top of all.

### 3.4 The task of a call that waits

A call that waits is a C function of the binding. It does this:

```cpp
// The shape of each call that waits, such as task.sleep.
int taskSleep(lua_State* o_lua) {
  PluginContext& context = Sandbox::contextOf(o_lua);
  Task* const task = context.scheduler->current(o_lua);
  if (task == nullptr) {
    return luaL_error(o_lua, "task.sleep can wait only in a task");
  }
  const double ms = luaL_checknumber(o_lua, 1);
  task->wait = SleepWait{context.clock() + toMilliseconds(ms)};
  return lua_yield(o_lua, 0);  // lua_resume returns LUA_YIELD to the scheduler
}
```

When the wait is over, the scheduler pushes its results onto the task's stack, and calls `lua_resume` with their count. The call then returns them to the Lua code, as if it had not stopped.

### 3.5 Classes

```mermaid
classDiagram
    class PluginHost {
        +tick(TickInput)
        +nextWake() optional~ms~
        +scene() OverlayScene
    }
    class LuaPlugin {
        +call(FunctionRef, PluginDevice, CallArgs)
        +tick(TickInput, budgetEnd)
        +watch(PointerEvent)
    }
    class TaskScheduler {
        -tasks: Task[]
        +start(function, args) Task
        +spawn(function, args) Task
        +current(lua_State) Task
        +tick(now, budgetEnd)
        +cancel(Task)
        +cancelAll()
    }
    class Task {
        +id
        +thread: lua_State
        +wait: Wait
        +ownTime
        +results
    }
    class Wait {
        <<variant>>
        Sleep · Exec · StreamOp · Job · Asset · Join · CaptureEvent · Budget
    }
    class OverlayScene {
        +drawing(plugin) Drawing
        +capture() optional~Capture~
        +pointer(PointerEvent) bool
        +version() uint64
        +clearAll()
    }
    class Drawing {
        +shapes: Shape[]
        +visible
        +watch: FunctionRef
    }
    class Capture {
        +plugin
        +task
        +queue: PointerEvent[]
        +selection: optional
    }
    class OverlayPainter {
        <<interface>>
        +paint(ScreenFrame, OverlayScene)
    }
    class PluginDevice {
        <<interface>>
        +touch(action, fx, fy, pointerId)
        +exec(command, timeout) ticket
        +spawn(command) DeviceStream
        +connect(address) DeviceStream
        +push(ByteSource, path, mode) DeviceJob
        +ready() bool
    }
    class DeviceStream {
        <<interface>>
        +phase() StreamPhase
        +error() StreamError
        +take(channel, most) bytes
        +takeLine(channel) optional~string~
        +canWrite() bool
        +write(bytes)
        +closeInput()
        +close()
        +exitCode() optional~int~
    }
    class DeviceJob {
        <<interface>>
        +status() JobStatus
        +message() string
    }
    class AssetSource {
        <<interface>>
        +open(folder, path) AssetJob
    }
    class AssetJob {
        <<interface>>
        +status() AssetStatus
        +data() ByteSource
    }
    class ByteSource {
        <<interface>>
        +size() uint64
        +read(offset, buffer) size
    }
    class PanelOverlay {
        +draw(bounds, enabled, panelOpen, look)
        +paint(ScreenFrame)
        +pointer(OverlayPointer) bool
        +key(ImGuiKey) bool
        +statusNote() optional~string~
    }

    PluginHost "1" o-- "*" LuaPlugin
    PluginHost --> OverlayScene
    LuaPlugin "1" *-- "1" TaskScheduler
    TaskScheduler "1" *-- "*" Task
    Task --> Wait
    OverlayScene "1" *-- "*" Drawing
    OverlayScene "1" *-- "0..1" Capture
    LuaPlugin --> PluginDevice
    LuaPlugin --> AssetSource
    PluginDevice ..> DeviceStream
    PluginDevice ..> DeviceJob
    AssetSource ..> AssetJob
    AssetJob ..> ByteSource
    PanelOverlay --> PluginHost
    PanelOverlay --> OverlayPainter
```

### 3.6 The states of a task

```mermaid
stateDiagram-v2
    [*] --> Ready: start (a handler) or spawn
    Ready --> Running: tick, or at once for a handler
    Running --> Waiting: a call that waits yields
    Running --> Ready: the hook yields it (budget)
    Waiting --> Ready: the wait is over
    Running --> Ended: the function returns
    Waiting --> Ended: cancel (the close variables run)
    Ready --> Ended: cancel
    Running --> [*]: an error: the plugin stops
    Ended --> [*]: no handle holds it
```

- The scheduler keeps each task's thread in the registry until the task ends. The `Task` handle keeps the results until Lua collects the handle.
- `ownTime` counts the Lua time of a task since its last wait of its own. A yield by the budget does not set it to 0. Past 5 s, the hook raises the error `the task ran 5000 ms with no wait`.

### 3.7 The hook

The count hook runs every 1000 instructions, as in API 1. It does this:

| Where Lua runs | What the hook checks |
|---|---|
| A task | `ownTime` past 5 s: an error. The clock past the end of the frame budget, and `lua_isyieldable`: it marks a budget yield and calls `lua_yield(L, 0)`. When the task cannot yield (inside a C function such as `table.sort`), it goes on and checks again later |
| Another call | The limit of 1 000 000 instructions, as in API 1 |

`PluginHost::tick` sets the end of the budget to the start of the tick plus 4 ms. A handler that starts at a press runs before the tick, with a budget of 4 ms of its own. The first turn goes to the next plugin in each tick, so a plugin that gets no time in a frame gets time in a later one.

### 3.8 Fingers and keys that are down

- The binding records each finger that is down (with its last point) and each key that is down, for each plugin.
- A reload: the scheduler cancels each task (its `<close>` variables run). Then the app sends UP for each finger and key that is still down, and closes the state.
- An error: the state closes at once, and no more Lua runs. Then the app sends UP for each finger and key.
- The end of the mirror clears the record: the server is gone.
- A task that ends normally releases nothing. `onPressed` can press, and `onReleased`, another task, can release.

### 3.9 The C++ interfaces

```cpp
namespace iv::plugin {

// The display, as the plugins see it. Set by the overlay each frame.
struct ScreenInfo {
  uint32_t width = 0;   // display pixels, with the rotation. 0: no picture
  uint32_t height = 0;
};

enum StreamPhase : uint8_t {
  STREAM_PHASE_OPENING = 0, STREAM_PHASE_OPEN, STREAM_PHASE_ENDED, STREAM_PHASE_MAX,
};
// Why a stream ended. NONE: the other side closed it, or the plugin did.
enum StreamError : uint8_t {
  STREAM_ERROR_NONE = 0, STREAM_ERROR_NO_DEVICE, STREAM_ERROR_FAILED, STREAM_ERROR_MAX,
};
enum StreamChannel : uint8_t {
  STREAM_CHANNEL_STDOUT = 0,  // also all of a socket
  STREAM_CHANNEL_STDERR,
  STREAM_CHANNEL_MAX,
};

// A connection to the device that stays open: a process, or a socket. The
// device loop fills it. All calls are on the UI thread, and
// none waits.
class DeviceStream {
 public:
  static constexpr size_t MOST_READ = size_t{64} << 10U;  // a read, a line

  virtual ~DeviceStream() = default;
  virtual StreamPhase phase() const = 0;
  virtual StreamError error() const = 0;
  virtual std::string message() const = 0;  // the device's reason
  virtual std::optional<int32_t> exitCode() const = 0;

  virtual size_t waiting(StreamChannel i_channel) const = 0;
  // No more bytes come to the channel: it ended, and none wait.
  virtual bool drained(StreamChannel i_channel) const = 0;
  virtual std::string take(StreamChannel i_channel, size_t i_most) = 0;
  virtual bool hasLine(StreamChannel i_channel) const = 0;
  // A whole line with no "\n" or "\r"; a piece of MOST_READ; or the last bytes.
  virtual std::optional<std::string> takeLine(StreamChannel i_channel) = 0;

  // False: 1 MB waits to be sent already, or the stream is not open.
  virtual bool canWrite() const = 0;
  virtual void write(std::string_view i_bytes) = 0;
  virtual void closeInput() = 0;
  virtual void close() = 0;
};

enum JobStatus : uint8_t {
  JOB_STATUS_RUNNING = 0, JOB_STATUS_OK, JOB_STATUS_NO_DEVICE, JOB_STATUS_FAILED,
  JOB_STATUS_MAX,
};

// A job of the device that ends once, such as a copy. Used on the UI thread.
class DeviceJob {
 public:
  virtual ~DeviceJob() = default;
  virtual JobStatus status() const = 0;
  virtual std::string message() const = 0;  // the device's reason
};

class PluginDevice {
 public:
  // ... key, text, shell, takeExecDone as in API 1.
  // i_x, i_y from 0 to 1. i_pointer: 10 × slot + finger.
  virtual void touch(TouchAction i_action, float i_x, float i_y,
                     uint64_t i_pointer) = 0;
  virtual uint64_t exec(std::string i_command,
                        std::chrono::milliseconds i_timeout) = 0;
  static constexpr size_t MOST_STREAMS = 16U;  // of all plugins
  // Does not wait. None: MOST_STREAMS are open.
  virtual std::shared_ptr<DeviceStream> spawn(std::string i_command) = 0;
  // "tcp:<port>" or "localabstract:<name>", checked by the caller.
  virtual std::shared_ptr<DeviceStream> connect(std::string i_address) = 0;
  // Does not wait: the job ends in a later frame, after the copies before it.
  virtual std::shared_ptr<DeviceJob> push(
      std::shared_ptr<const base::ByteSource> i_data, std::string i_path,
      uint32_t i_mode) = 0;
  virtual bool ready() const = 0;
};

}  // namespace iv::plugin

namespace iv::base {

// Bytes of a known size, such as a file, that a reader takes in pieces. read
// is safe on any thread.
class ByteSource {
 public:
  virtual ~ByteSource() = default;
  virtual uint64_t size() const = 0;
  // As many bytes from i_offset as fit. 0: the bytes can no longer be read.
  virtual size_t read(uint64_t i_offset, std::span<std::byte> o_buffer) const = 0;
};

}  // namespace iv::base

namespace iv::plugin {

enum AssetStatus : uint8_t {
  ASSET_STATUS_LOADING = 0,  // on the web, while the page fetches it
  ASSET_STATUS_READY, ASSET_STATUS_NOT_FOUND, ASSET_STATUS_FAILED, ASSET_STATUS_MAX,
};

// The bytes of one declared file. Used on the UI thread.
class AssetJob {
 public:
  virtual ~AssetJob() = default;
  virtual AssetStatus status() const = 0;
  virtual std::shared_ptr<const base::ByteSource> data() const = 0;  // once READY
};

class AssetSource {
 public:
  virtual ~AssetSource() = default;
  // i_path is a declared asset of the plugin in i_folder. Does not wait.
  virtual std::shared_ptr<AssetJob> open(const std::filesystem::path& i_folder,
                                         const std::string& i_path) = 0;
};

// The rectangle of the picture on the screen, and the display that it shows.
struct ScreenFrame {
  Rect picture;        // ImGui units
  ScreenInfo display;
  bool shown = true;   // the overlay button
};

class OverlayPainter {
 public:
  virtual ~OverlayPainter() = default;
  // The shapes of each plugin, then the rectangle of a selection, if any.
  virtual void paint(const ScreenFrame& i_frame, const OverlayScene& i_scene,
                     const ui::Look& i_look) = 0;
};

// What the app tells the plugins in each frame.
struct TickInput {
  bool ready = false;  // a mirror runs
  ScreenInfo display;
};

class PluginHost {
 public:
  // ... as in API 1. The declared files of the plugins come from i_assets;
  // with none, from their folders (FolderAssetSource).
  PluginHost(std::vector<std::filesystem::path> i_folders,
             const Limits& i_limits = {},
             std::unique_ptr<AssetSource> i_assets = nullptr);
  // Each frame: the answers of dev.exec, then the tasks of each plugin,
  // within the frame budget.
  void tick(PluginDevice& o_device, const TickInput& i_input);
  // The tasks of the old plugins end, and what they hold down goes up.
  void reload(PluginDevice& o_device);
  // The time to the nearest sleep. Zero when a task is ready.
  std::optional<std::chrono::milliseconds> nextWake() const;
  const OverlayScene& scene() const;
  // A pointer event on the picture, in display pixels. true: the capture
  // took it, and the device must not get it. false: the watchers saw it.
  bool pointer(const PointerEvent& i_event);
};

}  // namespace iv::plugin
```

```cpp
namespace iv::scrcpy {

// What floats over the picture. ScrcpyWidgetView calls each part in each frame.
class Overlay {
 public:
  virtual ~Overlay() = default;
  // In the mirror's window, after the picture: the shapes of the plugins.
  virtual void paint(const Rect& i_picture, const ui::Look& i_look) = 0;
  // Before a Pointer or a Wheel goes to the update. true: do not send it.
  virtual bool pointer(const OverlayPointer& i_event) = 0;
  // Before a key goes to the device. true: do not send it (Esc in a capture).
  virtual bool key(ImGuiKey i_key) = 0;
  // After the mirror's window: the tasks, and the panel when it is open.
  // paint and pointer of the next frame use the display size of this one.
  virtual void draw(const Rect& i_bounds, const OverlayFrame& i_frame,
                    const ui::Look& i_look) = 0;
  virtual bool hasOverlay() const = 0;  // a plugin with API 2 is loaded
  virtual std::optional<std::string> statusNote() const = 0;
};

struct OverlayFrame {
  bool enabled = false;      // a mirror runs
  bool panelOpen = false;
  bool overlayShown = true;
  uint32_t displayWidth = 0;
  uint32_t displayHeight = 0;
};

struct OverlayPointer {
  PointerKind kind;          // PRESS, MOVE, RELEASE, WHEEL, HOVER
  ScreenPoint at;            // ImGui units
  Rect picture;
  float steps = 0.0F;        // WHEEL
};

}  // namespace iv::scrcpy
```

### 3.10 The scheduler, in short

```cpp
void TaskScheduler::tick(const TimePoint i_now, const TimePoint i_budgetEnd) {
  m_budgetEnd = i_budgetEnd;
  for (Task& task : m_tasks) {
    if (task.state == TASK_WAITING) {
      if (auto results = poll(task.wait, i_now)) {  // a time, a ticket, a stream...
        task.pending = std::move(*results);
        task.state = TASK_READY;
      }
    }
  }
  for (Task& task : readyInOrder()) {
    if (clock() >= m_budgetEnd) {
      break;                                   // the rest in the next frame
    }
    const int32_t count = push(task.thread, task.pending);
    int32_t results = 0;
    const int32_t status = lua_resume(task.thread, m_main, count, &results);
    if (status == LUA_YIELD) {
      task.state = m_budgetYield ? TASK_READY : TASK_WAITING;
    } else if (status == LUA_OK) {
      end(task, results);                      // wakes the tasks in t:await()
    } else {
      m_plugin.fail(traceback(task.thread));   // stops the plugin; no more Lua
      return;
    }
  }
  removeEnded();
}
```

### 3.11 Changes in the scrcpy feature

| Part | Change |
|---|---|
| `MirrorState` | Gets `overlayShown`, true at start |
| `MirrorMsg` | Gets `OverlayToggled`, `PluginOpenStream{stream, target}`, `PluginPush{push, data, path, mode}`. `PluginExec` gets `timeout` |
| `MirrorCmd` | Gets `OpenStream{serial, stream, target}`, `RefuseStream{stream}`, `RunPush{serial, push, data, path, mode}`, `RefusePush{push}` and `EndDeviceWork{}`. `RunExec` gets `timeout` |
| `MirrorUpdate` | `PluginOpenStream` and `PluginPush` while a mirror runs: the command with the mirror's serial. With no mirror: `RefuseStream` or `RefusePush`: it ends with `NO_DEVICE` at once. `EndDeviceWork` before each stop and start of the mirror, a new display, and when the mirror stops by itself |
| `MirrorService`, `MirrorHubUpdate` | Streams: the hub keeps each one, side by side, with no thread. It opens `shell,v2,raw:<command>` (or `shell:<command>` with no `shell_v2`), `tcp:<port>` or `localabstract:<name>`. Pushes: one at a time for each mirror; the hub opens `sync:` and writes `SyncPush` in pieces of 64 KB that a task of the file worker reads from the `ByteSource`. `endDeviceWork` ends each stream and copy with `NO_DEVICE`, and the hub closes their channels. The destructor of the service leaves the hub, and ends them the same way. `exec` uses the time limit of its command |
| `MirrorPluginDevice` | Makes each `MirrorStream` and `MirrorPush`, and sends the message. A `DeviceJob` adapter reads a `MirrorPush`. A `DeviceStream` adapter over a `MirrorStream` closes it when Lua lets it go. It keeps the streams that are open, at most 16 in all. A stream or job that changes asks the window for a frame |
| `MirrorParts::input` | Calls `Overlay::pointer` before each `Pointer` and `Wheel`, and for a move with no button. Calls `Overlay::key` before each key |
| `MirrorParts::area` | Calls `Overlay::paint` after `Screen::draw` |
| `ScrcpyWidgetView` | Calls `Overlay::draw` in each frame, not only when the panel is open. It draws `statusNote` as a box at the bottom of the picture area, when there is one. The toolbar has an overlay button (icon `layers`) after the panel button, only when `hasOverlay()`. It sends `OverlayToggled`. The look of the button, the selection and the note is in [the mockup](../../ui-mockup/plugins-v2/index.html) |
| Display size | `MirrorUpdate::displaySize(state)`: the `real` size of the chosen display, with width and height swapped when its orientation differs from the video's. With no size: the video size |
| `BrowserVideo` | The holes are given to `BrowserOverlay` too |

### 3.12 The sandbox

- The `coroutine` library stays closed.
- `task`, `overlay` and `assets` are globals only for `api = 2`. `dev` is a global too for `api = 2`, so a task that `task.spawn` starts, and `overlay.onResize`, can reach the device. Handlers still get `dev` as their first argument. For `api = 1`, `dev` has no new calls, and `dev.touch` takes fractions.
- Each stream, task and capture is a full userdata with a metatable. The `__gc` and `__close` of a stream close it. Those of a capture end it.
- `lua_closethread` (Lua 5.4.6 and later; the app has 5.4.9) cancels a task and runs its `<close>` variables. An error in a `__close` stops the plugin.
- A task's thread uses the same allocator as the state. So its stack counts in the 8 MB.

### 3.13 Editor support

`docs/features/plugin-platform/types/iv-plugin.lua` gets the classes `IvTask`, `IvProcess`, `IvSocket`, `IvReader`, `IvCapture`, `IvInputEvent`, the tables `task`, `overlay` and `assets`, and the new calls of `dev`. Each one says `API 2` in its comment.

## 4. Examples

These examples show the API in use. They are not plugins that ship.

```lua
-- A finger held for 3 s on a point that the user picks. The mouse stays free.
ui.IconButton{ icon = "hand", text = "Hold 3 s", onPressed = function(dev)
  local x, y = overlay.selectPoint()
  if not x then return end
  dev.touch("down", x, y, 1)
  task.sleep(3000)
  dev.touch("up", x, y, 1)
end }

-- The mouse position, in display pixels, on a card.
ui.Custom{ width = 268, height = 20, draw = function(ui)
  local x, y = overlay.pointer()
  ui.text(0, 2, x and string.format("%d, %d", x, y) or "-", {})
end }

-- Each touch of the device, as getevent sees it, marked on the overlay.
task.spawn(function()
  local p = dev.spawn("getevent -lt")
  if not p then return end
  for line in p.stdout:lines() do
    -- parse ABS_MT_POSITION_X / _Y, then:
    -- overlay.circle(x, y, 12, { stroke = "accent", width = 2 })
  end
end)

-- A request to a server on the device.
task.spawn(function()
  local s <close> = dev.connect("tcp:6790")
  if not s then return end
  s:write("GET /status HTTP/1.1\r\nHost: device\r\n\r\n")
  print(s:readLine())
end)
```

## 5. Tests

This section lists how each part is tested.

| Part | How |
|---|---|
| `Manifest` | Unit tests: `assets` with `api` 1 and 2, each rule of 3.2 |
| `TaskScheduler` | Tests with scripts in strings and a fake clock: a handler that waits, and one that does not; `spawn` starts at the next tick; `sleep` with 0; `await` with results and after a cancel; a cancel that runs `<close>`; a task that cancels or awaits itself; 64 tasks; an error in a task stops the plugin with its traceback; a call that waits outside a task |
| The hook | A loop in a task yields at the budget and ends its work in later ticks. A loop with no wait stops the plugin after 5 s of fake time. A loop in `draw` keeps the instruction limit. A yield inside `table.sort` waits for a later check |
| `PluginHost::tick` | The budget for two plugins; turns that start at another plugin; `nextWake` with a sleep and with a ready task; the answer of `dev.exec` to a callback (API 1) and to a task (API 2), and the error of a callback in API 2 |
| Streams in Lua | A fake `DeviceStream`: `read`, `readLine` with `\r\n`, a line of 64 KB and more, the end, an error, `lines`, a full write queue that waits, `<close>`, a stream that Lua collects |
| Overlay in Lua | Shapes, the limit of 4096, `clear` that keeps the shapes of another plugin, the shapes of a plugin that reloads, `onResize` after a rotation, `onInput` that watches and cannot block, a capture: its events in order, moves that join, a full queue, `"busy"`, each way that ends it, a gesture that started before it; `selectRegion` with a release, Esc, a short drag, `"no device"` |
| `ImGuiOverlayPainter` | Drawn in a hidden window: the scale from display pixels to the picture, at two sizes of window, width and text in UI units |
| `MirrorUpdate` | `PluginOpenStream` and `PluginPush` with and without a mirror; `OverlayToggled`; the display size with a rotation and with no size |
| `MirrorStream` | Lines across appends, `\r\n`, a line longer than 64 KB, a full buffer that tells the hub and has room again, the send queue and its hooks, the first end wins, the outputs of a plain process |
| `MirrorHubUpdate` | Pure steps: a stream with shell v2 packets and without; the buffer of 1 MB pauses the channel, and the channel goes on when the buffer has room; a write, and the next write after it is done; the stop of the mirror ends all streams and jobs; a push in pieces of 64 KB, and its error; the queue of pushes, one at a time |
| `MirrorService` | On a router that the test runs by hand, with a fake reactor: a stream opens, gets bytes and ends; a write goes through the `toSend` hook; the destructor ends the streams and copies with `NO_DEVICE` |
| `FeatureList` | Unit tests: the answer of the adb server with and without `shell_v2`, and a bad answer |
| `MirrorParts::input` | A fake `Overlay`: a press that the capture takes sends no `Pointer`, its moves and release none too; a press that is not taken goes as before; Esc in a capture |
| Assets | `FolderAssetSource` with a temporary folder: a declared file, a missing file, a link out of the folder. A fake source in Lua: `assets.read` of a ready file, of a file that loads, not found, failed, more than 1 MB, not declared; `dev.push` with its mode, a failure with the device's reason, no device, a mode that is not octal |
| `BrowserAsset` | A fake `fetch` in the web tests: a folder with no URL, a file, 404 and 500, a fetch that is dropped |
| The web | By hand, in the browser: the overlay canvas over the video, the holes of the panel, a capture, a selection, `dev.connect`, an asset fetched at first use |
| A real device | By hand: a finger held by a task while the mouse touches, with **Pointer location** on; `getevent` through `dev.spawn`; a push of an APK. The checks go in [development.md](../../development.md) |
