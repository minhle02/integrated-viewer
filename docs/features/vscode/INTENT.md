# VSCode: intent

The VSCode extension opens log files and device streams in editor tabs. Each tab is a full viewer. It has the same filters, search, bookmarks and table as the desktop app. It draws with the colors, fonts and icons of the VSCode theme.

Each tab has one **source**, one **engine** and one **page**. A **source** is the files or the device that the tab reads. An **engine** reads the source. A **page** draws the tab.

Mockup: [vscode-tab](../../ui-mockup/vscode-tab/index.html).

## 1. What the user gets

This section describes what the user can do with the extension.

### 1.1 Ways in

This part lists the ways to open a tab.

| Way in | What it does |
|---|---|
| The **Log Viewer** icon in the Activity Bar | Shows the **Viewers** view. If no tab is open, the view shows **Open Files…**, **Open Folder…** and **Stream from Device…** |
| **Open in Log Viewer** in the menu of the Explorer | Opens the selected files in one new tab. If the user selects a folder, the tab opens its files |
| **Open With… → Log Viewer** on a `.log` or `.logcat` file | Opens that file in a tab |
| **Open Files…**, **Open Folder…** | The system dialog lets the user choose the files or the folder |
| **Stream from Device…** | Opens a stream tab. A **quick pick**, the VSCode list of choices, asks the user for a device |

Clicking the icon only shows the **Viewers** view. The extension opens a tab only when the user asks for one.

**Open Folder…** takes the files in the folder. It does not take subfolders. It does not take files whose names start with a dot. If the folder has no files, a message says so. No tab opens.

### 1.2 The Viewers view

This part describes the **Viewers** view. It lists the tabs of the window.

- Each tab of the window has one item. The files of a tab are under its item.
- The Viewers view selects the item of the active tab. It lists every tab, also when the user clicks in source code.
- Clicking an item shows its tab.
- A tab of files has these menu items: **Add Files…**, **Put Files in Order…** and **Close**. Each file has **Remove from Viewer**.
- A stream tab has these menu items: **Choose Device…**, **Stop Streaming**, **Save Capture As…** and **Close**. The tab shows **Stop Streaming** while it records. The capture file has the menu item **Save Capture As…**.
- The description of an item shows one of these words: `loading`, `failed`, `N files`, `no device yet`, `recording` or `stopped`.

### 1.3 A tab

This part describes the parts of a tab.

- The toolbar has two rows, the same as the top bar of the desktop app. The first row has the quick filter and the levels. The second row has the search, follow and the side pane button. A stream tab shows its device above **Start**, **Pause** and **Save**.
- A tab shows these parts:
  - the log table
  - the search results
  - the line of the selected row
  - a status line at the bottom of the tab
- The side pane holds the filters and the bookmarks.
- The arrange dialog and the cache check dialog open over the tab.
- A right-click on a row shows these menu items:
  - **Copy N lines**, or **Copy first 10,000 lines**
  - **Bookmark line**, **Already bookmarked**, or **Bookmarks full**
  - the copies of fields and the filters, with the sub-menus **More fields** and **More filters**, as in the desktop app ([app-ui](../app-ui/INTENT.md))
- The menu items use the same words as the desktop app.
- In the menu, → opens a sub-menu, and ← or Escape closes it.
- **Ctrl+C** (**Cmd+C** on macOS) copies the selected lines.
- **Ctrl-click** (**Cmd-click** on macOS) selects lines that are apart, as in the desktop app ([app-ui](../app-ui/INTENT.md)).
- **Ctrl+F** (**Cmd+F**) moves the focus to the search field.
- The user drags the edge between two column titles to change the width of a column. A column is at least 16 px wide. The message column takes the rest of the width. The widths are not kept after a reload.
- Line numbers are grouped by thousands: 1,234,567.
- The title of a tab is its file name, or the device that it records.
- A hidden tab keeps its state. The state is its filters, search, scroll and selection.
- After **Reload Window**, a tab of files returns with its files. A stream tab does not return.

### 1.4 Streams

This part describes streams. A **stream** is the live log of one device, which the app gets over ADB.

- The quick pick lists the devices with their status.
- It also offers **Look again**. **Look again** searches for devices again. Then the quick pick asks again.
- A device that is offline or unauthorized does not stream. A warning says why. An example is "allow this computer on the device".
- While a tab records, the status bar of VSCode shows **Recording**. It also shows the serial, or the number of devices.
- A click on the status bar item shows the tab.
- The capture files are in the global storage of the extension.
- **Save Capture As…** copies the capture to a file. The user chooses the file.

### 1.5 When the engine stops

This part describes what the user sees when an engine stops.

When the engine of a tab stops, an error message offers **Reopen** and **Show Log**. **Reopen** opens a new tab on the same files. The output channel **Log Viewer** holds the log of each engine.

## 2. Rules

This part lists the rules that the extension follows.

- One tab is one source, one engine and one page.
- The engine of a tab starts with the tab and closes with it.
- Use the VSCode widget where one exists:
  - the system dialogs
  - the quick pick
  - the status bar
  - the tree view
- The colors, fonts and icons come from the theme. A change of theme changes the open tabs at once.
- The extension has no file explorer of its own. The Explorer of VSCode browses the files.
- The extension runs where the files are (`extensionKind: ["workspace"]`). In a remote window, the engine runs on the remote machine. Streams use the `adb` of that machine.
- The setting `ivlogcat.threads` sets the threads of each engine. The value `auto` gives between 2 and 6 threads, by the number of cores.

## 3. Targets

This part lists the targets for the extension.

| Target | Value |
|---|---|
| Platforms | One `.vsix` for each of darwin-arm64, linux-x64, linux-arm64 and win32-x64 |
| Linux | One engine for each CPU. Each engine runs on every distribution |
| VSCode | 1.90 or later |
| Scroll | A scroll from the wheel to the drawn rows stays well under one frame |
| Memory, opening time | Not set. Measure them with the command **Log Viewer: Show Scroll Timings** and the output channel |

## 4. Open questions

This part lists the questions that the design leaves open.

- Several tabs stream from one device. Each tab runs its own `adb logcat`. `adb` permits this. Nobody has tried it.
- In a remote window, a device plugged into the local computer is not seen. Nobody has tried a remote window.
- A hidden tab keeps its page. The page costs memory. If the cost is too high, a hidden tab can drop its page and keep its engine. Then the tab loses its app state.
