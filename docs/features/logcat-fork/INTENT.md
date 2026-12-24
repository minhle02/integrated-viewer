# Logcat fork: intent

This file says what the user gets when the log of the integrated view opens in full, in the same window or in a new window.

The integrated view shows a small log for a quick look. Often the user wants the whole log: the filter list, the search, bookmarks and the detail panel. The integrated view must not stop for this. So the integrated app gets a second page, the full logcat viewer, on the same log. The user switches between the two pages with a rail at the left. The user can also **fork** the log into a new window, which then streams on its own.

The integrated app becomes the app that the project releases. The other apps join it later, each as a page of the rail.

The [mockup](../../ui-mockup/logcat-fork/index.html) shows each state.

These words have one meaning in the logcat fork documents. The words widget, device bar, chosen device and active have the meanings that the [integrated view intent](../integrated-view/INTENT.md) gives.

| Term | Meaning |
|---|---|
| page | What the window shows below the device bar: the **Integrated** page (the three widgets) or the **Logcat** page (the full logcat viewer). |
| rail | The narrow bar at the left edge of the window. It has one button for each page. |
| expand | Go from the logcat widget to the Logcat page of the same window. |
| fork | Open a new window of the app on the Logcat page, with a copy of the log, which then streams on its own. |
| source window | The window that the user forks from. |
| fork window | The window that a fork opens. |
| source capture | The capture of the source window: the file that its stream writes. |
| join | The place where the copy of the source capture ends and the fork window's own stream starts. |

## 1. What the user gets

This section lists what the user can do.

### 1.1 The rail

- The rail is at the left edge of the window, from the top to the bottom. It has two buttons: **Integrated** and **Logcat**. Each button has an icon and a short name below it. The button of the page shown is marked.
- A click on a button shows its page. ⌘1 and ⌘2 (Ctrl+1 and Ctrl+2 on Windows and on the web) do the same.
- The device bar is above both pages. It is the same bar, with the same chosen device.
- A page that is not shown keeps running. The mirror, the shell and the stream go on while the user looks at the Logcat page.
- The app starts on the Integrated page. A fork window starts on the Logcat page.
- The sizes of the widgets, the splitters of the Logcat page and the scroll places stay when the user switches pages.

### 1.2 One log, two views

- The logcat widget and the Logcat page show the same log. They are two views of it. A switch between them loses no line and does not read the log again.
- The quick filter is the same in both. A change in one shows at once in the other.
- The filter list, the search and the bookmarks are made on the Logcat page. The filter list applies to the widget too. When one or more filters of the list are on, the widget toolbar shows a chip, such as **3 filters**. A click on the chip opens the Logcat page with its filter list.
- Each view keeps its own scroll place and its own selection.
- **Start**, **Stop** and **Retry** work in both. The Logcat page also has the pause button.
- The Logcat page has no device drop-down. The device bar chooses the device for it, as for the widgets. A change of device while the log streams asks first, as the integrated view does.
- Files opened on the Logcat page replace the log in both views, as in the logcat viewer. The widget then shows those files.
- The theme drop-down is in the device bar, for both pages. The Logcat page does not have its own theme choice.

### 1.3 Expand

- The logcat widget toolbar has a **Full view** button. It shows the Logcat page. It does the same as the **Logcat** button of the rail.

### 1.4 Fork

- The logcat widget toolbar and the top bar of the Logcat page have a **New window** button.
- The button works when the log is a capture: a stream that runs, or a stream that has stopped. When the log is a set of opened files, or no log, the button is off. Its tooltip says why.
- **New window** opens a new window of the app:
  - on the Logcat page.
  - with the same chosen device.
  - with the same quick filter: the PID, TID, Tag and Message fields, their case buttons and the level buttons.
  - with the filter list that the app keeps between runs. The search, the bookmarks and the selection do not come along.
- **If the source window still streams:** the fork window shows the whole log, from the start of the source capture, and streams on by itself. It writes its own new capture.
  - No line is lost at the join, and no line is there twice.
  - While the fork window copies the source capture, the status line says **Joining the log of the other window**. The rows show as they come.
  - In rare cases the fork window cannot find the join, for example if the source window stopped before it wrote the newest line. The fork window then keeps all of the source capture, then its own stream. The status line says **Some lines may be missing where the two logs join.**
  - If the device is not ready in the fork window, the fork window opens the source capture as a file instead, and the status line says why.
- **If the source window does not stream any more:** the fork window opens the source capture as a file. It does not stream. **Start** begins a new log, as always.
- The source window does nothing for a fork. It does not slow down and it does not wait.
- After the fork, the two windows are separate:
  - **Stop**, **Start**, filters and files in one window do not change the other.
  - If one window closes, the other keeps working.
  - Each window has its own capture. Both stay in the captures folder, as other captures do.

## 2. Where it works

This section lists each target.

| Target | The new window | The source capture |
|---|---|---|
| Desktop, macOS and Windows | A new process of `iv_integrated_desktop`, with the same `--adb`. | The fork window reads it in `temp-live-run`, beside the program. |
| Web | A new tab of `integrated.html`, at the same address. | The fork window reads it in the private file system of the browser (OPFS). Both tabs have the same origin, so they share it. |

The fork window reaches the device as the source window does: through the ADB server of the machine, or through the website's host (`window.ivAdbHost`). Two streams of one device at the same time are normal for ADB.

## 3. Targets

This section lists the numbers that the feature must meet. Use a release build to measure them.

| What | Target |
|---|---|
| A switch of page | The next frame shows the new page. Nothing is read again. |
| The first rows in the fork window, desktop | Less than 1 s after the window shows, for a source capture of any size. |
| The copy of the source capture, desktop | At least 500 MB/s on the development Mac. |
| The copy of the source capture, web | As fast as opening the same capture as a file. |
| The wait for the join | 2 s at most. After that, the fork window keeps all of the source capture (see 1.4). |
| Lines lost at the join, when the join is found | None. |
| Memory of the window | The Logcat page adds only what the logcat viewer adds to a window. The log is not held twice. |

## 4. Not in this feature

This section lists what this feature does not do. Each item can come later.

- Pages for the scrcpy viewer and the terminal, and the merge of the other apps.
- A fork of opened files.
- The search, the bookmarks and the selection in the fork window.
- Any link between two windows after the fork, such as filters that follow each other.
- A choice of theme in the integrated app.
- Keeping the page shown, or the sizes, between runs.
