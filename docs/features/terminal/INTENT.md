# Terminal: intent

This file says what the terminal does for the user.

The terminal gives the user the shell of an Android device, as `adb shell` gives it in a terminal program of the computer. Full-screen programs of the device, such as `top` and `vi`, work in it. Below the shell, a bar of **quick commands** sends a saved command to the shell with one click.

These words have one meaning in the terminal documents:

| Term | Meaning |
|---|---|
| shell | One run of the device's shell, from **Start** to **Stop** or to its end. |
| pty | The terminal device that the shell runs on, on the device. It gives the shell a size in columns and rows, and lets full-screen programs work. |
| screen | The grid of cells that the terminal shows: the rows of the window, the cursor, and the colors. |
| scrollback | The lines that went up past the top of the screen. The user scrolls up to read them. |
| quick command | A label and a command. A click on the label sends the command to the shell. |
| group | A named list of quick commands, with a color. |
| tab | The button of one group in the quick bar. An open tab shows the row of its group. |
| quick bar | The area below the screen: the tabs, and one row for each open group. |
| root | `adb root`: the device's ADB daemon restarts and runs as root. **Unroot** is the opposite. |

## 1. What the user gets

This section lists what the user can do.

### 1.1 The shell

- The user picks a device and presses **Start**. The prompt of the device appears within 1 second.
- The shell is the device's own, on a pty, with `TERM=xterm-256color`. So colors, the arrow keys, Tab completion, the history of the shell, `top`, `vi` and `less` work.
- The size of the pty follows the size of the screen area. When the user changes the size of the window, the device knows the new size, and a full-screen program draws again.
- The screen uses a monospace font, and the 256 colors of xterm. Bold text and inverted text show as such. Wide characters, such as Korean, take two cells.
- When the shell has the focus, each key goes to the shell. This includes Ctrl+C, Ctrl+D, Ctrl+Z, Tab, Esc, the arrow keys, Home, End, Page Up, Page Down, Delete and F1 to F12.
- The cursor blinks while the screen has the focus. When the screen does not have the focus, the cursor is an outline.
- **Scrollback.** The terminal keeps 10,000 lines that went up past the screen. The mouse wheel scrolls through them. New output, or a key that goes to the shell, brings the view back to the bottom. A full-screen program, such as `vi`, has no scrollback while it runs.
- **Select and copy.** A drag selects text. A double-click selects a word, and a triple-click selects a line. Copy puts the text of the selection on the clipboard, with one line break at the end of each row, and no spaces at the end of a row.
- **Paste.** Paste sends the text of the clipboard to the shell. When the shell asked for it (bracketed paste), the terminal marks the start and the end of the text, so that a pasted line does not run before the user presses Enter.
- **The keys for copy and paste:**
  - macOS: Cmd+C copies, Cmd+V pastes. Ctrl+C always goes to the shell.
  - Windows and the web on Windows: Ctrl+C copies when there is a selection, and goes to the shell when there is none. Ctrl+V pastes. Ctrl+Shift+C and Ctrl+Shift+V also copy and paste.
  - A right-click menu has **Copy**, **Paste**, **Select all** and **Clear scrollback**. On the web, the menu has no **Paste**, because a browser gives its clipboard only to a paste key.
- On the web, the browser keeps some keys, such as Ctrl+W, Ctrl+T and Ctrl+N. They do not reach the shell.
- **Stop** ends the shell. The screen and the scrollback stay, and the user can still select and copy them. The next **Start** clears them.
- When the shell ends by itself, such as after `exit`, the terminal says "The shell ended" and the exit code. The text stays.
- The shell ends and the terminal says why when one of these happens:
  - the device goes away.
  - the connection breaks.
- The app shows a device that is not ready in grey, with the reason: offline, or not allowed on this computer.
- The terminal needs shell protocol 2, which Android 7 and later have. On an older device, **Start** fails with "This device has no shell protocol 2 (Android 7 or later)".
- If the app cannot reach the ADB server, the app shows "adb not reachable" and the reason. It also offers **Retry**.

### 1.2 Root and Unroot

