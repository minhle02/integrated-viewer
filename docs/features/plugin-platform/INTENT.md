# Plugin platform: intent

This file says what the plugin platform gives to the user and to the people who write plugins.

Before this feature, a plugin was a card in the extension panel of one mirror, and it reached only the device. The plugin platform makes Lua the extension layer of the integrated app. A plugin can now:

- Add its options to the **Settings** page of the app.
- Add pages of its own to the rail, and draw them with the components of the app.
- Start programs, and send messages to them and get messages from them.
- Add a card to the extension panel of the mirror, as before.

The team can then add features to the app with no change to the C++ code. Heavy work and outside libraries go in a program that the plugin starts, in any language. The plugin is the bridge between that program and the app.

This feature replaces the two earlier plugin API versions, API 1 and API 2, with one API. What stays true from them is in section 9.

These words have one meaning in the plugin documents:

| Term | Meaning |
|---|---|
| plugin | A folder or a pack with a `plugin.toml` and Lua files |
| pack | One zip file that holds all the files of a plugin. Its name ends in `.ivplugin` |
| manifest | The file `plugin.toml` of a plugin |
| host | The part of the app that loads the plugins of one window and runs them |
| settings page | The page of the app that shows all options, of the app and of the plugins |
| option | One value on the settings page that the user can change, such as a number or a check box. A plugin declares its options |
| page | One screen of the window that the user opens from the rail. A plugin page is a page that a plugin draws |
| component | One element of the UI that the app gives to Lua, such as a button, a text field or a list row |
| helper | A program that a plugin starts. On the web, a helper is a Worker |
| frame | A message that a plugin and its helper agree on: a length, a kind and a payload, as on the wire of the remote engine. The plugin makes and reads frames in Lua; the app sees only bytes |
| plugin log | The last lines that a plugin and its helpers wrote: Lua's `print`, the errors of the plugin, and what the helpers wrote to their error output |

## 1. Plugins and packs

This section says what a plugin is.

- A plugin is a folder, or a pack, with a manifest at its top:

  ```toml
  name = "recorder"               # unique: lowercase letters, digits and "-"
  title = "Issue recorder"        # optional: the name if not given
  entry_point = "main.lua"
  files = ["main.lua", "gen/recorder_generated.lua"]
  assets = ["bin/record.sh", "bin/recorder.py", "web/recorder.worker.js"]
  ```

- `name` names the plugin everywhere: in the kept options, in errors and in the plugin log. Two plugins cannot have the same name.
- `title` is the text that the user sees: on the settings page, on the rail and on the card.
- `files` lists the Lua files. `entry_point` is one of them. `require` in a plugin loads only the files in this list, with their paths in the plugin.
- `assets` lists the other files of the plugin, such as programs, scripts, data and schemas.
- Paths are relative to the top of the plugin, and can have folders. The app never guesses a file: a file that the manifest does not list does not exist for the plugin.
- A pack is a zip file with the same content as the folder. A plugin works the same from a folder or from a pack.
- The app unpacks a pack into a folder of its own before it loads it. It unpacks it again only when the pack changes. On the web, that folder is in the page's memory, for one visit.

### 1.1 Plugins that ship with the app

- A build of the app can ship plugins from other places, such as the repository of your team. They ship with each app of that build: the integrated app and the logcat app, on desktop and on the web.
- The logcat app has no mirror. In it, the card of such a plugin does not show, and the rest of the plugin works.
- A folder ships with all its files. So use a folder without desktop programs for the web: each user of the page downloads the whole folder.

### 1.2 Arguments from the site

On the web, a link often says what the viewer must show: the ticket that the user picked on a page of the site, or the log of a bug report. The site gives such a value to a plugin as an **argument**.

