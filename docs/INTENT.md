# Integrated Viewer: intent

What the tool must do, and why. How it does it is in [DESIGN.md](DESIGN.md).

Items marked **(proposed)** or **(assumed)** have not been confirmed.

## 1. Why

Integrated Viewer is a support tool for Android development. It starts as a **Logcat Viewer** that replaces a web app which is slow and uses too much RAM on large logs.

## 2. Scope

| Feature | When |
|---|---|
| Logcat Viewer: open files, filter, search, bookmark, select a device, stream, save | now |
| Integrated shell | later, plan only |
| Scrcpy viewer | later, plan only |

## 3. Platforms and constraints

- Desktop (Windows and macOS) first. Web (WASM) second.
- C++23. The interface is built with Dear ImGui, following the Elm Architecture.
- The log engine has no UI dependency, so it can be moved to any other front end.
- The code follows [STYLE.md](../STYLE.md).
- It uses far less RAM than the current web app.

## 4. Log input

| Item | Requirement |
|---|---|
| Volume | 10 GB, split into files of about 100 MB |
| Format | `threadtime`, with or without a year |
| File order | The user decides. Files are sorted alphabetically by default and can be reordered. The chosen order is taken to be time order. |
| Line boundaries | A line is never split across two files |
| Lines that do not parse | Shown greyed out, where they are, with their whole text as the message and level unknown. Only conditions on the message, and search, can match them: a filter on time, PID, TID, level or tag, or a level button, hides them. Example: `--------- beginning of crash`. They count towards line numbers. |
| Line length | Very long lines are assumed not to occur, and nothing limits them. A file without line breaks would be held in memory whole. |
| Live input | From a device over ADB. The rate is limited by ADB and has not been measured. |

## 5. Behaviour

### 5.1 Opening and loading

- The user opens the tool and selects files. The latest filters are applied as the files load.
- Results appear as each part of the input is finished. Nothing waits for the whole load.
- A new filter, applied while loading or afterwards, does not stop the load or the stream. What is loaded is checked again with the new filter, and what loads meanwhile is checked with it at once.

### 5.2 Filters

Every filter has a checkbox that enables or disables it. There are three kinds:

| Kind | Effect |
|---|---|
| Positive | keeps matching lines, and may give them a color |
| Negative | removes matching lines |
| Color | colors matching lines, and never changes which lines are shown |

Evaluation order, for enabled filters:

1. A line matching any negative filter is hidden.
2. If there are positive filters, they are tried in order until the first match, which supplies the color. A line matching none of them is hidden.
3. The first matching color filter overrides that color.
4. The quick filter narrows the result further: a line must pass the above and match it too.

The filter list and the quick filter are two layers, which a line passes one after the other. The quick filter is checked only on lines that passed the list, so a change to it checks only those lines again, and a block with no such line is not read again. A change to the list checks every block again. Neither reads the files from the start or stops what is loading.

- A filter can test the level, PID, TID, tag and message. All conditions set in one filter must match. A condition on an empty field does not match.

| Condition | Matches when |
|---|---|
| Level | the line's level is one of the chosen ones. None chosen means any. |
| PID, TID, tag, message | a regular expression (RE2 syntax) is found anywhere in the field. So `12` also matches the PID 1277, and `^12$` only 12. Case-sensitive or not, **(assumed)** chosen for each field separately. Ignoring case covers accented and other non-English letters. Look-aheads, look-behinds and back-references are not supported. |

- There is one **quick filter**: level, PID, TID, tag and message, in the top bar. Levels are chosen with a button each. It has no name, shows in the filter panel while it is on, and can be cleared there.
- The text the quick filter matched is highlighted in the log. Other filters are not highlighted for now.
- A filter may be given a name. Without one it is shown as a summary of its conditions.
- A single checkbox enables or disables all filters at once.
- There are no ready-made filters for the levels. Warnings, errors and fatals are colored without a filter.
- Each filter has an ID, made by the UI. A set of filters with a repeated ID, or with a pattern that is not valid, is rejected whole. **(assumed)** The patterns of disabled filters are not checked.
- A filter that is on must have at least one condition. A set with a blank filter is rejected, since it would match every line.
- About 10 filters are on at once, and up to 20.
- The engine knows nothing of colors. The UI finds which color and positive filters match each line it shows, and picks the one that colors it, by the order above.
- A change to the filter list that affects which lines are shown takes effect on **Apply** or **Enter**.
- The quick filter takes effect on **Enter**, and by itself **(assumed)** once typing pauses. A level button applies as it is pressed. Neither applies changes waiting in the filter list.
- Any change to a color filter, to a filter's color, or to the order of filters only redraws, at once and without Apply. No file is read for it.

### 5.3 Search

