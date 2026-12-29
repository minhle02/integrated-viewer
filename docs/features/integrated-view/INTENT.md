# Integrated view: intent

This file says what the integrated view does for the user.

The integrated view is one window that shows three features of one device at the same time: the screen of the device (scrcpy), its shell (the terminal), and its log (logcat). One menu bar at the top picks the device for all three. Each part starts and stops by itself.

It replaces the main screen of the reference web app ([picture](../../references/Web-App-Integrated-Viewer.png)). The logcat part is small on purpose. It is for a quick look at the log while the user works on the device, not for the study of a log. The logcat viewer stays the app for that.

The [mockup](../../ui-mockup/integrated-view/index.html) shows each state.

These words have one meaning in the integrated view documents:

| Term | Meaning |
|---|---|
| widget | One of the three parts of the window: the scrcpy widget, the terminal widget or the logcat widget. |
| menu bar | The bar across the top of the window. It holds the device drop-down. |
| chosen device | The device that the menu bar shows. All three widgets use it. |
| active | A widget is active from **Start** until it has stopped: the mirror runs or starts, the shell runs or starts, or the log streams or starts. |
| standalone app | The logcat viewer as its own app: `logcat-web/index.html` on the web. The scrcpy viewer and the terminal have no app of their own. |

## 1. What the user gets

This section lists what the user can do.

### 1.1 The window

- The menu bar is at the top. Below it, the scrcpy widget takes the upper half. The terminal widget takes the lower left, and the logcat widget the lower right.
- Two splitters change the sizes: one between the upper half and the lower half, one between the terminal and the logcat widget. Each widget has a smallest size. The sizes do not stay after the user closes the app.
- The theme is the same in all three widgets and on the Logcat page. At the start it follows the system. The user can change it with the theme drop-down at the right end of the menu bar. The app keeps the pick between runs, and shares it with the web logcat app. See the [themes intent](../themes/INTENT.md).
- The keys go to the widget that has the focus. A click in a widget gives it the focus.
- The rail at the left edge shows the Integrated page or the Logcat page. See the [logcat fork intent](../logcat-fork/INTENT.md).

### 1.2 The menu bar

- The menu bar has one drop-down. At its right end it has the theme drop-down. It lists the devices of the ADB server, as the logcat viewer does. A device that is not ready is grey, with the reason.
- When exactly one device is ready and none is chosen, the menu bar chooses it, for all three widgets. This is what the logcat viewer does for its stream. With two or more ready devices, the user chooses. Until a device is chosen, each widget says "Choose a device in the bar above", and no **Start** works.
- When no widget is active, a new device takes effect at once in all three widgets.
- When a widget is active and the user picks another device, a dialog asks: "Changing device will stop the scrcpy, shell, and logcat. Are you sure?"
  - **Yes** stops each active widget. Then all three widgets get the new device. Nothing starts again by itself: the user presses **Start** in each widget.
  - **No**, Escape, or a click outside the dialog keeps the old device. Nothing stops.
  - If the new device goes away while the dialog is open, the dialog closes and nothing changes.
- If the chosen device goes away while no widget is active, the menu bar is empty again, unless exactly one other device is ready: the bar then chooses that one.
- A second device that comes does not change the chosen device.
- If the app cannot reach the ADB server, the menu bar says "adb is not reachable", gives the reason, and offers **Retry**. One **Retry** is for all three widgets.

### 1.3 The scrcpy widget

- It is the scrcpy viewer. It has no device drop-down and no status line: the menu bar chooses the device. It has the display drop-down, **Start** and **Stop**, the keyboard button, the plugin panel (with Back, Home and Recents in its Navigation card), touch, the wheel and the keys. See the [scrcpy intent](../scrcpy/INTENT.md) and the [plugin platform intent](../plugin-platform/INTENT.md).
- The plugin panel stays inside the area of the scrcpy widget.
- A mirror that stops with an error shows the error in the mirror area, where the picture was.

### 1.4 The terminal widget

