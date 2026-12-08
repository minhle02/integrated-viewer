# Desktop viewer: manual checklist

Step 7 of task 3.6, and the bookmarks (items 20 to 23). These need a person, a real window and real logs. The rest is covered by `ctest`: the views are driven with mouse and key events over the real engine, and the app draws each of its states in a hidden window.

Use a release build, which is the one to judge speed by:

```sh
cmake --preset macos-release && cmake --build --preset macos-release
build/macos-release/apps/desktop/iv_desktop
```

| # | Do | Expect | OK |
|---|---|---|---|
| 1 | Start the app | the window appears at once, in the system's theme | |
| 2 | Press **Open files**, choose several logs | the system's chooser takes several; a dialog lists them sorted by name | |
| 3 | Move one, leave one out, press **Open** | they load in that order, and rows appear before the load ends | |
| 4 | Give the chooser up | nothing changes | |
| 5 | Open a file with a Korean name, and one with Korean lines | both are read, and the text is readable | |
| 6 | Scroll with the trackpad and a mouse wheel, fling | smooth, with no jumps | |
| 7 | Drag the scrollbar to both ends | the first and last line are reached | |
| 8 | Scroll to the bottom during a load | it follows, until you scroll up or click | |
| 9 | Drag a column's edge | the column resizes | |
| 10 | Click, Shift-click and drag to select, ⌘C, paste elsewhere | the lines, as in the files | |
| 11 | Scroll into the middle of a large log, then press a level button | the old rows go at once; the log narrows, with the same place at the top | |
| 12 | Type in a quick filter field and stop | it applies after half a second, with the match highlighted | |
| 13 | Add, edit, reorder, untick and remove filters | Apply lights up only when the files must be read again | |
| 14 | Apply a filter during a load | the load starts again | |
| 15 | Enter a filter that is not a valid pattern | it says which filter, and the log is unchanged | |
| 16 | Search, then click results | the log jumps to each line and selects it | |
| 17 | Switch the theme, and change the system's while on **System** | the window follows | |
| 18 | Resize the window and drag the three dividers | nothing is cut off or overlaps | |
| 19 | Leave it idle and look at Activity Monitor | no processor use | |
| 20 | Right-click a line with the trackpad, a mouse and Ctrl-click | a menu at the pointer: **Copy 1 line**, **Bookmark line** | |
| 21 | Select several lines, right-click inside them | **Copy N lines** only; it copies them | |
| 22 | Bookmark lines from the log and the search results, then click each | the log jumps to the line and selects it | |
| 23 | Filter some bookmarked lines out, then clear the filter | their bookmarks grey out and do nothing, then come back; **×** removes one | |

## Streaming over ADB

Items 24 to 34 need a device with USB debugging on. The layout is boards 10 to 15 of the [mock](https://claude.ai/artifact/DRfuzRFkAy6XycWeJwDzZf).

| # | Do | Expect | OK |
|---|---|---|---|
| 24 | Run `adb kill-server`, then start the app | the window appears at once, and the device soon after | |
| 25 | Start the app with `--adb /nowhere` while no server runs | **adb not reachable**, with the reason on the status line; **Retry** tries again | |
| 26 | Plug in a second device, and one that has not allowed this computer | the list shows all, and says why one cannot be picked | |
| 27 | Press **Start** | new lines appear and are followed; a `logcat-<number>.log` grows in `temp-live-run`, beside the program | |
| 28 | Scroll up, or press pause; then press it again | the view freezes while the line count grows; then it follows again | |
| 29 | Filter, search, bookmark and copy while streaming | they work as on files; new filters read the stream again from its start | |
| 30 | Press **Stop**, then **Start** | the lines stay after Stop; Start begins an empty log and a new file | |
| 31 | Unplug the device while streaming | **Stream stopped**, with the reason; what arrived stays | |
| 32 | Open files after, or while, streaming | the files replace the stream, and its file stays in `temp-live-run` | |
| 33 | Set a capture's date back 4 days with `touch -t`, then restart | it is deleted; newer captures and other files stay | |
| 34 | Stream a busy device for 10 minutes | no lines lost against `adb logcat`, and memory stays under 500 MB in Activity Monitor | |
| 35 | Press ⌘F (Ctrl+F on Windows), then type | the search field (second row) has the keyboard, and typing goes into it; pressing it again selects the text | |
| 37 | Look at the top bar | two rows in four groups with lines between them: Open files; device (chooser, then Start and pause); quick filter with the levels, then search; theme (System, Dark, Light, then a **Theme: Default** drop-down) | |
| 38 | Narrow the window to about 1200 px | the quick filter boxes shrink, tag first; nothing overlaps | |
| 36 | Search `a.b` or `(`, with **Re** off, then on | off: the text is found as typed, `(` is no error; on: `.` matches any character and `(` is refused as a wrong pattern | |
| 39 | While streaming, press **Save** (under Open files) and name a file | the system's save dialog starts with `logcat-….log`; the file has the whole stream so far; the status bar says "Saved … to …" | |
| 40 | Press **Save** with no stream running | the button is off, with a tooltip that says why | |
| 41 | Tick three captures of past-streaming-data, press the Explorer's **Save** icon, name a file | one file with the three, in the order of their names | |
| 41a | Tick a file of another folder (alone, or with captures) | the **Save** icon is off, and says only past streaming data can be saved | |
| 42 | Save over one of the ticked files | the app refuses, and the file is as it was | |
| 43 | The Explorer header | folder, **Open**, the save icon on the left; **Delete** alone at the right edge | |
| 44 | Stream, then press **Stop**; open the Explorer and look at the newest capture of past-streaming-data | it is no longer "in use": it has a checkbox | |
| 45 | Tick that capture and press **Save**; then tick it again and press **Delete** | the save writes it; the popup for Delete says that the log on screen is closed; after it the log is empty and the capture is gone | |

