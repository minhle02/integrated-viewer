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
