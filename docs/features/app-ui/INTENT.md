# App and UI: intent

The **app** is the part that the user sees and touches. The app has a window, a log table, panels and a top bar. The same app runs on desktop, on the web and in VSCode.

## 1. Moving through the log

This section describes how the user moves through, selects and copies log lines.

- The user can scroll, fling, drag the scrollbar or jump to any line.
- The user can do these actions also while a load continues.
- A **panel** is the list of lines that pass one layer. The log is one panel, and the search results are another. A panel shows the whole selected line.
- A click selects one line.
- A Shift-click or a drag selects a range of lines.
- **Ctrl-click** (**⌘-click** on macOS) adds a line to the selection. On a selected line, it takes the line out. So the user can select lines that are apart.
- After a Ctrl-click, Shift-click and Shift with an arrow key extend from the line that the user Ctrl-clicked last. The other lines stay selected.
- Ctrl+Shift-click adds the lines from the line that the user Ctrl-clicked last. A Ctrl-drag adds a range.
- A click, or an arrow key without Shift, selects one line again.
- In the search results, a click shows the line in the log. A Ctrl-click or a Shift-click only selects.
- A copy and the right-click menu take all the selected lines, in row order. A copy takes the first 10,000 of them.
- The panel shows the line that the user clicked last, also when a Ctrl-click took it out.
- **⌘C** copies the selected lines whole.
- A copy takes up to 10,000 lines at a time.
- If the selection is longer, the app copies only the first 10,000 lines. The status bar says so.
- A right-click on a line, in the log or in the search results, opens a menu. The menu acts on the selection.
- For one line, the menu starts with **Copy 1 line** and **Bookmark line**.
- For several lines, the menu starts with **Copy N lines**. It has no bookmark.
- Then the menu has the copies of fields: **Copy N lines as: File name**, **Tag** and **Message**. **More fields** opens a sub-menu with **Time**, **PID**, **TID** and **Level**.
- Then the menu has the filters: **Copy N lines as filter: Tag**. **More filters** opens a sub-menu with **Message**, **PID** and **TID**.
- Past the copy limit, each item says **first 10,000 lines**.
- A sub-menu opens when the mouse is on its item. On the way to the sub-menu, the mouse can cross other items.
- A right-click on a line outside the selection selects that line first.
- A copy of a field gives one value for each line, in row order, one under the other. Values that repeat stay.
- A line that is not logcat gives an empty value for each field, except the message.
- The file name is the name of the file, without its folder. A streamed line gives the name of its capture file.
- A filter is for the user to paste into a filter field. The app does not make the filter.
- A filter takes each different value one time, in row order. It leaves out empty values. It puts `\` before each of `\ . + * ? ( ) | [ ] { } ^ $`. It joins the values as `(a)|(b)`.
- A filter has no anchors. So it matches anywhere in a field, as a typed filter does.
- There is no filter of the level, because a filter chooses levels with buttons.
- If no line has the field, a filter does not change the clipboard. The status bar says so.
- The status bar says what a copy gave, for example "Copied 3 tags" or "Copied a filter of 2 tags".
- The view at the bottom follows the newest line.
- The view at the bottom keeps following while files load.
- The view at the bottom stops following when the user scrolls up or clicks a line.
- A new filter clears the selection. It does not change text that the app already copied.
- The panel at the bottom right shows the whole selected line: the time, level, PID, TID, tag and file name, and the message under them.
- The user can select text in each field of that panel, by a drag or a double-click. A selection stays in one field.
- **⌘C** (**Ctrl+C** on Windows and Linux) copies the selected text of the field. It does not copy the selected lines.
- A right-click on a field opens a menu with **Copy**. Copy takes the selected text, or all of the field when no text is selected.
- The fields are in two columns when each value fits on one line in its column. If not, there is one field on each line, and a long value goes on more lines. Fields never go over each other.
- A copy takes the selected lines from memory. It reads from the files only the lines that the app never held.
- The app builds each copied line again from its fields, in the `threadtime` layout of logcat.
- The PID and TID are right-aligned to 5 characters.
- The app pads the tag to 8 characters. Then `: ` follows.
- The app copies a line that logcat wrote byte for byte.
- Lines do not scroll sideways.
- Text that does not fit ends with "…". The user can let a long message go on more lines first: see [Logcat wrap](../logcat-wrap/INTENT.md).
- The user can drag the column widths.
- The app does not keep the column widths after a restart.
- The time column shows the full timestamp.

## 2. Filters and bookmarks belong to the app

This section describes filters and bookmarks, and who keeps them.

- The app manages the filters and the bookmarks. The app also manages any storage of them.
- The **engine** applies the filters that it gets. The engine does not know about bookmarks.
- A **bookmark** marks one line.
- The user adds a bookmark to a line from the right-click menu. The user adds one bookmark at a time.
- A user can have up to 20 bookmarks.
- A click on a bookmark goes to its line.
- The **×** on a bookmark removes it.
- The app does not keep bookmarks after a restart.
- A bookmark is grey when the applied filters hide its line.
- A click on a grey bookmark does nothing.
- Opening other files clears the bookmarks.
- A panel has one set of filters.
- Another panel with other filters has its own engine.
- The level buttons apply when the user presses them.

## 3. The top bar

This section describes the top bar, its groups and how it fits a narrow window.

The top bar has two rows, in four groups:

| Group | Row 1 | Row 2 |
|---|---|---|
| Files | **Open files** | **Save** |
| Device | the device chooser | **Start** (or **Stop**, **Retry**), and pause |
| Filter and search | the time filter, the four quick-filter boxes (PID, TID, tag, message) with their case buttons, then the 6 level buttons | the search box, its case button and **Re** |
| Theme | the theme drop-down | (empty) |

- Thin lines divide the groups.
- The quick filter and the search are always on screen.
- **Ctrl+F** (⌘F on a Mac) moves the keyboard focus to the search box. It also selects the text in the search box.
- The device group shows only where the app can reach devices.
- When the window is narrow, the quick-filter boxes become narrower.
- The tag box becomes narrower first.
- With devices, nothing overlaps down to a window of about 1,170 px.
- Without devices, nothing overlaps down to a window of about 980 px.

## 4. Appearance and text

This section describes how the app looks and what text it must show.

- The interface has five themes, each in a dark form and a light form. The theme drop-down lists the ten. See the [themes intent](../themes/INTENT.md).
- Until the user picks a theme, the app uses Graphite in the form of the system, and follows the system.
- The app keeps the theme that the user picked between runs.
- All views look and behave alike.
- All views share one set of components and design tokens. A **design token** is a named style value, such as a color or a size.
- The first look is **Graphite**. It uses plain neutral greys and corners with a small radius.
- The app uses color only where color has a meaning: warnings, errors, fatal lines and the user's filters.
- A filter's color is one of 10 marks.
- Each mark stays readable in both modes.
- Log text can include Korean, but rarely. The Korean text must be readable. **(assumed)** Log files are UTF-8.
- Typing Korean in the filter and search fields is good to have. It is not required.

## 5. Targets

This section lists the targets for the app.

| Item | Target |
|---|---|
| Log lines scrolled on screen | in one or two frames |
| Memory of the window | about 130 MB, accepted as the cost of a window |
| Scroll delay on a slow disk | up to 300 ms |
