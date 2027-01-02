# Rules for AI agents that write plugins

Obey these rules when you write or change a plugin for Integrated Viewer. [README.md](README.md) tells you how a plugin repository, a manifest and a pack work. Read it first.

## 1. Sources of truth

- [types/iv-plugin.lua](types/iv-plugin.lua) lists all calls. If a call is not there, it does not exist. Do not guess a call, a field or an argument.
- `types/iv-names.lua` lists the names of the keys and the icons. It is large. Search it, and do not read all of it.
- [examples/](examples) shows how the calls work together. Start from the example that is nearest to your task.
- Do not change the files in `kit/`.

## 2. Procedure

1. Get the task clear. Find which parts the plugin needs: a page, a card, options, colors of log rows, suggestions in the fields of the log, a panel on the Logcat page or a helper.
2. Read the example that is nearest to the task.
3. Find each device command that you need. If a device is connected, run the commands that only read, and keep their real output. Write your parser for that output. If no device is connected, tell the user that you did not see real output.
4. Write `plugin.toml` and the Lua files. List each new file in the manifest.
5. Run the check (section 3). Correct each problem.
6. Read your code against section 4. The check does not find these errors.
7. Report to the user (section 6).

## 3. Check

Run the check in the repository folder:

```sh
lua-language-server --check=. --checklevel=Warning
```

If `lua-language-server` is not on `PATH`, look in the folder of the VSCode extension: `~/.vscode/extensions/sumneko.lua-*/server/bin/`. If you cannot find it, tell the user that you did not run the check.

The result must be `no problems found`. Do not turn a diagnostic off to get this result.

`options.get` gives a value that can have one of several types. Where the check refuses it, convert it, for example with `tostring`.

The check does not run the code. Do not tell the user that the plugin works because the check passed.

## 4. Rules that the check does not find

### 4.1 Where a call works

| Place | Code | Can wait |
|---|---|---|
| Load | `entry_point` and the files that it requires | No |
| Task | A handler, `build`, `onOpen`, `onEdit`, `onPicked`, `plugin.onStart`, `options.onChanged`, `config.onChanged`, `task.spawn` | Yes |
| Frame | `draw` of `Custom`, `onInput` of an overlay | No |

- At load, only register: options, pages, the card, the logcat panel, painters, the field listener and handlers. Do not make components, and do not reach the device.
- Make components in `build` or in a later task.
- These calls wait, so they work only in a task: `task.sleep`, `adbDeviceChannel.exec`, `.spawn`, `.openTunnel`, `.push`, `helper.spawn*`, `logcat.countLinesByTagAndPid`, `logcat.countLinesByTagAndTid`, `logcat.findLines`, `dialog.pickFile`, `dialog.chooseSaveFile`, `tempFiles.*`, `config.apply` and all reads.
- These calls do not wait, but they work only in a task: `config.get`, `storage.set`, `storage.get`, `system.openUrl`, `plugin.showRailPage`, `logcat.addSource`, `source:open()` and `source:remove()`.
- Use `plugin.showRailPage` only as the answer to something that the user started, such as a press or a link to the viewer.
- `plugin.args` has text from a link that any person can make. Check it as text that the user types.
- A logcat painter cannot wait. It runs for each row that comes on screen, so keep it fast.

### 4.2 Errors

- A call that can fail gives `nil` and a reason. Test each such result, and show the reason to the user.
- An error that a task does not catch stops the plugin. Only in `onSave` of a log source, it fails the save, and the plugin continues.
- Use `local h <close>` for a helper, a process, a socket or a capture, so that it ends also after an error. When the app takes a helper, such as in `engine` of `logcat.addSource`, `<close>` does nothing. Do not call the helper after that: it is an error.

### 4.3 Limits

| What | Limit |
|---|---|
| Memory of one plugin | 64 MB |
| Lua instructions of one call that is not a task | 1,000,000 |
| Tasks at the same time | 64 |
| Lua time of a task between two waits | 5 seconds |
| Helpers | 4 for each plugin, 16 in all |
| Components on one page | 5000 |

For a long list, show the first items only. In a long loop, call `task.sleep(0)` at intervals.

### 4.4 Cards and pages

- A card lives only while its mirror runs. The app builds it again each time that the mirror starts. Do not keep data for later in the components of a card.
- In a card, send keys and touches through the `scrcpyChannel` that `build` gives.
- A page keeps its components while the window is open.

### 4.5 Manifest and platforms

- `require` loads only the files in `files`. The plugin reads only the files in `assets`.
- `helper.spawnProcess` is `nil` on the web, and `helper.spawnWorker` is `nil` on desktop. Test the field or `system.platform`.
- `tempFiles.list` also gives files that are not complete. Keep a note of each complete file in `storage`, as the example `remote-logs` does.
- When `onClosed` gets "removed", the user deleted the source. The app deletes its temporary files. Remove only your own note of them.
- `dialog.chooseSaveFile` gives `nil` and "no dialog" on the web. There, save a temporary file with `tempFiles.saveAs`, and a file on a server with `system.openUrl`.
- Lua indexes start at 1. This includes `GridLayout:at`.

### 4.6 Look

- Use the components of `ui`. Use `Custom` only for what the components cannot show.
- A color is a name of the theme or a user color, never a number.

### 4.7 The log and its fields

- A scan (`logcat.count…`, `logcat.findLines`) reads the whole log. Do not start one at each edit. Keep the answer, and scan again only when `logcat.isCurrent` gives `false`.
- The next edit ends the task of `onEdit`. Run a scan in `task.spawn`, so that it goes on.
- Call `field:holdApply()` at the start of `onEdit`, before any wait. After a wait, it is an error.
- A field is that of one edit. `showSuggestions` and `replace` give `false` when the user typed more. This is not an error.
- Change the text only in `onPicked`.
- The text of a field is an RE2 pattern that matches a part of the value. For a whole number, write `^1320$`.
- A logcat panel can be 220 px wide. Use short texts, and put one control in a row.
- `logcat.setQuickFilter` changes what the user sees. Call it only when the user does an action.

### 4.8 The configuration

- `config.apply` changes what the user made. Call it only when the user does an action, or for defaults that the user asked for.
- Do not use `replaceAll` unless the user asks for it. It removes sets and groups.
- Do not guess the keys of the text. Read the text of `config.get()`.

## 5. Safety

- The device can be a shared device. Do not clear its logcat, and do not change its logcat settings.
- Ask the user before you run a command that changes the device. Examples: install, uninstall, `pm clear`, `settings put`, `reboot` and delete of a file.
- A plugin must change the device only when the user does an action, such as a press. Do not change the device at load or in `build`.
- Make the label of a button say what it changes.
- A helper has the rights of the user. Do not add a helper that sends data to the network unless the user asks for it.
- Do not write secrets into a plugin. The app keeps options and storage in plain text. Give an option that holds a secret `secret = true`, so that a configuration file does not hold it.

## 6. Report to the user

Give these items:

1. What the plugin does, and the files that you made or changed.
2. The result of the check, or why you did not run it.
3. Whether you saw real output of each device command.
4. The steps that the user must do by hand, and the result that the user must see. Give a step for each button, option and page.
5. Each command of the plugin that changes the device.