- The site gives the arguments in `host.js`, by the name of the plugin. The plugin can be one that ships with the app, or one that the site adds.
- An argument has a name and a text. The plugin can read it, but cannot change it.
- The arguments are for one load of the page. The app does not keep them, and the settings page does not show them. So two tabs can show two tickets.
- The app does not read the address of the page, and does not know what an argument means. The site decides what it passes on.
- A tab that **New window** opens goes on with the log of the first tab. Its plugins get no arguments, so that no plugin replaces that log.
- On desktop, a plugin has no arguments. The same plugin works there, and asks the user.

| | Option | Argument |
|---|---|---|
| Who sets it | The user, on the settings page | The site |
| How long it stays | Until the user changes it | One load of the page |
| Example | The address of the server | The ticket |

**Warning:** any person can make a link with any values. A plugin must check an argument as it checks text that the user types, and the server must check that the user may open the ticket. Do not put a password or a token in an argument: addresses stay in the history of the browser and in the logs of servers.

## 2. Load, errors and the plugin list

This section says how the app loads plugins, and what the user sees when one fails.

- At the start of each window, the host loads each plugin: it reads the manifest, then it runs the file `entry_point`.
- At load, a plugin only registers what it gives: options, pages and cards. It does not wait and does not reach the device or the programs. Work starts later, in a handler or a page.
- The app checks each register call at load: an unknown call, an unknown key in a table, a wrong type, or a name that the plugin uses twice. Any of these is an error at load, with the file and the line.
- A plugin that fails does not stop the app or the other plugins.
- **Settings > Extensions** lists all plugins. For each one it shows the title, the name, where it comes from, and its state: running, off, or failed with the error, file and line. A switch turns a plugin on or off. The app keeps the switch.
- Each plugin in the list has its plugin log.
- **Reload** in the list reads all plugins again, with no restart. An author uses it to try a change.

## 3. Where plugins run

This section lists the targets.

| Target | Plugins |
|---|---|
| Integrated app, desktop | Yes |
| Integrated app, web (`integrated-web/index.html`) | Yes. Helpers are Workers |
| Logcat app, web (`logcat-web/index.html`) | No |
| VSCode | No. VSCode has its own extensions, and the VSCode target shows only logcat |
| Command line | No |

- Each window has one host. The plugins of a window load once, also when the window has two mirrors.
- The plugins come from the same places as before: the plugins that ship with the app, and the user's `plugins` folder on desktop or the list of the host page on the web. A user's plugin with the same name replaces the plugin that ships with the app.
- `system.platform` tells a plugin where it runs: `"macos"`, `"windows"` or `"web"`. The word `"linux"` is kept for a later Linux desktop app.

## 4. The settings page

This section says what the user gets on the settings page.

- A gear at the bottom of the rail opens the settings page. It is always the last item of the rail. Ctrl+, (⌘, on macOS) also opens it.
- The page looks like the settings of VSCode:
  - A search box at the top. It finds options by their title, their description and their key, in all parts of the page.
  - A tree at the left: the parts of the app, then **Extensions** with one item for each plugin that has options. A click on an item scrolls the list to it.
  - One list at the right, which scrolls as a whole. It has one part for each item of the tree. The part of a plugin has the plugin's title, and its options in the order that the plugin registered them.
- Each option shows its title, its description and its control:

  | Kind | Control |
  |---|---|
  | `boolean` | A check box |
  | `integer`, `number` | A text field. A range (`min`, `max`) limits it |
  | `string` | A text field |
  | `choice` | A drop-down of the declared values |

- An option that is not at its default has a mark at its left, and a **Reset** action that gives back the default.
- The app draws all options. A plugin cannot draw on the settings page. A plugin that needs more UI uses a page of its own (section 5).
- There is one place for each option: the app keeps it for all devices and all windows. There is no scope for each device.
- The app keeps the options of a plugin in a section of its own. A plugin reads only its own options.
- A change shows at once in the window where the user made it: the plugin's `onChanged` handler runs. Other windows get it at their next start (as all settings).
- An option that the plugin no longer declares is not shown. An option with a value that is not valid, such as out of its range, takes its default.