- The top bar has two rows in four groups, side by side: **Open files**; the device (the chooser, and under it Start or Stop, and pause); the **quick filter** with the seven level buttons on the first row and the **search** under it; and the theme (System, Dark or Light, and under it a drop-down of looks, which holds only Default for now). Both the quick filter and the search are always there.
- Search lists the matching lines separately. Pressing a result jumps to that line in the log.
- **Ctrl+F** (⌘F on macOS) goes to the search field, which is always on the second row: it takes the keyboard and selects what is in it.
- The **Re** button next to the search field says whether the search is a regular expression. It is off at the start, and then what is typed is searched as it is, every punctuation mark of it meaning just itself. With it on, the text is a regular expression. Pressing the button searches nothing: Enter does, as for the case button.
- A search is one pattern (RE2 syntax), case-sensitive or not, matched against the row as shown: its time, PID, TID, level, tag and message joined by one space, with no `:` and no padding. The line number is not part of it. A line that is not logcat is its text.
- The matched text is highlighted, which is the UI's job.
- Only lines that the log shows are searched: those that pass the filter list and the quick filter.
- A search is a snapshot. It covers the lines the log shows at the moment **Enter** is pressed, including during loading or streaming, and no line that loads later. Pressing **Enter** again searches again, and takes in the lines loaded since. The tool says how much was covered.
- A new search cancels the previous one.
- A new filter does not cancel the search. It is run again over the same lines, with the new filters, and its results are built again.

### 5.4 Moving through the log

- The user can scroll, fling, drag the scrollbar and jump to any line, including while loading continues.
- A panel shows the whole of the selected line.
- A click selects one line, and Shift-click a range of lines. **⌘C** copies them, up to 10,000 lines at once.
- A **right-click** on a line, in the log or the search results, opens a menu about the selection: copying it, and, when it is one line, bookmarking it. A line outside the selection is selected first.
- A view at the bottom follows the newest line, also while files are loading, until the user scrolls up or clicks a line.
- New filters clear the selection, with the text taken from it for copying.
- Copying takes selected lines from memory, and reads from the files only those never loaded.
- A copied line is a logcat line rebuilt from its fields, in logcat's `threadtime` layout: PID and TID right-aligned to 5, the tag padded to 8, then `: `. A line logcat wrote copies byte for byte.
- Lines do not scroll sideways: what does not fit is cut with "…". Column widths can be dragged, and are not kept after a restart for now.
- The time column shows the full timestamp.

### 5.5 Live streaming

- The user selects a device, then starts and stops the stream.
- The view follows the newest line until the user scrolls up.
- **Pause freezes the view only.** Capture continues.
- Streamed logs are written to a temporary file, one for each stream: `temp-live-run/logcat-<timestamp in ns>.log`, beside the program on desktop, and in the browser's private file system on the web.
- A new stream starts fresh, from the newest line the device holds.
- The files stay after the stream. At app start, those last written more than 3 days ago are deleted. Viewing and downloading them comes later, and so does deleting them by hand.

### 5.6 Saving

- **Save** writes all streamed logs to a file the user chooses. Filters do not change what is saved. The button is under **Open files** in the top bar, and is on only while a stream runs. The system's save dialog starts with the capture's name. On desktop the system asks for the file. In a browser there is no dialog: the log is **downloaded**, to the browser's download folder, as a file named like the capture. Where a page has no devices, or talks to a host's engine, Save is off.
- The **Explorer** has a **Save** button too, next to Open: it writes the content of all the ticked files into one file, in the order of their file names. It is on only when every ticked file is **past streaming data**, the logs the app captured itself; with any other file ticked it is off. The status bar says how it went.
- **(assumed)** Saving while the stream runs covers what had arrived when Save was pressed.
- A new stream, or opening files, does not warn: the earlier stream's file stays.

### 5.7 Filters and bookmarks belong to the UI client

- Lines can be bookmarked, one at a time, from the right-click menu. Up to 20 at once.
- A bookmark jumps to its line, and is removed with its **×**. Bookmarks are not kept after a restart, for now.
- The UI client manages filters and bookmarks, including any storing of them. The engine only applies the filters it is given, and knows nothing about bookmarks.
- A bookmark whose line the filters hide is greyed out and cannot be clicked. The filters that count are those applied.
- Bookmarks are cleared when other files are opened.
- A panel has one set of filters. Another panel with other filters has its own engine.

### 5.8 Appearance and text

- The interface has a dark and a light mode, and the user can switch between them. It starts with the system's mode.
- All views look and behave alike: they share one set of design tokens and components.
- Log text can include Korean, though rarely in practice. It must be readable. **(assumed)** Log files are UTF-8.
- Typing Korean into filter and search fields is good to have, not required.

## 6. Performance targets (proposed)

| Item | Target |
|---|---|
| First rows visible after opening | under 1 s |
| 10 GB loaded and filtered, from a local SSD | at most 15 s |
| Scrolled rows on screen | within one or two frames |
| Sustained stream ingest | 100,000 lines/s without dropping |
| Private memory | under 500 MB |

## 7. Open questions

1. What rate does a real device stream at over ADB?
