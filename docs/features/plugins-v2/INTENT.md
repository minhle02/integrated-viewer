# Plugins, API 2: intent

> The [plugin platform](../plugin-platform/INTENT.md) replaces the API of this file with one API. Read this file for the history of tasks, the overlay, streams and assets. Where the two differ, the plugin platform is correct.

This file says what plugin API 2 gives to the people who write plugins, and to the user. API 1 is in [plugins/INTENT.md](../plugins/INTENT.md). Everything there stays true, except where this file says otherwise.

API 2 turns plugins from a panel of buttons into a small framework. A plugin can run steps in order and wait between them, draw over the picture of the device and take input there, keep long connections to the device, and use files of its own. Examples that the framework must make possible:

- Hold a finger on a point for 3 s while the user touches other points with the mouse, to test multi-touch.
- Show where the mouse is on the device screen, in pixels of the device.
- Read the output of `getevent` or `logcat` as it comes, and react to it.
- Talk to a server on the device over a port, such as the UiAutomator2 server of Appium.
- Push a file that the plugin carries, such as an APK, to the device.

Later work builds on it: computer vision on the picture, and scripts that an AI writes and runs to check a result. This file does not cover them (section 7).

These words have one meaning in the plugin documents:

| Term | Meaning |
|---|---|
| task | One run of a Lua function that can wait. A plugin can have many tasks at once. They take turns on the UI thread |
| wait | A task stops at a call, such as `task.sleep`, and continues later from the same place. The app keeps running meanwhile |
| handler | A function of the plugin that the app calls for an event, such as `onPressed` or `onChanged` |
| scheduler | The part of the app that continues each task when the thing that it waits for is there |
| frame budget | The time in each frame that the tasks of all plugins can use together |
| overlay | A transparent area over the picture of the device, as large as the picture. All plugins draw on it |
| watch | A plugin sees the input on the picture. The device still gets it |
| capture | One plugin takes the input on the picture for a time. The device gets none of it |
| selection | The user drags a rectangle, or clicks a point, on the picture for a plugin |
| display pixel | A pixel of the device's display, in its current rotation. The picture can have fewer pixels than the display |
| stream | A connection to the device that stays open: a command that runs (`dev.spawn`) or a port (`dev.connect`) |
| asset | A file in the plugin's folder that the plugin declares in `plugin.toml`, and reads or pushes to the device |

## 1. Tasks and waits

This section lists what a plugin can do with tasks.

- Each handler runs as a task. So a handler can wait: `onPressed` can touch, wait 3 s, and release.
- A handler that does not wait runs to its end at once, in the same frame as the press, as in API 1. Nothing is slower.
- A handler that waits does not block the next one. `onReleased` runs when the user releases the button, also while `onPressed` still waits.
- A button stays lit while the task of its `onPressed` waits. A second press of a lit button ends that task. So a handler that loops, such as one that selects regions again and again, is turned on and off with its button.
- `task.spawn(f, ...)` starts a task of the plugin's own. The task starts in the same frame or the next one. It gives a handle:
  - `t:await()` waits for the task to end, and gives what its function returned.
  - `t:cancel()` ends the task.
  - `t:done()` tells if the task ended.
- `task.sleep(ms)` waits for a time.
- `task.now()` gives a time in milliseconds, to measure. It only goes up.
- Calls that wait look like plain calls. There is no `async` or `await` word in the function. A helper function that calls `task.sleep` can wait too, when a task calls it.
- These calls wait in a task: `task.sleep`, `t:await`, `dev.exec`, `dev.spawn`, `dev.connect`, the reads and writes of a stream, `dev.push`, `assets.read`, `overlay.capture`, `cap:next`, `overlay.selectRegion` and `overlay.selectPoint`. Outside a task, such as in the `draw` of a `Custom`, they are an error.
- Tasks keep running while the extension panel is hidden.
- Tasks keep running when the mirror stops. A key, touch or text is then dropped, as in API 1, and a call that waits for the device gives `nil` and `"no device"`. `dev.ready()` tells if a mirror runs.
- A reload ends all tasks of all plugins.
- A task can stop in the middle of its code when it runs long (section 1.1). So code that must not mix with other tasks must not run long.

### 1.1 Long tasks

- The tasks of all plugins share a frame budget of 4 ms. A task that runs past the budget stops for this frame and continues in the next one. The picture and the UI stay smooth.
- A task that runs 5 s of Lua with no wait of its own stops the plugin. It is a loop that does not end.
- Code that is not in a task keeps the limit of API 1: 1 000 000 Lua instructions for each call. This is the code at load, the `draw` of a `Custom`, the `onInput` of the overlay, and the callback of `dev.exec` in a plugin with API 1.

### 1.2 Errors

- An error that a task does not catch stops the whole plugin, as an error does in API 1. The card shows it with the file, the line and the traceback.
- `pcall` catches errors in a task, and can wait inside.

## 2. The overlay

This section lists what a plugin can do over the picture.

- All plugins draw on one overlay. A plugin adds lines, rectangles, circles and text, with the drawing calls and styles of `Custom`. Each shape stays until the plugin clears it.
- `overlay.clear()` takes out only the shapes of the plugin that calls it. The shapes of other plugins stay. When a plugin stops or reloads, its shapes go.
- The shapes of the plugin loaded last are on top.
- Positions are in display pixels. A plugin knows only the size of the display: `overlay.size()`. The app scales each shape to the picture, at each size of the window.
- Widths of lines and sizes of text are in UI units. So text stays readable when the picture is small.
- When the display rotates, the app clears the shapes of all plugins and calls `overlay.onResize(w, h)`.
- `overlay.pointer()` gives the mouse position in display pixels, or nothing when the mouse is not over the picture.

### 2.1 Input on the picture