## 5. Plugin pages

This section says how a plugin adds pages.

- A plugin registers a page with a title and an icon. A plugin can register any number of pages.
- Each page puts an item on the rail: the icon, and the title under it. The plugin pages come after the pages of the app, with a space between them, in the order of the plugins and then of their pages.
- When the rail has no room for all items, the last plugin pages go into a **More** item. **More** opens a list of them. The gear always shows.
- The page is built when the user first opens it, not at start. The plugin's `build` function adds components to the page. The page keeps its components while the window is open.
- The app places the page, scrolls it when it is taller than the window, and gives the input to its components.
- The device bar stays at the top on a plugin page. The plugin reaches the device of the window through `adbDeviceChannel` (shell commands, streams, tunnels and pushes, with no mirror needed), and the first mirror through `scrcpyChannel` (keys, touches and text).
- A page whose plugin failed shows the error, with the file, the line and **Reload**.

A plugin can also show one of its pages itself, for example when the ticket of a link does not open. This changes what the user sees, so a plugin does it only as the answer to something that the user started: a press, or a link to the viewer.

## 6. Components

This section lists the UI that Lua can use. The list follows the element list of Material Design. The look is the look of the app, with its theme. It does not look like Material Design.

- A plugin builds a tree of components once. It changes them later with calls such as `setText`, `setValue`, `setEnabled`, `add` and `remove`. It does not draw them in each frame.
- The app draws them, places them, and does the mouse, the keyboard and the focus. The plugin gets events in its handlers: `onPressed` and `onReleased` for buttons, `onChanged` for values.
- Colors come only from the theme's names and the user colors. A plugin cannot give a color as numbers. So a plugin follows each theme.
- `Custom` stays: an area that the plugin draws itself in each frame, with the drawing and input calls of API 2. It is for what the components cannot show.

| Group | Components |
|---|---|
| Text and actions | `Text`, `Button`, `IconButton`, `ToggleButton` |
| Values | `Checkbox`, `Switch`, `Slider`, `TextField`, `Dropdown`, `SegmentedControl` |
| Show | `ListRow`, `Progress`, `Divider`. Each component can also have a tooltip |
| Layout | `Column`, `Row`, `GridLayout`, `Section` (a group with a title), `Spacer`, `Tabs` |
| Device | `RotaryControl`, as in API 1 |
| Free drawing | `Custom` |

## 7. Helpers

This section says how a plugin starts programs and talks to them.

- On desktop, `helper.spawnProcess(program, args)` starts a program. The app finds `program` in this order, and the first match wins:
  1. A full path, such as `/usr/local/bin/ffmpeg`.
  2. A path in the plugin's `assets`, such as `bin/record.sh`.
  3. A name on `PATH`, such as `python3`.
- The app chooses how to start a script by its end: `.sh` runs with `/bin/sh`, `.ps1` with PowerShell. Other files start as programs.
- On the web, `helper.spawnWorker(script, args)` starts a `.js` file of the plugin as a Worker. The Worker can load the `.wasm` files of the plugin.
- Each call exists only on its platforms.
- The plugin writes to the helper's input and reads its output, as bytes. A read waits in a task, as the streams of API 2. A read of an exact number of bytes lets Lua cut the bytes into messages.
- The helper's error output goes to the plugin log. It never mixes with the output.
- The helper ends when the plugin stops, reloads or is turned off, and when the window closes. The app ends the helper and all programs that the helper started. A helper must also end when its input closes.
- The plugin gets the exit code of the helper.

## 8. Messages

This section says what goes between a plugin and its helper.

