# Plugin platform: design

This file gives how the plugin platform works. [INTENT.md](INTENT.md) says what it does. It uses the names of the plugin designs before it: `LuaPlugin`, `PluginHost`, `ExtensionPanel`, `TaskScheduler`, `OverlayScene` (API 1 and API 2).

## 1. Summary

The host moves from each mirror to the window. A plugin registers what it gives at load: options, pages and a card. The app draws all of them, and calls the plugin's handlers as tasks. A plugin starts helpers through a process channel on the I/O loop, and talks to them in bytes. The plugin's Lua code chooses the format, such as frames of FlatBuffers.

| | As-is (API 1 and API 2) | To-be (one API) |
|---|---|---|
| Versions | `api = 1` and `api = 2`, with different rules | One API. No `api` field |
| Host | One for each mirror. Two mirrors load each plugin twice | One for each window |
| What a plugin gives | One card in the extension panel | Options, any number of pages, and one card |
| How it gives it | `panel.add(component)` at load | `plugin.registerOption`, `plugin.registerRailPage`, `plugin.registerMirrorPluginCard` at load. Pages and cards are built later |
| Components | 5: `IconButton`, `RotaryControl`, `Slider`, `GridLayout`, `Custom` | The UI kit's set: 21 (section 2.7) |
| Options | None | Declared, drawn by the app on the settings page, kept in kvstorage |
| Helpers | None | `helper.spawnProcess` on desktop, `helper.spawnWorker` on the web. Bytes in and out; the format is the plugin's |
| Indexes | `GridLayout:at` from 0 | From 1, as in Lua |
| The device | One `dev`: keys and touches through the mirror, shell commands through the mirror too | Two channels: `adbDeviceChannel` (shell, exec, streams, tunnels, pushes; no mirror needed) and `scrcpyChannel` (keys, touches, text; one for each mirror) |
| Results of `exec` | A callback (API 1) or a wait (API 2) | A wait |
| Units of `touch` | Fractions (API 1) or display pixels (API 2) | Display pixels |

### 1.1 Philosophy

- A plugin declares at load. It works in handlers and tasks.
- The app draws everything. Lua keeps a tree of components, and changes it.
- A handler gets the device of the place where the event came from.
- One way for each job: one result form, one value API, one index base.
- The name of a method or a module says its target, short and exact: `registerRailPage`, `registerMirrorPluginCard`.
- A call that can fail gives `nil` and a reason. A wrong use of the API is an error.
- A call that waits works only in a task.
- The app moves the bytes of a helper. It never reads them.
- Each limit stops one plugin, never the app.

### 1.2 Decisions

| Question | Answer | Why |
|---|---|---|
| How does a plugin say what it gives? | Calls on the `plugin` table at load, each with one table: `plugin.registerRailPage{...}` | One table per call is easy to check: the app refuses an unknown key, so a typo is an error at load, with the line |
| When is a page or a card built? | When it first shows. Its `build` runs as a task | A plugin with no page open costs little. A `build` can wait, such as for `adbDeviceChannel.exec`; the page shows what it has so far |
| How does Lua make the UI? | A tree of components that the plugin keeps and changes. The app draws it in each frame | No Lua runs in each frame. The app does the layout, the focus and the theme |
| How does a container get its children? | The array part of its table: `ui.Column{ gap = 8, ui.Text{...}, ui.Button{...} }`, and `add`, `insert`, `remove` later | A tree reads as it shows |
| How does a component give and take its value? | The same for all: `getValue`, `setValue`, `onChanged(value)`. `setValue` never calls `onChanged` | One rule to learn. The rule of `Slider` stays |
| Does a handler get the device? | No. A handler gets only its event: `onPressed()`, `onChanged(value)`. A card's `build` gets the `scrcpyChannel` of its mirror, and its handlers use it as an upvalue | Only cards differ by mirror, and only for keys, touches and text. A closure keeps the right channel with no rule for tasks |
| From where do indexes count? | From 1 | Lua counts from 1. The change from `GridLayout:at` is free, because no plugin outside the app exists |
| Can a plugin change its own option? | Yes, `options.set`. It does not call `onChanged` | A page can have a switch for an option. As `setValue`, the plugin knows what it changed |
| Who cuts the bytes of a helper into messages? | The plugin, in Lua. The app moves bytes only, and gives `readExactly(n)` so that Lua never joins pieces. Frames of FlatBuffers are a convention, with an example in section 2.12 | Lua 5.4 has `string.pack` and `string.unpack`: a frame is about ten lines. A smaller C++ API, and any format: frames, lines, JSON, or the output of a tool such as `ffmpeg` |
| Where does a helper's error output go? | To the plugin log, line by line | It never mixes with the output, and the author sees it |
| Which mirror does an overlay reach? | Each mirror has its global: `firstMirrorWindowsOverlay` and `secondMirrorWindowsOverlay`. The two have the same calls. A card's `build` gets no overlay | Simpler, and open to more: a plugin draws on a mirror by the name of its global, from any place. A card picks the global of its mirror. A new target gets a new global |
| One call or two to start a helper? | Two: `helper.spawnProcess` and `helper.spawnWorker`. Each exists only on its platforms | A program and a Worker take different things: a program takes `PATH`, a folder and an environment; a Worker takes a script. The name says what starts |
| Why two device channels? | `adbDeviceChannel` for what goes over ADB by the device's serial: `shell`, `exec`, `spawn`, `openTunnel`, `push`. `scrcpyChannel` for what goes through the control socket of one mirror: `key`, `touch`, `text` | They are two paths with two lifetimes. ADB work needs only the device; input needs a running mirror and goes to its display. One `dev` hid this, so a page needed a mirror to run a shell command |
| Where does ADB work run? | In a feature of its own on the loop, `AdbDeviceJobsUpdate`, which takes the shell queue, the streams and the pushes out of the mirror hub | The mirror hub keeps only the mirror: server, video and control. The window's channel reaches the device with no mirror |
| Which `scrcpyChannel` does a plugin get? | The global is the first mirror's. A card's `build` gets its own mirror's | Pages and options act on the first mirror. A card on the second mirror acts on the second |
| What happens to a card when its mirror stops? | The card ends: its tasks are cancelled, its fingers and keys go up, and its tree goes. When the mirror starts again, `build` runs again. Tasks of pages, options and the load go on | A card lives only while its mirror runs, so card code never sees a stopped mirror and never keeps a finger down across a restart. Other tasks use `adbDeviceChannel`, which does not need the mirror |
| Why `openTunnel`, not `connect`? | It opens an ADB stream to a socket of the device: `tcp:<port>` or `localabstract:<name>` | The name says what it makes. No port opens on the computer |
| How does a plugin name fit kvstorage? | A plugin name has lowercase letters, digits and `-` only | Its options are in the section `plugins.options.<name>`, and section names are lowercase |
| What changed from API 2 in the names? | `overlay` is `firstMirrorWindowsOverlay`, and the second mirror has `secondMirrorWindowsOverlay`. The plugin's options are `options`, not settings | The names say their targets. "Setting" is any value that kvstorage keeps; an option is one that the user sees |
| Which components go where, for now? | A page takes the flow kinds: `Text`, `Button`, `ToggleButton`, `Checkbox`, `Switch`, `Slider`, `TextField`, `Dropdown`, `SegmentedControl`, `ListRow`, `Progress`, `Divider`, `Spacer`, `Column`, `Row`, `Section`, `Tabs`. A card keeps `IconButton`, `RotaryControl`, `GridLayout`, `Custom` and `Slider`, and the panel's own painter. A wrong kind is an error that says so | The panel's painter has its own press model for keys, knobs and areas, which works and was checked by hand. Cards move to `ComponentPainter` later |
| How does a site tell a plugin what to open? | `window.ivPluginArgs`, by the name of the plugin, and `plugin.args` in Lua | The name also reaches a plugin that ships with the app, which has no URL in `window.ivPlugins`. An option does not fit: the app keeps it, and two tabs share it |
| Why does Lua not get the address of the page? | The site picks the values in `host.js` | A plugin then does not depend on the addresses of one site, and never sees a value that the site did not pass on. Desktop has no address |
| What stays of `panel.add`? | Nothing. `plugin.registerMirrorPluginCard` replaces it | One way. The plugins that ship with the app move with it |
| How are the register calls named? | `register` and the exact target: `registerRailPage` puts a page on the rail, `registerMirrorPluginCard` puts a card in the extension panel of the mirror | A name that says where the thing shows. Later targets, such as a card in the logcat side panel, get their own name |