- At each moment, the mouse goes to the device, or to one plugin that captured it. Never to both.
- By default, all input goes to the device, as with no overlay.
- Any number of plugins can watch: `overlay.onInput(f)` sees each press, move, release, wheel step, and move with no button, that goes to the device. A plugin that watches never blocks the input.
- `overlay.capture()` takes the input for one plugin. Then the device gets nothing from the mouse, and the plugin reads each event with `cap:next()`. `cap:release()` gives the input back to the device.
- One plugin at a time can capture. When another plugin has the capture, `overlay.capture()` gives `nil` and `"busy"`.
- During a capture, a note at the bottom of the picture says which plugin has the mouse, and that Esc gives it back.
- A gesture goes all to the device or all to the capture. A capture that starts while the mouse button is down takes the next press.
- `overlay.selectRegion()` waits for the user to drag a rectangle on the picture, and gives it in display pixels. `overlay.selectPoint()` waits for one click. Each one is a short capture: after it, input goes to the device again.
- These end a capture and a selection: Esc, the overlay button, a reload, and the end of the task that started it.
- The toolbar has a button that shows and hides the overlay. A hidden overlay ends the capture, and its plugins watch nothing. So a plugin can never lock the picture. The button shows when a plugin with API 2 is loaded. The overlay shows at each start.
- The extension panel, pop-ups and tooltips stay over the overlay.
- The look is the same on desktop and on the web. On the web, text uses the browser's sans-serif font.

## 3. Units

This section says how a plugin with API 2 gives positions.

- All positions are in display pixels: `dev.touch`, the overlay, and selections.
- A plugin with `api = 1` keeps fractions of the screen in `dev.touch`, and has none of the calls of this file.
- The app gives each plugin its own 10 fingers. Two plugins cannot press with the same finger. The device takes at most 10 fingers at once, the mouse included.
- A plugin that stops, or reloads, never leaves a finger or a key down on the device: the app releases them.

## 4. Shell and streams

This section lists how a plugin talks to the device.

- `dev.shell` and `dev.exec` keep their order in one queue, as in API 1.
- `dev.exec(command)` waits in a task, and gives the output, or `nil` and a reason. API 2 has no callback form: code that cannot wait, such as `draw`, starts a task with `task.spawn` that calls `dev.exec`.
- `dev.exec` takes a time limit: `{ timeout = ms }`, from 1 ms to 10 000 ms. The default stays 500 ms. A long limit holds the queue: the commands after it wait.
- `dev.spawn(command)` runs a command with no time limit, on a connection of its own. It does not hold the queue. The plugin reads its output and its errors as they come, writes to its input, and gets its exit code.
- `dev.connect(address)` opens a port of the device: `tcp:<port>` or `localabstract:<name>`. The plugin reads and writes bytes. The app opens no port on the computer.
- A read waits until bytes are there. A plugin can read by lines.
- A stream keeps at most 1 MB that the plugin did not read. Then the app stops reading, and the device waits. No byte is lost.
- When the mirror stops, all streams end. A read gives `nil` and `"no device"`.

## 5. Assets

This section lists how a plugin uses its own files.

- A plugin declares its assets in `plugin.toml`, as paths in its folder: `assets = ["assets/server.apk"]`.
- A plugin can open only the assets that it declares, on all targets.
- `assets.read(name)` gives the bytes of a small asset, at most 1 MB.
- `dev.push(name, path)` copies an asset to the device. The bytes do not go through Lua. So a large file costs the plugin no memory.
- On the web, the page gets an asset only when a plugin first uses it, not at start.

## 6. Safety

This section says what changes in the safety of plugins.

- A plugin still reaches only the device. `dev.connect` opens ports of the device, not of the computer or the network.
- A plugin reads only the assets that it declares. It still writes no file of the computer.
- A plugin can capture the input on the picture. Only one plugin can at a time, a note at the bottom of the picture names it, and Esc or the overlay button always gives the mouse back.
- The limits of section 8 stop a plugin that uses too much.

## 7. Not in this feature

This section lists what API 2 does not do. Each item can come later.

- JSON and HTTP helpers, for Appium and other servers.
- A gesture that the app plays with exact timing, as a path in C++.
- Computer vision on the picture.
- Scripts that an AI writes and runs, and their results.
- Images on the overlay or in `Custom`. Icons on the overlay.
- Keys for the overlay, and keyboard shortcuts for plugins.
- Settings that a plugin keeps between runs.
- Files that a plugin writes on the computer, and `dev.pull`.
- Lua on a thread of its own.

## 8. Targets and limits

This section lists the numbers that API 2 must meet. Use a release build to measure them.

| What | Target |
|---|---|
| From a press to a key or touch on the device | The same as in API 1 |
| A `task.sleep` | Ends within one frame after its time, while the window is in front |
| Cost of the scheduler when no task is ready | Less than 0.05 ms in each frame |
| 1000 shapes on the overlay | Drawn in less than 0.5 ms on desktop |
| A stream at 1 MB/s, such as `logcat` | Reaches the plugin with no loss |
| Memory of a task | About 1 KB, and its own Lua values |

| Limit | Value |
|---|---|
| Tasks of one plugin | 64 |
| Frame budget, all plugins | 4 ms |
| Lua time of a task with no wait | 5 s |
| `dev.exec` time limit | 1 ms to 10 000 ms. Default 500 ms |
| Streams | 8 for each plugin, 16 in all |
| Bytes that a stream keeps for the plugin, and bytes that wait to go | 1 MB each |
| One line of a stream | 64 KB. A longer line comes in pieces |
| Shapes | 4096 for each plugin |
| Events that wait in a capture | 256. Moves join into one for each frame |
| `assets.read` | 1 MB |
| An asset | 64 MB |
| Assets of one plugin | 64 |