- The app moves bytes. It does not read them. The plugin and its helper choose the format.
- The suggested format is a frame: a length, a kind and a payload, as on the wire of the remote engine, with a FlatBuffers message as the payload. Lua makes and reads frames with `string.pack` and `string.unpack`. The plugin and its helper share their own `.fbs` schemas. The app does not know these schemas.
- `require("flatbuffers")` gives the FlatBuffers runtime for Lua. The plugin adds the Lua code that `flatc --lua` made from its schemas to its `files`.
- Large bytes, such as video, go in a payload as they are. Lua passes them on and does not decode them.
- A helper can be in any language that reads and writes its standard input and output.

## 9. What changes for the plugins of API 1 and API 2

This section lists the changes for a plugin that worked before.

- There is one API. The manifest has no `api`. `id` is now `name`. `entry` is now `entry_point`.
- Everything of API 2 stays: tasks and waits, the overlay, captures and selections, streams, ports of the device, assets, and the limits.
- `dev` is split in two. `adbDeviceChannel` has what goes over ADB: `shell`, `exec`, `spawn`, `openTunnel` (was `connect`) and `push`. It needs no mirror. `scrcpyChannel` has what goes through a mirror: `key`, `touch` and `text`.
- Handlers get no `dev`. A card's `build` gets the `scrcpyChannel` of its mirror.
- `touch` takes display pixels only. Fractions of the screen are gone.
- `exec` has no callback form. Code that cannot wait starts a task.
- The extension panel and its cards stay as they are. A press on a card of a mirror's panel sends keys and touches to that mirror.
- A card lives while its mirror runs. When the mirror stops, the tasks of the card end and its controls go; when the mirror starts again, the card is built again. API 2 kept the tasks running and gave `"no device"`. Tasks of pages and options keep running.
- The plugins that ship with the app (AAOS, Navigation, Pointer) move to the one API.

## 10. Safety

This section says what a plugin can do. In this version, the platform protects the app from bugs in a plugin. It does not protect the user from a bad plugin.

- A plugin can start any program, with the rights of the user. A program can read and write files and open network connections. Add only plugins that you trust.
- Lua itself still has no `io`, `os`, `package` or `debug`. A plugin reaches files and the network only through a helper.
- A plugin that runs too long or uses too much memory is stopped, as before. A helper that the app ends leaves no program behind.
- A helper cannot harm the app: it runs in its own process or Worker, and talks only through bytes on its input and output.

## 11. Not in this feature

This section lists what the plugin platform does not do. Each item can come later.

- A permission or an approval before a plugin starts a program.
- Scopes of options, such as an option for each device.
- A panel that a plugin draws on the settings page.
- Commands, a command palette and keyboard shortcuts for plugins.
- Items of a plugin in the menu bar or in the row menu of the log.
- Each new log line, video or input events given to a plugin (taps). A plugin can scan the loaded lines: see the [logcat plugins](../logcat-plugins/INTENT.md).
- Decorations of log rows by a plugin, other than the colors of the [logcat painter](../logcat-painter/INTENT.md).
- Plugins in VSCode and in the command line.
- Installing a plugin from the app, and signed plugins.
- Options that change in other windows at once.
- Lua on a thread of its own.

## 12. Targets and limits

This section lists the numbers that the platform must meet. Use a release build to measure them.

| What | Target |
|---|---|
| Load of the plugins that ship with the app, at the start of a window | Less than 20 ms |
| Memory of a plugin with no page open | Less than 1 MB |
| A plugin page with 200 components | Drawn in less than 1 ms on desktop |
| Bytes from a helper at 20 Mbit/s | Reach the plugin with no loss, on macOS and on Windows |
| The settings page with 500 options | The search shows its result in the next frame |

| Limit | Value |
|---|---|
| Options of one plugin | 200 |
| Pages of one plugin | No limit |
| Components on one page | 5000 |
| Helpers | 4 for each plugin, 16 in all |
| Bytes that a helper keeps for the plugin, and bytes that wait to go | 16 MB each. `readExactly` takes at most 16 MB |
| Lines of a plugin log | 500 |
| A pack | 256 MB |