- **Root** asks the device to restart its ADB daemon as root. **Unroot** asks it to restart the daemon as the shell user.
- The two buttons work while a device is picked, also when no shell runs.
- While the daemon restarts, the terminal says "Restarting adbd as root" or "Restarting adbd as shell". When the device is back, a shell that ran before starts again on its own. The text of the old shell stays above the new prompt, after a line that says what happened.
- If the device answers that it cannot do it, such as "adbd cannot run as root in production builds", the terminal shows the answer, and the shell that ran goes on.
- If the device is already as the user asked, the terminal shows the device's answer, such as "adbd is already running as root", and nothing restarts.
- The toolbar shows `as root` or `as shell`: the user of the shell that runs.

### 1.3 Quick commands

- The quick bar is below the screen. Its first row has a pencil button, then a tab for each group, in the group's color.
- A click on a tab opens the group, and a second click closes it. More than one group can be open. Each open group shows one row: the name of the group in its color, then a button for each command, then a close button.
- A click on a command button types the command into the shell and presses Enter. The view goes to the bottom, and the screen takes the focus.
- The tooltip of a command button shows the full command.
- A command button is grey and does nothing while no shell runs.
- A command can have more than one line. Each line break is an Enter.
- With no groups, the quick bar says "No quick commands yet. Press the pencil to add a group."
- **Manage quick commands.** The pencil opens a dialog:
  - A row at the top adds a group: a color, a name, and **Add group**. The next free color is chosen first.
  - Each group shows its color, its name, its commands as chips with a remove button, and **Remove group**.
  - A click on the name or the color of a group changes it.
  - Below the chips, a label field, a command field with more than one line, and an add button add a command to the group. The command field shows the command in a monospace font.
  - A click on a chip puts its label and command in the two fields, to change them. The add button then becomes **Save**.
  - A group or a command with an empty name is not added.
  - Each change takes effect at once. The dialog has no **Cancel**.
- **Saved.** The groups, their commands, their colors, and which tabs are open stay after the user closes and opens the app. On desktop they are in `terminal.quick.toml` in the settings folder. On the web they are in the `localStorage` of the website. See [kvstorage](../kvstorage/INTENT.md).

## 2. In the integrated app

This section says how the terminal relates to the other features.

- The terminal has no app of its own. It is in the [integrated view](../integrated-view/INTENT.md) only, on desktop and web. That view shows the scrcpy viewer, the terminal and a small logcat view in one window. The terminal gives it a view, `TerminalWidgetView`.
- The terminal does not need the logcat viewer or the scrcpy viewer, and they do not need it.
- The features share only what is not a feature: the device list, the ADB client, the ports, the window, the UI kit and the settings store.

## 3. Where it works

This section lists each target and the way it reaches devices.

| Target | Devices |
|---|---|
| Desktop, macOS and Windows | The ADB server of the machine. The app starts the server if necessary. |
| Web | The website's host, through `window.ivAdbHost`, as for the logcat viewer. A page with no host shows no device controls. |

The terminal is not in VSCode, which has a terminal of its own.

## 4. Targets

This section lists the numbers that the terminal must meet. Use a release build to measure them.

| What | Target |
|---|---|
| From **Start** to the prompt | Less than 1 s on a device that is ready |
| From a key to its echo on screen | No slower than `adb shell` in a terminal program of the same machine |
| Output that the terminal keeps up with | `cat` of a 10 MB file finishes in less than 3 s, and the window still answers during it |
| Processor use while nothing changes | Near zero: the app draws only for output, a key, the mouse, or the blink of the cursor |
| Memory of the desktop app | The window (about 130 MB), plus less than 10 MB with a full scrollback of 10,000 lines of 120 columns |
| Size of the desktop app | It grows by less than 200 KB for the terminal emulator |

## 5. Not in this feature

This section lists what the terminal does not do. Each item can come later.

- More than one shell at a time, or tabs of shells.
- **Push**, **Pull** and **Wait for device** of the reference web app.
- Loading quick commands from JSON, and **Export** and **Copy** of the groups.
- Changing the order of groups and commands by a drag.
- Search in the scrollback.
- Mouse input to the programs of the device, such as a click in `vi`.
- Links that open in the browser.
- A shell of the computer. The terminal is for devices only.
- Saving the scrollback to a file.