- It is the terminal. It has no device drop-down and no status line: the menu bar chooses the device. It has **Start** and **Stop**, **Root** and **Unroot**, the screen, the scrollback, copy and paste, and the quick commands with their dialog. See the [terminal intent](../terminal/INTENT.md).
- The toolbar shows the user of the shell that runs, `as root` or `as shell`.
- When the shell ends, the screen shows why, as today.
- **Root** and **Unroot** restart the ADB daemon of the device. A mirror and a log stream of that device stop then, with an error. The terminal starts its shell again by itself, as today. The scrcpy widget starts again by itself when the device is back (see [section 1.6](#16-starting-by-itself)). The logcat widget does not: the user presses **Start** again.

### 1.5 The logcat widget

- The toolbar has one row. At the left, **Start** or **Stop** (or **Retry** when adb is not reachable). At the right, the quick filter: the PID, TID, Tag and Message fields, each with its button for matching case, then the level buttons V, D, I, W, E and F.
- The quick filter works as in the logcat viewer: it applies when the user stops typing, each field has its drop-down of recent values, and the matches show highlighted in the rows. See the [logcat settings intent](../logcat-settings/INTENT.md).
- **Start** streams the log of the chosen device. The log starts only when the user presses **Start**. **Stop** ends the stream. The log stays after **Stop**, and the user can still filter it and copy from it. The next **Start** begins a new log.
- The table has the same columns as the logcat viewer. It follows the newest line. It stops following when the user scrolls up or clicks a line, and follows again when the user scrolls to the end.
- **Copy.** The user selects rows with a click, Shift+click and the keys. A right-click opens a menu with one item, **Copy**. Cmd+C (macOS) or Ctrl+C copies too. The status line says how many lines were copied. To read a long line in full, the user copies it and reads it in another program.
- The status line is the only one of the window. It shows the state of the stream, the number of lines, the number of rows shown, and what was just copied.
- The logcat widget does not have: the search, the filter list and its panel, files, the explorer, bookmarks, the detail panel, saving, the pause button, the theme choice, and a new window for the stream.
- The widget uses the filter list that the logcat viewer keeps, and does not change it. When one or more filters are on, the widget shows a chip. See the [logcat-fork intent](../logcat-fork/INTENT.md). The widget keeps the recent values of the quick filter in the same place as the logcat viewer, so the two share them.

### 1.6 Starting by itself

The scrcpy widget and the terminal widget start by themselves in two cases. The logcat widget never does: its log starts only when the user presses **Start**.

- **At the start of the app.** Each of the two waits up to 30 seconds for the chosen device to be ready, then starts. The wait is for the device that the menu bar shows. If the user chooses a device in these 30 seconds, the widgets start with it. After 30 seconds with no ready device, nothing starts, and the user presses **Start**.
- **After the device went away.** If a mirror or a shell ends with an error because the device went away (unplugged, or the connection broke), the widget waits up to 30 seconds for the same device to be ready again, then starts. After 30 seconds, nothing starts.
- **A stop by the user is final.** A widget does not start again by itself if the user stopped it with **Stop**, if the shell ended because the user typed `exit`, or if **Yes** in the change-device dialog stopped it. A stop by the user also ends a wait.
- **Only for a device that went away.** A mirror or a shell that ends with an error while the device stays connected does not start again. It would end again at once. The error shows, and the user presses **Start**.
- If the user starts a widget while it waits, the wait ends.
- A fork window does not start anything by itself. The Logcat page is its purpose.
- The widget shows no count-down. While it waits it looks as it does when idle.

### 1.7 Buttons that a site adds (web)

- A site can add buttons to the rail of the web page. A button has the name of a Lucide icon, such as `house`, and a title. The title shows under the icon and in the tooltip. A title that is too wide for the rail ends with dots.
- A button shows under the two pages, a little apart from them. It is never marked as the page shown. A press runs the function that the site gave. The page does not change.
- The site adds a button with `ivNav.addButton({icon, title}, onClick)`. The call gives a function that takes the button away.
- The site can call it before the viewer starts, for example in `host.js`. The viewer shows the buttons when it starts. It also shows a button that the site adds later.
- An icon name that Lucide does not have shows a question mark. An `onClick` that throws, or whose promise fails, is logged in the console. The viewer goes on.
- The buttons do not stay after a reload: the site adds them again.
- The desktop app has no such buttons.

## 2. Where it works

This section lists each target.

| Target | What you get | Devices |
|---|---|---|
| Desktop, macOS and Windows | `iv_integrated_desktop`, a window app | The ADB server of the machine. The app starts the server if necessary. |
| Web | `integrated-web/index.html`, a page beside the other pages of the web build | The website's host, through `window.ivAdbHost`, as for the other pages. |

The integrated view is not in VSCode.

The scrcpy viewer and the terminal have no app of their own: they are in the integrated app only. The logcat viewer stays as its own app on the web, `logcat-web/index.html`, and does not change for the user. On the desktop, the logcat viewer is the Logcat page of the integrated app.

## 3. Targets

This section lists the numbers that the integrated view must meet. Use a release build to measure them.

| What | Target |
|---|---|
| Start of each widget | As in the intent of its feature: the first picture of the mirror in less than 2 s, and the prompt of the shell in less than 1 s |
| A frame of the whole window, while all three widgets run | Less than 8 ms on the development Mac |
| Processor use while nothing changes | Near zero: the app draws only when a widget has something new, or for input |
| Memory of the desktop app | The window once (about 130 MB), plus what the intent of each feature adds |
| The web page | One WebAssembly program, which loads once |

## 4. Not in this feature

This section lists what the integrated view does not do. Each item can come later.

- A side bar, routing between apps, or the full logcat viewer in the same window.
- Search, the filter list, files and bookmarks in the logcat widget.
- A new window for the log stream.
- More than one device at a time.
- Starting the widgets again by themselves after a change of device (the user presses **Start**).
- A count-down or a note in the widget while it waits to start by itself.
- Starting the logcat widget by itself.
- Keeping the sizes of the widgets between runs.
- A status line for the scrcpy widget and the terminal widget.