## 2. The Lua API

This section is the contract with the authors of plugins. The [types file](../../../sdk/lua/types/iv-plugin.lua) gives the same API for the editor.

### 2.1 The globals

| Global | What it gives |
|---|---|
| `plugin` | The register calls, and the plugin's name and title |
| `options` | The plugin's options |
| `ui` | The components, and the drawing calls of `Custom` |
| `helper` | Helpers: programs on desktop, Workers on the web |
| `system` | Facts about the app: `system.platform`. Opens a URL outside the app: `system.openUrl` |
| `task` | Tasks and waits (API 2) |
| `adbDeviceChannel` | The device of the window, over ADB: shell commands, streams, tunnels, pushes |
| `scrcpyChannel` | Keys, touches and text through the first mirror |
| `firstMirrorWindowsOverlay` | Shapes and input over the picture of the first mirror (API 2's `overlay`) |
| `secondMirrorWindowsOverlay` | The same, over the picture of the second mirror |
| `logcat.addSource` | Logs that the plugin adds to the viewer: [log source](../log-source/DESIGN.md#22-log-sources) |
| `tempFiles` | Temporary files that helpers write: [log source](../log-source/DESIGN.md#21-temporary-files) |
| `assets` | The declared assets of the plugin (API 2) |
| `require`, `print` | Lua files of the plugin, and the plugin log |

The Lua libraries `io`, `os`, `package`, `debug` and `coroutine` are not there, as before. `string`, `table`, `math` and `utf8` are there.

### 2.2 Where a call works

A plugin's code runs in one of three places:

| Place | What runs there | Can wait |
|---|---|---|
| Load | The file `entry_point`, and the files that it requires | No |
| Task | A handler, a `build`, `options.onChanged`, `onResize` of an overlay, and `task.spawn` | Yes |
| Frame | `draw` of a `Custom`, `onInput` of an overlay | No |

| Call | Load | Task | Frame |
|---|---|---|---|
| `plugin.register*` | yes | no | no |
| `options.onChanged`, and `onInput`, `onResize` of an overlay | yes | yes | no |
| `ui.*` constructors, component methods | no | yes | yes |
| `options.get`, `options.set` | no | yes | yes |
| `task.spawn` | yes: the task starts after the load | yes | yes |
| Calls that wait: `task.sleep`, `adbDeviceChannel.exec`, `.spawn`, `.openTunnel`, `.push`, `helper.spawnProcess`, `helper.spawnWorker`, `tempFiles.*`, `dialog.*`, reads | no | yes | no |
| `scrcpyChannel.key`, `.touch`, `.text`, `adbDeviceChannel.shell` | no | yes | yes |
| `system.openUrl`, `plugin.showRailPage` | no | yes | no |
| `require`, `print`, `system.platform` | yes | yes | yes |

A call in the wrong place is an error, with the file and the line.

### 2.3 Results and errors

- A call that can fail for a reason outside the plugin gives `nil`, a reason and sometimes a message: `local h, reason, message = helper.spawnProcess("ffmpeg")`. The reasons are short words, such as `"not found"`, `"busy"`, `"no device"`, `"closed"`.
- A wrong use of the API is a Lua error: a wrong type, an unknown key, a call in the wrong place, a name of an asset that the manifest does not list.
- An error that a task does not catch stops the plugin (as API 2). `pcall` catches it.
- A stopped plugin ends its tasks and its helpers. Its pages and its card show the error.

### 2.4 `plugin`

```lua
plugin.name   -- "recorder": the name of the manifest
plugin.title  -- "Issue recorder": the title, or the name
plugin.args   -- { ticket = "T-1" }: what the site gave, or an empty table

plugin.registerOption{
  key = "bitrate",           -- letters, digits, "-", "_"; unique in the plugin
  type = "integer",          -- "boolean" | "integer" | "number" | "string" | "choice"
  default = 8,               -- of the type
  title = "Video bit rate",
  description = "Mbit/s of the H.264 stream while it records.",  -- optional
  min = 1, max = 40,         -- optional; "integer" and "number" only
  choices = {                -- "choice" only: values, or values with labels
    { value = "commands", label = "Commands only" },
    { value = "all",      label = "Whole output" },
  },
}

plugin.registerRailPage{
  id = "apps",               -- unique in the plugin
  title = "Apps",            -- on the rail and at the top of the page
  icon = "package",          -- a Lucide name
  build = function(page) end,         -- a task, at the first show
  onShow = function(page) end,        -- optional; a task, at each show
  onHide = function(page) end,        -- optional; a task, at each hide
}

plugin.registerMirrorPluginCard{
  build = function(card, scrcpyChannel) end,  -- a task, once for each mirror's panel
}

plugin.showRailPage("apps")  -- shows that page; in a task
```

- The options show on the settings page in the order of their calls. The pages show on the rail in the order of their calls.
- A plugin has at most one card. A second `registerMirrorPluginCard` is an error.
- A `choice` option keeps its `value`. A plain string in `choices` is a value and its label.
- A `default` that does not fit the type, the range or the choices is an error at load.

- `plugin.showRailPage("tickets")` shows a rail page of the plugin, as a click on the rail does. It works in a task only. An id that the plugin did not register is an error.
- The page shows in the next frame. If a plugin calls it more than one time in a frame, or also calls `source:open()`, the page of the last `showRailPage` shows.

#### 2.4.1 `plugin.args`

The site, in `host.js`:

```js
const ticket = new URLSearchParams(location.search).get('ticket');
if (ticket) window.ivPluginArgs = {'remote-logs': {ticket}};
```

The plugin:

```lua
plugin.onStart(function()
  local ticket = plugin.args.ticket
  if ticket and not readOnServer(ticket) then  -- of the plugin
    plugin.showRailPage("tickets")             -- the page has the reason
  end
end)
```

- Each value is a string. A name that the site did not give is `nil`.
- The table is there at load, in tasks and in frames. To write to it is an error.
- **Reload**, and the switch of the plugin, give the same arguments again. So `onStart` opens the ticket again, because the reload removed its source.
- On desktop, and in a tab that **New window** opened, the table is empty.

### 2.5 `options`

```lua
options.get("bitrate")                --> 20: the value, or the default
options.set("bitrate", 12)            --> true, or nil and "invalid"
options.onChanged(function(key, value) end)  -- the user changed an option
```

- `get` and `set` take only the keys that the plugin registered. Another key is an error.
- `set` keeps the value and shows it on the settings page. It does not call `onChanged`.
- `onChanged` runs as a task for each change on the settings page, and for **Reset**. One function for each plugin; a second call replaces it. `nil` stops it.

### 2.6 Pages and cards

A page and a card are containers, as a `Column` (section 2.7.4). The app places them, and scrolls a page that is taller than the window.

```lua
page:add(component)                 -- at the end
page:insert(index, component)       -- at index, from 1
page:remove(component)
page:clear()
page:children()                     --> a list of the components, in order
page.id                             -- "apps"
page:isShown()                      --> true while the user sees the page
```

A card has the same calls except `id` and `isShown`. The app builds a card for each mirror's panel, with that mirror's `scrcpyChannel`. A handler of a card sends a key or a touch to the card's mirror through that `scrcpyChannel`.

A card lives while its mirror runs:

- The app calls `build` when the mirror runs and the panel shows the card.
- When the mirror stops, the app cancels each task of the card, releases its fingers and keys, and drops its tree. The panel shows the card's title with the note "Starts with the mirror".
- A task belongs to the card when the card's `build` or one of its handlers started it, or when such a task called `task.spawn`. Only these tasks end with the card.

### 2.7 Components

`ui.<Name>{...}` makes a component. The table has the fields of the component, the common fields, and, for a container, its children in the array part. A component is in one container at a time. To add it to a second one is an error: `remove` it first.

#### 2.7.1 Common to all

| Field | Type | Default |
|---|---|---|
| `enabled` | boolean | `true`. Grey and with no input when `false` |
| `visible` | boolean | `true`. Takes no room when `false` |
| `tooltip` | string | none |
| `width` | number, in UI units | the component's own width. It sets the width of a control, and of a cell in a `Row` |
| `grow` | boolean | `false`. In a `Row`, takes the free width |

```lua
c:setEnabled(on)    c:isEnabled()
c:setVisible(on)    c:isVisible()
c:setTooltip(text)
c:parent()          --> the container, or nil
```

- A component has one userdata: `c:parent() == column` is true.
- A child of a page or a card has no parent: `parent()` gives `nil`.
- A page holds at most 5000 components.

#### 2.7.2 Text and actions

| Component | Fields | Methods | Events |
|---|---|---|---|
| `Text` | `text`, `size` (`"normal"`, `"small"`, `"title"`), `mono`, `color` | `setText`, `getText` | none |
| `Button` | `text`, `icon`, `kind` (`"normal"`, `"main"`; the UI kit has no other kind for now) | `setText` | `onPressed()`, `onReleased()` |
| `IconButton` | `icon`, `text` | `setText` | `onPressed()`, `onReleased()` |
| `ToggleButton` | `text`, `icon`, `value` (boolean) | value API | `onChanged(on)` |

- `color` takes a name of the theme or a user color: `"dim"`, `"red"`, `"teal"`. Never a number.
- Each button, and each part of a knob, acts only through `onPressed` and `onReleased`. There are no short forms for a key or a shell command.

#### 2.7.3 Values

All have the value API: `getValue()`, `setValue(v)`, which gives back the value that it kept, and `onChanged(value)`, which runs only for a change by the user.

| Component | Fields | Value |
|---|---|---|
| `Checkbox` | `text`, `value` | boolean |
| `Switch` | `text`, `value` | boolean |
| `Slider` | `min`, `max`, `step`, `value` (as API 1) | number |
| `TextField` | `value`, `placeholder`, `mono`, `onEdit(text)` | string |
| `Dropdown` | `choices`, `value` | the value of a choice |
| `SegmentedControl` | `choices`, `value` | the value of a choice |

- `choices` has the form of the options: values, or `{ value, label }`. `setChoices(choices)` changes them.
- `TextField` calls `onChanged` when the user presses Enter or leaves the field, as the fields of the logcat settings. `onEdit` runs at each edit, for a live filter.

#### 2.7.4 Containers and layout

| Component | Fields | Methods |
|---|---|---|
| `Column` | `gap` | `add`, `insert`, `remove`, `clear`, `children` |
| `Row` | `gap`, `align` (`"start"`, `"center"`, `"end"`) | the same |
| `Section` | `title`, `icon` | the same, and `setTitle` |
| `GridLayout` | `rows`, `cols`, `title` | `at(row, col, component)`, from 1 |
| `Tabs` | children: `{ title = "...", content = component }` | value API: the index of the tab, from 1 |
| `Spacer` | `size`, or `grow` | none |
| `Divider` | none | none |

#### 2.7.5 Lists and state

| Component | Fields | Methods | Events |
|---|---|---|---|
| `ListRow` | `prefix` (before the text, in the font of the log), `text`, `detail`, `icon`, `mono`, `selected`; children in the array part show at its right | `setText`, `setDetail`, `setSelected`, and the container methods | `onPressed()`, `onDoublePressed()` |
| `Progress` | `value`: from 0 to 1, or `nil` for "busy" | value API | none |

#### 2.7.6 Device and free drawing

| Component | Fields |
|---|---|
| `RotaryControl` | `nudges`, `size`, and `center`, `rotate.cw`, `rotate.ccw`, `nudge`, each a table of `onPressed` and `onReleased`. A `nudge` for all directions gets the direction. The parts act only when the user presses them: the wheel does nothing |
| `Custom` | `width`, `height`, `draw(ui)` in each frame, with the drawing calls of API 1 |

### 2.8 `helper`

A plugin starts a helper with the call of its platform. Each call exists only where it works: on another platform the field is `nil`. A plugin tests `system.platform`, or the field itself: `if helper.spawnWorker then`.

```lua
-- macOS and Windows: a program
local h, reason, message = helper.spawnProcess(program, args, opts)  -- waits
-- The web: a Worker
local h, reason, message = helper.spawnWorker(script, args)          -- waits
```

| Argument | Meaning |
|---|---|
| `program` | `spawnProcess` only. A full path, a path of the plugin's `assets`, or the name of a program on `PATH`. The app finds it in the order below |
| `script` | `spawnWorker` only. A `.js` file of the plugin's `assets` |
| `args` | A list of strings. Optional. A Worker gets them in its first message |
| `opts.cwd` | `spawnProcess` only. The folder where it starts. Default: the plugin's folder (on desktop, the unpacked folder of a pack) |
| `opts.env` | `spawnProcess` only. A table of strings that it adds to the environment |

`spawnProcess` finds `program` in this order. The first step that finds a file starts it:

1. **Full path.** `program` is a full path: on macOS it starts with `/`; on Windows it starts with a drive (`C:\`) or with `\\`. The app uses this file. If it does not exist, the search stops with `"not found"`.
2. **Asset path.** `program` is a path in the plugin's `assets`, such as `bin/record.sh`. The app uses that file of the plugin's folder (on desktop, of the unpacked folder of a pack).
3. **`PATH`.** `program` has no `/` and no `\`, such as `python3`. The app looks in each folder of `PATH`, in its order. On Windows it also tries each end of `PATHEXT`, such as `python3.exe`.

If no step finds a file, the result is `nil`, `"not found"`, and a message that says where the app looked. A path with a `/` that is not in `assets` is never looked for on `PATH`.

The reasons: `"not found"`, `"busy"` (4 helpers of this plugin, or 16 in all), and `"failed"` with the system's message.

`spawnProcess` starts a script by its end: `.sh` with `/bin/sh` (Windows: `sh` on `PATH`), `.ps1` with `powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File` (macOS: `pwsh` on `PATH`). With no interpreter, the result is `"not found"`.

`spawnWorker` starts the script in a Worker, from the bytes of the asset. The first message to the Worker is `{ args, assets }`: `assets` gives a URL for each asset of the plugin, so that the Worker can load a `.wasm` asset. What the Worker writes with `console.error` goes to the plugin log.

Both calls give the same helper object (closes with `<close>`):

```lua
h:write(bytes)            --> true, or nil and "closed"; waits while 16 MB wait to go
h:read(max)               --> bytes, or nil at the end; waits for at least one byte
h:readExactly(n)          --> n bytes, or nil at the end; waits for all n
h:readLine()              --> a line with no "\n", or nil at the end
h:lines()                 -- for line in h:lines() do ... end
h:closeInput()            -- the helper sees the end of its input
h:wait()                  --> the exit code, or nil and the reason
h:kill()                  -- ends the helper, and the programs that a process started
h:running()               --> true until it ends
```

- The app reads and writes bytes only. It never looks at them.
- `readExactly(n)` takes at most 16 MB, the size of the in queue.
- In a Worker, one `write` is one `postMessage` of an `ArrayBuffer`, and each message of the Worker adds its bytes to the in queue. `closeInput` is a `postMessage` of `null`.
- A Worker that calls `close()` ends with the code 0. An error that the Worker does not catch ends it with `nil` and `"failed"`, and goes to the plugin log.
- `require("flatbuffers")` gives the FlatBuffers runtime for Lua. The code that `flatc --lua` makes from the plugin's schemas is in the plugin's `files`.

### 2.9 `system`, `require` and `print`

```lua
system.platform            --> "macos" | "windows" | "web"
system.openUrl(url)        -- a new tab, or the browser of the system: see log source, section 2.3

local schema = require("gen.recorder_generated")  -- the file gen/recorder_generated.lua
local fb = require("flatbuffers")                  -- from the app

print("ready", 3)          -- one line in the plugin log
```

- `require` turns dots into `/` and adds `.lua`. The file must be in `files`. Each file loads once.
- `print` writes its arguments with tabs between them, as Lua's `print`.

### 2.10 `adbDeviceChannel` and `scrcpyChannel`

```lua
-- Over ADB, by the serial of the device bar. No mirror needed.
adbDeviceChannel.ready()                      --> true while the device is there
adbDeviceChannel.shell(command)               -- in order, no answer
adbDeviceChannel.exec(command, { timeout = ms })  --> output, or nil and the reason; waits
adbDeviceChannel.spawn(command)               --> a process with stdout, stderr; waits
adbDeviceChannel.openTunnel("tcp:4723")       --> a socket; waits
adbDeviceChannel.push(asset, path, { mode = "644" })  --> true, or nil and the reason; waits

-- Through the control socket of one mirror.
scrcpyChannel.ready()                         --> true while the mirror runs
scrcpyChannel.key(code, action)               -- "down", "up" or "press"
scrcpyChannel.touch(action, x, y, finger)     -- display pixels; fingers 0 to 9
scrcpyChannel.text(utf8)
```

- The calls, their limits and their results are those of `dev` in API 2. Only the owner changes.
- `adbDeviceChannel` follows the device bar. When the user picks another device, the streams and tunnels of the old one end with `"no device"`.
- Inside a card, the mirror always runs: the card ends when the mirror stops (section 2.6).
- A call of the global `scrcpyChannel` with no running mirror is dropped, as before, and `ready()` is `false`. A stop of the plugin releases its fingers and keys on each mirror.

### 2.11 What stays from API 2

These calls stay as API 2 gave them, with the changes of this table. [The types file](../../../sdk/lua/types/iv-plugin.lua) gives each call:

| Part | Calls | Change |
|---|---|---|
| Tasks | `task.spawn`, `task.sleep`, `task.now`, `t:await`, `t:cancel`, `t:done` | None |
| Device | `dev.*` | Split in `adbDeviceChannel` and `scrcpyChannel` (section 2.10). `connect` is now `openTunnel`. `touch` takes only display pixels. `exec` has no callback |
| Overlay | `overlay.*` | Now `firstMirrorWindowsOverlay.*`, and `secondMirrorWindowsOverlay.*` with the same calls on the second mirror. Each overlay has its own shapes, `onInput`, `onResize` and capture. When a mirror stops, the shapes of its overlay go and its capture ends with `"no device"`; the handlers stay |
| Assets | `assets.read` | None |

### 2.12 An example

The App manager plugin, short. Its manifest:

```toml
name = "app-manager"
title = "App manager"
entry_point = "main.lua"
files = ["main.lua"]
```

Its `main.lua`:

```lua
plugin.registerOption{
  key = "showSystem", type = "boolean", default = false,
  title = "Show system packages",
  description = "List the packages of the system image too.",
}

local list    -- the Column of packages, made by build

local function refresh()
  local flag = options.get("showSystem") and "" or " -3"
  local out, reason = adbDeviceChannel.exec("pm list packages" .. flag, { timeout = 3000 })
  list:clear()
  if not out then
    list:add(ui.Text{ text = "No list: " .. reason, color = "red" })
    return
  end
  for name in out:gmatch("package:(%S+)") do
    list:add(ui.ListRow{ text = name, mono = true,
      ui.Button{ text = "Force stop", onPressed = function()
        adbDeviceChannel.shell("am force-stop " .. name)
      end },
    })
  end
end

plugin.registerRailPage{
  id = "apps", title = "Apps", icon = "package",
  build = function(page)
    list = ui.Column{}
    page:add(ui.Section{ title = "Packages",
      ui.Row{ ui.Spacer{ grow = true },
              ui.Button{ text = "Refresh", icon = "rotate-cw", onPressed = refresh } },
      list,
    })
    refresh()
  end,
}

options.onChanged(function(key)
  if key == "showSystem" and list then refresh() end
end)
```

A helper with frames of FlatBuffers. The frame is the plugin's own convention: `[u32 length, little-endian] [u8 kind] [payload]`, as on the wire of the remote engine.

```lua
local function sendFrame(h, kind, payload)
  return h:write(string.pack("<I4B", #payload, kind) .. payload)
end

local function receiveFrame(h)
  local head = h:readExactly(5)
  if not head then return nil end
  local length, kind = string.unpack("<I4B", head)
  return kind, h:readExactly(length)
end

-- In a task:
local h <close>, reason = helper.spawnProcess("python3", { "bin/recorder.py" })
if not h then print("no helper: " .. reason) return end
sendFrame(h, 1, encodeStart(options.get("output")))  -- encodeStart: the plugin's code over its schema
local kind, payload = receiveFrame(h)
```

## 3. High-level design

This section shows the parts and how they work together.

### 3.1 Blocks

```mermaid
flowchart LR
    subgraph Shell["integrated app (apps/integrated-common)"]
        WP["WindowPlugins<br/>one for each window"]
        Adb["WindowAdbDeviceChannel<br/>serial of the device bar"]
        PO1["PanelOverlay, mirror 1"]
        PO2["PanelOverlay, mirror 2"]
        Catalog["OptionCatalog<br/>Appearance + each plugin"]
    end
    subgraph Integrated["integrated feature"]
        State["IntegratedState<br/>page: app page or plugin page"]
        Rail["Rail"]
        SP["SettingsPage<br/>state, update, view"]
    end
    subgraph Plugin["plugin modules"]
        Host["PluginHost<br/>load, tick, channels"]
        Lua["LuaPlugin<br/>registry, tasks"]
        Tree["Component trees<br/>pages, cards"]
        Painter["ComponentPainter"]
        Panel["ExtensionPanel"]
        Files["AssetSource (port)<br/>the declared files"]
        Packs["PackUnpacker<br/>pack to folder"]
        Helpers["ProcessHelpers,<br/>WorkerHelpers (ports)"]
        Chan["DeviceStream of a helper<br/>bytes"]
    end
    subgraph Mirror["scrcpy feature"]
        Scr["MirrorScrcpyChannel<br/>one for each mirror"]
        Hub["MirrorHub<br/>server, video, control"]
    end
    subgraph Loop["I/O loop"]
        Jobs["AdbDeviceJobsUpdate<br/>shell queue, streams,<br/>tunnels, pushes"]
        HH["HelperHub<br/>process channels"]
        Reactor["ports::Reactor"]
    end
    Store[("kvstorage")]

    WP --> Host --> Lua --> Tree
    Host -- "each pack" --> Packs
    Lua -- "files, require" --> Files
    Lua -- "helper.*" --> Helpers --> Chan
    Helpers -. desktop .- HH --> Reactor
    HH -- "bytes, exit" --> Chan
    WP -- "rail items" --> Rail
    WP -- "parts" --> Catalog --> SP
    SP -- "option changed" --> Catalog --> Store
    Catalog -- "onChanged" --> Host
    State -- "plugin page shown" --> WP --> Painter
    PO1 --> Panel --> Painter
    PO2 --> Panel
    Lua -- "adbDeviceChannel.*" --> Adb --> Jobs --> Reactor
    Lua -- "scrcpyChannel.* of a mirror" --> Scr --> Hub
    PO1 -- "mirror 1" --> Host
```

- **`WindowPlugins`** is the plugins of one window, made by the app. It owns the host, gives the host its channels (one ADB device channel, a scrcpy channel for each mirror), ticks it once in each frame, and gives the rail, the settings page and the panels what they show. It replaces the host that each `PanelOverlay` had.
- **`PluginHost`** loads the plugins, keeps them in order, and runs their tasks within the frame budget. It knows no mirror: only channels and ports.
- **`LuaPlugin`** keeps one plugin's Lua state, its registry (options, rail pages, card), its component trees, its tasks, its helpers and its log.
- **`ComponentPainter`** draws one component tree with the UI kit, and gives back the events of the frame. A page, a card and the extension panel use it.
- **`OptionCatalog`** holds the parts of the settings page: Appearance from the app, and one part for each plugin with options. Each entry knows how to read and write its value.
- **`SettingsPage`** is an MVU feature: its state is the search text and the part in view. It draws the catalog and the plugin list.
- **`WindowAdbDeviceChannel`** sends ADB work for the serial of the device bar to **`AdbDeviceJobsUpdate`**, a feature of the loop. It needs no mirror.
- **`MirrorScrcpyChannel`** sends keys, touches and text to one mirror, as `MirrorPluginDevice` did.
- **`PackUnpacker`** unpacks a pack into a folder of the cache. After that, the host loads it as any folder.
- **`AssetSource`** gives the declared files (`assets`) of a plugin: from its folder, or on the web from the site that offers the plugin.
- **`ProcessHelpers`** (desktop) and **`WorkerHelpers`** (web) start helpers. Each gives a **`DeviceStream`**, the same interface as a stream of the device, which the loop or the page fills and a task empties. On desktop it is a `JobStream` of `adb-device-jobs`, seen through `JobDeviceStream`.

### 3.2 Load

```mermaid
sequenceDiagram
    participant WP as WindowPlugins
    participant H as PluginHost
    participant P as PackUnpacker
    participant L as LuaPlugin
    participant C as OptionCatalog

    WP->>H: reload()
    H->>H: find the plugins: folders with a plugin.toml, and packs
    H->>P: unpack each pack into the cache
    P-->>H: the folder of the pack, or why not
    H->>H: read plugin.toml, parse the manifest, check the name
    H->>H: read each file of files from the folder
    H->>L: load(manifest, files, limits)
    L->>L: run entry_point: register calls fill the registry
    L-->>H: the registry, or the error with file and line
    H-->>WP: generation changed
    WP->>C: the part of each plugin with options
    WP->>WP: rail items: the rail pages of each plugin
```

- A plugin that the user turned off is found and listed, but not loaded.
- The switch of one plugin stops and loads only that plugin, in its place. The tasks of the other plugins go on. **Reload** loads all plugins again.
- On the web, the page fetches the plugins of `window.ivPlugins` before the app starts, and writes them in its file system: a folder URL as a folder (its `plugin.toml` and its `files`), a pack URL as a pack. So the load is the same on desktop and on the web.
- A pack that does not unpack shows in the plugin list as a broken plugin, named by its file name, with the reason.
- A reload stops all plugins first: their tasks end, their helpers end, and what they hold down on the device goes up.

### 3.3 A rail page

```mermaid
sequenceDiagram
    actor U as User
    participant R as Rail
    participant I as IntegratedUpdate
    participant WP as WindowPlugins
    participant L as LuaPlugin
    participant P as ComponentPainter

    U->>R: click on "Apps"
    R->>I: PagePicked{plugin page "app-manager"/"apps"}
    I->>I: page = that plugin page
    WP->>L: show(page "apps"): first time, so build(page) starts as a task
    L->>L: build adds components to the page tree
    loop each frame
        WP->>P: draw(page tree)
        P-->>WP: events: "Refresh" pressed
        WP->>L: run onPressed() as a task
    end
```

- `onShow` and `onHide` run as tasks when the page shown changes.
- When a reload takes a page away, `IntegratedUpdate` shows the Integrated page.

### 3.4 A card on each mirror

- Each `PanelOverlay` has its own `ExtensionPanel`, for its mirror. The panel asks the host for the card of each plugin on that mirror.
- The host builds a card for a mirror when the mirror runs and the panel shows the card. `build` gets the `scrcpyChannel` of that mirror. So each mirror has its own tree, and its handlers use its own channel.
- When the mirror stops, the host ends the card: it cancels the card's tasks, releases its fingers and keys, and drops the tree. The next start of the mirror builds it again. A reload ends all cards too.
- Each mirror has its overlay: the host keeps an `OverlayScene`, the mouse path and the last display size for each `MirrorSlot`. `PanelOverlay` paints the scene of its mirror and gives it the mouse. A card that draws picks the global of its mirror, for example `channel == scrcpyChannel and firstMirrorWindowsOverlay or secondMirrorWindowsOverlay`.
- When a mirror stops, the shapes of its overlay go and its capture ends. A new display size of a mirror clears the shapes of its overlay and calls `onResize` of that overlay. The other overlay does not change.

### 3.5 An option changes

```mermaid
sequenceDiagram
    actor U as User
    participant V as SettingsPageView
    participant U2 as SettingsPageUpdate
    participant C as OptionCatalog
    participant K as kvstorage
    participant L as LuaPlugin

    U->>V: types 12 in "Video bit rate", presses Enter
    V->>U2: OptionEdited{part "recorder", key "bitrate", value "12"}
    U2->>U2: check the value against the spec
    U2-->>C: WriteOption (a command)
    C->>K: plugins.options.recorder.bitrate = 12
    C->>L: optionChanged("bitrate", 12): onChanged starts as a task
```

- A value that does not fit the spec stays in the field, with a red border and the reason. It is not kept.
- A value at its default is not kept: the key goes from the section, so the section holds only the values that are not at their default.
- **Reset** removes the key from the section, so the default shows again, and calls `onChanged` with the default.
- `options.set` from Lua writes through the same catalog entry, but does not call `onChanged`.
- The Appearance part reads and writes the theme through the menu bar's state, so the menu bar and the settings page always agree.

### 3.6 A helper on desktop

```mermaid
sequenceDiagram
    participant T as Task
    participant PH as ProcessHelpers
    participant HH as HelperHub (loop)
    participant R as Reactor
    participant Ch as DeviceStream (JobStream)
    participant Log as Plugin log

    T->>PH: spawnProcess(program, args)
    PH->>PH: find program: full path, asset, PATH
    PH->>HH: HelperStart{program, args, folder, env}
    T->>Ch: wait for open
    HH->>R: open a process channel: stdin, stdout, stderr apart, own group
    R-->>HH: Opened
    HH-->>Ch: open
    T->>Ch: write(bytes): into the out queue
    HH->>R: Send the bytes
    R-->>HH: Received (stdout)
    HH->>Ch: bytes into the in queue
    T->>Ch: readExactly(n): n bytes
    R-->>HH: Received (stderr)
    HH->>Ch: bytes into the error queue
    Ch->>Log: one line for each line, at each tick
    R-->>HH: Closed{exit code}
    HH-->>Ch: ended, with the code
```

- Bytes cross threads only in the `JobStream`, under its lock, as for the streams of the device.
- `PH` finds the program on the UI thread, in `helper.spawnProcess`. `HelperHub` is the port `ProcessHelpers`: it posts `HelperStart` to `HelperProcessesUpdate`, the loop's feature.
- When the in queue holds 16 MB, the hub stops reading the channel until the task takes some. The helper then waits on its own output. No byte is lost.
- `kill`, a stop of the plugin, a reload and the end of the window close the channel. The reactor ends the process group (macOS) or the job (Windows), so a script's children end too.

### 3.7 A helper on the web

- `WorkerHelpers` makes a Worker from the bytes of the script, through `BrowserWorker.js`. All of it runs on the main thread, as the rest of the page's I/O. `BrowserWorkerHelpers` (apps/web-common) is the port: each Worker fills a `JobStream`, as a process does on desktop.
- `helper.spawnWorker` reads the script through the plugin's asset source, then gives its bytes to the port. The page puts one line before the script: it sends `console.error` and `close()` to the app as messages of their own.
- The first message to the Worker is `{ args, assets }`. For a plugin from a site, each asset has its URL. A plugin of the app's own files, or of a pack, gives no URLs: its Worker gets its data in messages.
- A message from the Worker goes straight into the stream of the helper. A `console.error` of the Worker comes as a message of its own, which goes to the plugin log.
- A Worker that ends itself, or fails, ends the channel. `kill` calls `terminate()`.

### 3.8 Packs

- `PackUnpacker` unpacks a pack into `<cache>/<name>-<hash of the pack's full path>/`. Two packs of the same name in two folders do not share a folder.
- **Desktop:** the cache is `plugin-cache` in the app's settings folder. **Web:** the cache is `/plugin-cache` in the page's file system (in memory, for this visit).
- A stamp file in the folder keeps the version of the unpack, and the pack's size and time. A pack with the same stamp is not unpacked again.
- A file that has a run bit in the zip gets it in the folder, so that a helper also runs from a pack. No other part of the mode comes from the zip. A zip that was made on Windows has no run bits: make a pack with a native helper for macOS on macOS.
- The unpack writes into `<folder>.partial`, then puts the stamp, then renames it. An unpack that stops halfway leaves no folder with a stamp.
- After that, the plugin is a folder: the load, `require`, `assets` and `spawnProcess` are the same as for a folder.
- Each entry is checked before a byte is written. An empty part, `.`, `..`, a full path, a drive (`:`), a `\`, a link or an encrypted entry refuses the whole pack. `plugin.toml` must be at the top. A pack holds at most 4096 files and 256 MB unpacked.
- A window with no cache loads no packs.

### 3.9 Threads

- All Lua runs on the UI thread, inside the frame, as before.
- On desktop the `HelperHub` runs on the I/O loop thread. It touches only the channels and the reactor.
- On the web the I/O loop, the Workers' messages and Lua all run on the main thread.

## 4. Low-level design

This section gives the modules, the classes and the main interfaces.

### 4.1 Modules

| Module | New or changed | What it holds |
|---|---|---|
| `options` | new | `OptionSpec`, `OptionValue`, `OptionRules` (check and parse a value), `OptionCatalog`, `OptionSearch`. Pure: no UI, no Lua |
| `settings-page/app`, `settings-page/ui` | new | The MVU feature of the settings page, and its view with the UI kit |
| `plugin/core` | changed | The component tree with all kinds, the registry (`OptionSpec` list, `RailPageSpec` list, `CardSpec`), `MirrorSlot`, the ports `AdbDeviceChannel` and `ScrcpyChannel` (in place of `PluginDevice`), `AssetSource`, `ProcessHelpers`, `WorkerHelpers`, `ProgramSearch`, `PluginLog`, the port `OptionStore` (the values of the options of each plugin) |
| `plugin/lua` | changed | One API: the bindings of `plugin`, `options`, the components, `helper`, `system`, `require`. API 1 code goes |
| `plugin/ui` | changed | `ComponentPainter` and `RailPageView` for the pages. `ExtensionPanel` takes the host and a mirror slot, and keeps its own painter for the cards, for now |
| `plugin/host` | changed | `PluginHost` for a window, `FolderAssetSource`, `PackUnpacker` (with miniz), `KvOptionStore` (`OptionStore` on kvstorage), `PluginListSettings` (the off list) |
| `plugin/helper` | new | `HelperHub` (the port `ProcessHelpers` on desktop), `HelperProcessesUpdate` (the loop's feature that runs the process channels), `JobDeviceStream`. Uses `JobStream` of `adb-device-jobs` |
| `adb-device-jobs` | new | `AdbDeviceJobsUpdate` and its hub: the shell queue, the streams, the tunnels and the pushes, by serial, taken out of `MirrorHubUpdate` |
| `scrcpy/mirror`, `scrcpy/app` | changed | The hub keeps only the mirror. `MirrorScrcpyChannel` replaces `MirrorPluginDevice` |
| `ui-kit` | changed | `Switch` (new). `Divider`, `Section` and `Slider` of a page are drawn by `ComponentPainter` for now |
| `ports` | changed | `Process` gets a folder, an environment, error output apart, and a group end |
| `integrated/app`, `integrated/ui` | changed | `PAGE_SETTINGS`, `PAGE_PLUGIN` with its `PluginPageRef`, rail items, the More item |
| `platform` | changed | The process changes in `PollReactor` (POSIX and Windows). `BrowserWorker.js` and `WorkerHelpers` on the web |
| `apps/integrated-common` | changed | `WindowPlugins`, `WindowAdbDeviceChannel`, the Appearance part of the catalog. `PanelOverlay` keeps only its panel and overlay |

### 4.2 Classes

```mermaid
classDiagram
    class WindowPlugins {
        +tick(TickInput)
        +railPages() vector~RailPage~
        +showPage(optional PluginPageRef)
        +drawPage(PluginPageRef, Look)
        +catalogParts() vector~OptionPart~
        +pluginRows() vector~PluginRow~
        +setOff(name, off)
        +reload()
    }
    class PluginHost {
        +setAdbDeviceChannel(AdbDeviceChannel*)
        +setScrcpyChannel(MirrorSlot, ScrcpyChannel*)
        +reload()
        +setOff(name, off)
        +tick(TickInput)
        +pointer(MirrorSlot, PointerEvent, shortest) bool
        +scene(MirrorSlot) OverlayScene
        +plugins() span~LuaPlugin~
        +generation() uint64
    }
    class LuaPlugin {
        +registry() Registry
        +pageTree(id) Component*
        +cardTree(MirrorSlot) Component*
        +handle(ComponentEvent)
        +option(key) OptionValue
        +setOption(key, OptionValue) bool
        +optionChanged(key, OptionValue)
        +log() PluginLog
        +stop()
    }
    class Registry {
        +options vector~OptionSpec~
        +railPages vector~RailPageSpec~
        +card optional~CardSpec~
    }
    class ComponentPainter {
        +draw(Component, Look, bool enabled) vector~ComponentEvent~
    }
    class AssetSource {
        <<port>>
        +open(folder, path) shared_ptr~AssetJob~
    }
    class PackUnpacker {
        +unpack(pack, cache, limits)$ expected~path~
    }
    class ProcessHelpers {
        <<port>>
        +spawn(ProcessRequest) shared_ptr~DeviceStream~
    }
    class WorkerHelpers {
        <<port>>
        +spawn(WorkerRequest) shared_ptr~DeviceStream~
    }
    class DeviceStream {
        <<port>>
        +phase() StreamPhase
        +write(bytes)
        +take(channel, most) string
        +takeLine(channel) optional~string~
        +exitCode() optional~int~
        +close()
    }
    class OptionCatalog {
        +parts() span~OptionPart~
        +write(OptionId, OptionValue) expected
        +reset(OptionId)
    }
    class HelperHub {
        +spawn(ProcessRequest) shared_ptr~DeviceStream~
    }
    WindowPlugins --> PluginHost
    WindowPlugins --> OptionCatalog
    WindowPlugins --> ComponentPainter
    PluginHost --> LuaPlugin
    PluginHost --> AssetSource
    PluginHost --> PackUnpacker
    LuaPlugin --> Registry
    LuaPlugin --> ProcessHelpers
    LuaPlugin --> WorkerHelpers
    ProcessHelpers --> DeviceStream
    WorkerHelpers --> DeviceStream
    HelperHub ..|> ProcessHelpers
```

### 4.3 Device channels

```cpp
// Over ADB, by the serial of the window's device. Calls come on the UI thread
// and return at once; answers come in a later frame.
class AdbDeviceChannel {
 public:
  virtual bool ready() const = 0;
  virtual void shell(std::string i_command) = 0;
  virtual uint64_t exec(std::string i_command,
                        std::chrono::milliseconds i_time) = 0;
  virtual std::vector<ExecDone> takeExecDone() = 0;
  virtual std::shared_ptr<DeviceStream> spawn(std::string i_command) = 0;
  virtual std::shared_ptr<DeviceStream> openTunnel(std::string i_address) = 0;
  virtual std::shared_ptr<DeviceJob> push(
      std::shared_ptr<const base::ByteSource> i_data, std::string i_path,
      uint32_t i_mode) = 0;
};

// Input through the control socket of one mirror.
class ScrcpyChannel {
 public:
  virtual bool ready() const = 0;
  virtual void key(KeyAction i_action, uint32_t i_code) = 0;
  virtual void touch(TouchAction i_action, float i_x, float i_y,
                     uint64_t i_pointer) = 0;
  virtual void text(std::string i_utf8) = 0;
};

enum MirrorSlot : uint8_t {
  MIRROR_SLOT_FIRST = 0,   // the global scrcpyChannel
  MIRROR_SLOT_SECOND,
  MIRROR_SLOT_MAX,
};

class PluginHost {
 public:
  // None: the calls get "no device", or are dropped, as before.
  void setAdbDeviceChannel(AdbDeviceChannel* o_channel);
  void setScrcpyChannel(MirrorSlot i_slot, ScrcpyChannel* o_channel);
  // The mouse on the picture of a mirror, and the overlay of that mirror.
  bool pointer(MirrorSlot i_slot, const PointerEvent& i_event,
               float i_shortest);
  OverlayScene& scene(MirrorSlot i_slot);
};
```

- Lua's `scrcpyChannel` tables hold their mirror slot. The global holds the first; a card's `build` gets the table of its mirror.
- The two overlay globals have the same C functions, with the mirror slot as their upvalue. A capture keeps its slot, so `cap:next()` and the wait of a selection find the scene of their mirror.
- Each task has an owner: the plugin, or the card of one mirror. `task.spawn` gives the new task the owner of the task that called it. `PluginHost::mirrorStopped(slot)` cancels the tasks whose owner is that mirror's card, then drops the card.
- The fingers and keys of a plugin are kept for each mirror. A stop releases them on each mirror.
- `AdbDeviceJobsUpdate` keeps the rules of the shell queue, the streams (1 MB each way, 16 in all) and the pushes that the mirror hub had. The window's channel gives it the serial of the device bar with each request. When the serial changes, the jobs of the old serial end with `"no device"`.

### 4.4 The component tree

```cpp
// One node. A container keeps its children; any node can have handlers.
struct Component {
  std::variant<IconButton, RotaryControl, GridLayout, Custom, Slider, Text,
               Button, ToggleButton, Checkbox, Switch, TextField, Dropdown,
               SegmentedControl, ListRow, Progress, Divider, Spacer, Column,
               Row, Section, Tabs> node;
  Common common;              // enabled, visible, tooltip, width, grow
  bool placed = false;        // in a container, a page or a card
  std::vector<std::shared_ptr<Component>> children;  // containers only
  std::weak_ptr<Component> parent;  // empty in a page, a card or no place
};

// Which kinds go where, for now, and the handler of an event.
class ComponentKinds {
 public:
  static bool isFlow(ComponentKind i_kind);       // a page takes it
  static bool isCard(ComponentKind i_kind);       // a card takes it
  static bool isContainer(ComponentKind i_kind);
  static std::optional<FunctionRef> handlerOf(const Component& i_component,
                                              ComponentEventKind i_event);
};

// What the user did in one frame, for the host to run after the paint.
struct ComponentEvent {
  std::shared_ptr<Component> component;
  ComponentEventKind kind;   // PRESSED, RELEASED, CHANGED, EDITED
  ComponentValue value;      // none, bool, int64_t, double or string
};

class ComponentPainter {
 public:
  // Draws the tree in the current Dear ImGui area. Each value that the user
  // changed is in the tree already; the events say which handlers to run.
  static std::vector<ComponentEvent> draw(const Component& i_root,
                                          const ui::Look& i_look,
                                          bool i_enabled,
                                          ComponentPainterMemory& o_memory);
};
```

- `ComponentPainterMemory` keeps the text of a `TextField` while the user edits it, and the height of each node of a `Row`, to align it.
- A `Row` whose children do not grow puts them one after another. A `Row` with a child that grows is a table of one row, so the child takes the free width.
- `RailPageView` draws the title of a page and its tree, then gives the events to `LuaPlugin::handle`.
- A handler never runs inside the paint. The host runs the events after the paint, as tasks, so a handler can change the tree with no harm to the paint.
- A Lua userdata holds a `shared_ptr` to its node. A node that Lua no longer holds and no tree holds goes away.

### 4.5 Options

```cpp
struct OptionSpec {
  std::string key, title, description;
  OptionKind kind;                       // BOOLEAN, INTEGER, NUMBER, STRING, CHOICE
  OptionValue fallback;                  // the default
  std::optional<double> min, max;
  std::vector<OptionChoice> choices;     // value and label
};

using OptionValue = std::variant<bool, int64_t, double, std::string>;

// One part of the settings page: Appearance, or one plugin.
struct OptionPart {
  std::string id;      // "appearance", or the plugin's name
  std::string title;   // "Appearance", or the plugin's title
  std::vector<OptionEntry> entries;
};

struct OptionId {    // which option
  std::string part;  // the id of its part
  std::string key;
};

struct OptionEntry {
  OptionSpec spec;
  std::function<OptionValue()> read;              // the value now
  std::function<std::expected<void, std::string>(const OptionValue&)> write;
                                                   // keep it, or the reason
  std::function<void()> reset;                     // back to the default
};

class OptionRules {
 public:
  // The text of a field, as a value of the spec, or the reason it does not fit.
  // A boolean takes "true" and "false"; a choice takes one of its values.
  static std::expected<OptionValue, std::string> parse(const OptionSpec& i_spec,
                                                       std::string_view i_text);
  // The value in the kind of the spec, or the reason that it does not fit. An
  // integer for a number becomes a double.
  static std::expected<OptionValue, std::string> check(
      const OptionSpec& i_spec, const OptionValue& i_value);
  // Whether a spec is good (its key, its range, its choices, its default), or
  // the reason. registerOption gives the reason as a Lua error.
  static std::expected<void, std::string> checkSpec(const OptionSpec& i_spec);
  // The value as a field shows it.
  static std::string text(const OptionValue& i_value);
};
```

- A plugin's entries read and write `plugins.options.<name>` in kvstorage, through the port `OptionStore` that the host gives to each plugin. Lua cannot reach kvstorage. A value that does not fit when it is read gives the default.
- A number is not a number when it is NaN or infinite. A string is at most 1024 bytes.
- The Appearance entry reads and writes the theme of the menu bar's state, which `ThemeSettings` keeps.

The settings page is an MVU feature:

```cpp
struct RefusedText {
  std::string text;    // as the user typed it
  std::string reason;  // shown under the field
};

struct SettingsPageState {
  std::string search;
  std::optional<std::string> logOpen;  // the plugin whose log is open
  std::map<OptionId, RefusedText> refused;  // the red fields
};

// OptionEdited carries the spec, and the update parses the text with it. The
// check box and the drop-down send their value as text too.
using SettingsPageMsg = std::variant<SearchEdited, OptionEdited, OptionReset,
    PluginSwitched, PluginsReloaded, LogToggled>;

using SettingsPageCmd = std::variant<WriteOption, ResetOption, SwitchPlugin,
    ReloadPlugins>;
```

The view gets the parts and the plugin rows for each frame from `WindowPlugins`. It keeps no copy.

Some work is only in the view, as ImGui keeps it: a click in the tree marks its part and scrolls the list to it, a later scroll of the list marks the part at the top of the list, and a field that has the keyboard keeps its text until Enter or a click outside it.

### 4.6 The page of a plugin in the shell

```cpp
enum Page : uint8_t {
  PAGE_INTEGRATED, PAGE_LOGCAT, PAGE_SETTINGS, PAGE_PLUGIN, PAGE_MAX
};

struct PluginPageRef {
  std::string plugin;   // its name
  std::string id;       // the id of its rail page
};

struct IntegratedState {
  Page page;
  PluginPageRef pluginPage;   // while page is PAGE_PLUGIN
  // ...
};

struct RailPage {          // from WindowPlugins, in the order of the rail
  std::string icon, title;
  PluginPageRef page;
};
```

- `Rail::draw` gets the rail items. It shows as many as fit over the gear, and puts the rest in **More**.
- Ctrl+, (⌘, on macOS, as in VSCode) shows the settings page. The View menu is off on it.
- `PluginPagePicked{ref}` shows a page of a plugin. `PAGE_PLUGIN` with a field, not a variant of pages: the shell compares the page in many places, and they stay as they are.
- `WindowPlugins::showPage` runs once in each frame with the page shown: the first show of a page runs its `build`, and a change runs `onHide` and `onShow`.
- `IntegratedUpdate` takes `PluginPagesChanged{refs}` after a reload. If the page shown is gone, the Integrated page shows.

### 4.7 Files of a plugin

```cpp
// Where the declared files (assets) of plugins come from. Does not wait.
class AssetSource {
 public:
  virtual std::shared_ptr<AssetJob> open(const std::filesystem::path& i_folder,
                                         const std::string& i_path) = 0;
};

// Unpacks a pack into a folder of its own, which the host loads as a folder.
class PackUnpacker {
 public:
  static std::expected<std::filesystem::path, base::Error> unpack(
      const std::filesystem::path& i_pack, const std::filesystem::path& i_cache,
      const PackLimits& i_limits = {});
};
```

| Source | Where | Reads |
|---|---|---|
| `FolderAssetSource` | The plugin's folder (on desktop; and on the web for the app's own plugins and for packs) | At once |
| `FetchAssetSource` (apps/web-common) | The folder URL of a plugin of `window.ivPlugins` | A fetch on first use |

- The manifest and the Lua files (`files`) always come from the folder. On the web, the page wrote them there before the app started.
- `require` reads only from the files that the load read.
- A Worker gets the URL of each asset only for a plugin from a site.

### 4.8 Helpers

```cpp
struct ProcessRequest {
  std::filesystem::path program;      // found already: full, asset or PATH
  std::vector<std::string> args;
  std::filesystem::path folder;
  std::vector<std::pair<std::string, std::string>> environment;
};

struct WorkerRequest {
  std::string script;                 // the asset's path
  std::string bytes;                  // the script
  std::vector<std::string> args;
  std::string folder;                 // the plugin's folder
  std::vector<std::string> assets;    // the page gives each one a URL
};

class ProcessHelpers {   // desktop
 public:
  virtual std::shared_ptr<DeviceStream> spawn(ProcessRequest i_request) = 0;
};

class WorkerHelpers {    // the web
 public:
  virtual std::shared_ptr<DeviceStream> spawn(WorkerRequest i_request) = 0;
};
```

- The host gets one of them, or none. The binding of `helper` makes only the call whose port is there.
- The stream of a helper is shared by the task and the hub. On desktop it is a `JobStream` with limits of 16 MB each way: its lock guards the output, the error output, the bytes to send, the state and the exit code. The helper object of Lua reads it as a `DeviceStream`: the output on `STREAM_CHANNEL_STDOUT`, the errors on `STREAM_CHANNEL_STDERR`.
- `ProgramSearch` finds the program: a full path, an asset, then `PATH` (with `PATHEXT` on Windows). It is pure: the tests give it the folders. A `.sh` starts with `/bin/sh` on macOS, and with `sh` from `PATH` on Windows. A `.ps1` starts with `powershell` from `PATH` on Windows (with `PATHEXT`), and with `pwsh` from `PATH` on macOS. With no interpreter, the result is `"not found"`.
- The error lines of each helper go to the plugin log at each tick, as warnings that start with `helper: `.
- `plugin/helper` uses `JobStream` of `adb-device-jobs`. A move of `JobStream` to a module of its own is a later choice.
- The hub ends each channel of a plugin when the plugin stops.

The process channel of the reactor gets four changes:

| Change | macOS | Windows |
|---|---|---|
| A folder to start in | `posix_spawn_file_actions_addchdir_np` | `lpCurrentDirectory` |
| An environment | the app's environment with the plugin's pairs | the same, as a block |
| Error output apart | a second pipe; `Received` says which output | a second pipe |
| End the children too | `POSIX_SPAWN_SETPGROUP`, then `killpg` | a job object with "kill on close" |

### 4.9 What the app keeps

| Section | Keys |
|---|---|
| `plugins.list` | `off`: the names of the plugins that the user turned off |
| `plugins.options.<name>` | The options of one plugin that are not at their default |
| `plugins.panel`, `plugins.panel-2` | As before: the mode and the plugins of each mirror's panel |
| `ui.theme` | As before: the Appearance part reads and writes it |

### 4.10 The sandbox

- The libraries stay as in API 2: no `io`, `os`, `package`, `debug` or `coroutine`.
- `require` is the app's own: it turns the name into a path, checks that `files` has it, and runs it once.
- `require("flatbuffers")` loads the FlatBuffers Lua runtime that the app holds, from the FlatBuffers release that the build already fetches.
- `print` goes to the plugin log, not to the app's log.

### 4.11 Editor support

`sdk/lua/types/iv-plugin.lua` describes the one API. `scripts/generate_plugin_types.py` still makes the names of keys and icons.

### 4.12 A page that a plugin shows

```mermaid
sequenceDiagram
  participant L as LuaPlugin
  participant W as WindowPlugins
  participant S as Shell of the window
  L->>L: plugin.showRailPage(id), in a task
  Note over L,S: after the tick of the plugins, in the same frame
  S->>W: takeWantedPage()
  W->>L: the page that it wants, once
  W-->>S: PluginPageRef, or none
  S->>S: PluginPagePicked, as a click on the rail
```

- The shell already has the message `PluginPagePicked`. So the update of the shell does not change, and the page builds and gets `onShow` as it does after a click.
- The shell sends `PluginPagesChanged` first. So a page of a plugin that loaded in this frame is in its list.
- The three places that run a shell ask for the page: `LogcatShell`, and the `Main` of the integrated app on desktop and on the web.
- A stop or a reload of the plugin drops a page that it wanted.

### 4.13 Plugins from other places

`IV_EXTRA_PLUGINS` of `cmake/BundledPlugins.cmake` now also adds its folders to `IV_LOGCAT_PLUGIN_FOLDERS`. So the logcat apps ship them too, on desktop and on the web. The list `IV_LOGCAT_APP_PLUGINS` still decides only for the plugins of `assets/plugins`.

### 4.14 Arguments

```mermaid
sequenceDiagram
  participant S as host.js
  participant J as UserPlugins.js
  participant F as File system of the page
  participant W as WebApp, integrated Main
  participant H as PluginHost
  participant L as LuaPlugin
  S->>S: window.ivPluginArgs
  J->>J: check the names, the types and the sizes
  J->>F: /plugin-args/remote-logs/ticket
  W->>H: the folder /plugin-args, or none for a fork
  H->>H: loadOne: PluginArguments::read(folder, name)
  H->>L: load, with PluginPlace::arguments
  L->>L: plugin.args
```

```cpp
// The arguments that the page gave to a plugin: a file for each, in the folder
// with the name of the plugin. The name of the file is the name of the
// argument, and its content is the value.
class PluginArguments {
 public:
  using Values = std::map<std::string, std::string>;
  // None if the folder is empty or is not there.
  static Values read(const std::filesystem::path& i_folder,
                     std::string_view i_plugin);
};
```

| Part | Change |
|---|---|
| `apps/web-common/UserPlugins.js` | Writes the files before `main`, next to the plugins, also if the site adds no plugin |
| `modules/plugin/host` | `PluginArguments`. `PluginHost` gets the folder of the arguments in `HostFolders`, beside the folder of the packs, and reads it at each load of a plugin. An empty path: no arguments |
| `modules/plugin/lua` | `PluginPlace::arguments`, and the read-only table `plugin.args` |
| `WindowPlugins`, `WebApp`, `Main` of the integrated page | Pass the folder on. Both pages know before the load of the plugins if they are a fork |

- Files need no parser and no new call between JavaScript and C++. The plugins of a site use the same path.
- The name of a plugin follows the rule of the manifest. The name of an argument has letters, digits, `-` and `_`, at most 64.
- A plugin can have 32 arguments, of 4096 bytes each.
- `UserPlugins.js` skips an argument that breaks a rule or is not a string, and says so in the console. It does not change a number to text. The message has the name, and never the value.
- The app does not know if a plugin exists for a name. A name with no plugin does nothing.

## 5. Tests

This section lists what the tests check.

| Part | Checks |
|---|---|
| Manifest | Each field; `name` rules; `files` and `assets` with folders; a path with `..` is refused; no `api` field |
| Load | Register calls fill the registry; an unknown key, a wrong type, a twice-used key or id is an error with the line; a call in the wrong place is an error; an off plugin is not loaded but is listed; the switch of one plugin keeps the tasks of the others |
| Overlays | Each global draws on the overlay of its mirror only; each mirror calls the `onInput` and `onResize` of its own global; a capture of one overlay takes the input of its mirror only; a stop of a mirror clears its shapes and ends its capture, and the other overlay keeps its shapes; `mirrorOverlay` is gone |
| Channels | `adbDeviceChannel` runs `exec` with no mirror; a change of device ends its streams with `"no device"`; a card's `scrcpyChannel` reaches its own mirror; the global reaches the first; a mirror's stop cancels its card's tasks (and the tasks they spawned) and no other task; the next start builds the card again |
| Components | Each kind from Lua to the tree and back; `setValue` calls no handler; a user change calls `onChanged` once; a node in two containers is an error; indexes from 1 |
| Painter | Events come after the paint; a disabled tree gives no events; a Gallery page shows each kind (by-hand and screenshot check) |
| Options | `OptionRules` for each kind and range; a stored value that does not fit gives the default; Reset removes the key; a value at its default is not kept; `options.set` does not call `onChanged`; the search finds by title, description and key |
| Settings page | The MVU update for each message; a refused field keeps its text and its reason, and a good value clears them; Appearance and the menu bar show the same theme |
| Rail | Plugin pages in order; More when they do not fit; a page that a reload takes away shows the Integrated page |
| Files | A pack and a folder of the same plugin give the same result; a pack with `..`, a full path, a drive or a link is refused; a pack with no top `plugin.toml`, or over the limits, is refused; the unpack runs again only when the pack changes; two packs of one name stay apart |
| Helpers | The search order of `spawnProcess`; bytes with a test helper, and frames made in Lua with `string.pack`; `readExactly` across many pieces; error output goes to the log and never into the output; 16 MB stops the reads and no byte is lost; `kill` ends a script's child; a stop of the plugin ends its helpers |
| Web | A Worker in bytes, and frames made in Lua; `console.error` to the log; a Worker that fails ends the channel (by-hand check in the browser) |
| Arguments | `plugin.args` has the values of its own plugin only; an empty table with no folder; a write is an error; a reload and a switch give them again; a pack and a plugin of the app get them by name. `UserPlugins.js` in Node: a bad name, a number and a long value are skipped, and the message has no value |
| A page that a plugin shows | The page shows after the call, builds once and gets `onShow`; the last call of a frame wins; an unknown id, and a call at load or in a frame, are errors; a reload drops it. A build with `IV_EXTRA_PLUGINS` ships the plugin with both apps |
| The plugins that ship with the app | AAOS, Navigation and Pointer work on each mirror, with the one API |
