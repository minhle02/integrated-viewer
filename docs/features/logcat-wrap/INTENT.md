# Logcat wrap: intent

A long message can take several lines in the log, so that the user reads all of it in its place.

The mockup is [logcat-wrap](../../ui-mockup/logcat-wrap/index.html).

## 1. Why

This section gives the reason for the feature.

- The log shows each message on one line. It cuts a long message with "…".
- The **Selected line** panel shows all of the message, but only for one line at a time. The user often needs several long messages together, with the lines around them.
- The logcat widget of the Integrated page has no **Selected line** panel.

## 2. Terms

This section gives the words that this feature uses.

| Term | Meaning |
|---|---|
| log line | One line of a log file. The table shows it as one row. |
| text line | One line of text on the screen. A row has one or more text lines. |
| wrap | To show one message on more than one text line. |
| max lines | The largest number of text lines that one message can take. |
| view | A place that shows the log: the Logcat page, or the logcat widget of the Integrated page. |
| separator | One of the characters `, ; : / = & \| ) ] } .` |

## 3. What the user gets

This section describes what the user sees.

### 3.1 The settings

- The Settings page has a part **Logcat**, after **Appearance**.
- **Max lines per message** is for the Logcat page. It applies to the log and to the search results.
- **Max lines per message in the widget** is for the logcat widget.
- Each setting is a whole number from 1 to 10. The default is 1.
- With 1, the view looks and works as it does without this feature.
- The page refuses any other value and shows the reason, as for each number on that page.
- A change applies at once in this window. The viewer keeps it between runs. Other open windows keep their value until they start again.
- An app without the widget does not show **Max lines per message in the widget**.
- **Table borders** turns the lines between rows and columns on or off, in every view. The default is off. See 3.6.

### 3.2 A wrapped message

- Only the message wraps. The line number, time, PID, TID, level and tag stay on the first text line.
- The text continues under the message column. The other columns are empty there, so a time and a tag always start a new log line.
- Both views look the same.
- A row is as tall as its message needs, up to the max lines. A short message takes one text line.
- The first text line has the height of a row, 20 px. Each text line after it adds 16 px.
- If the message does not fit in the max lines, the last text line ends with "…".
- The message wraps again when the user drags a column or changes the size of the window.

### 3.3 Where a text line breaks

The app looks back from the last character that fits. It uses the first of these rules that gives a break:

1. After the last space.
2. After the last separator. A break is never between two digits, as in `21.5` or `10:15:02`. A break is never between two separators, as in `://`.
3. After the last character that fits.

Rules 1 and 2 look only in the second half of the text line. So a short word before a long one does not leave a text line almost empty.

A break adds nothing to the text and removes nothing from it.

### 3.4 Colors

- The highlight of a search hit or a quick filter continues across a break. The colors of a painter plugin do too.
- When a hit or a paint is in the part that is cut, the "…" has its color.
- The selection and the color of a row cover all its text lines.

### 3.5 Moving through the log

- A click on any text line of a row selects the row.
- A drag, Shift-click, Ctrl-click and the right-click menu work on rows, as without this feature.
- An arrow key brings all of the new row into view. If the row is taller than the view, its first text line is at the top.
- **Page Up** and **Page Down** move by the height of the view.
- The wheel moves the same distance for tall rows and for short rows.
- A view that follows the newest line shows the end of it at the bottom edge.
- When the setting or the width of a column changes, the row at the top stays at the top. A view that follows stays at the end.
- A click on a search result shows its row in the log, and the row stays in view while the rows around it load.
- A copy gives the same text as without this feature. It has no added line breaks.

### 3.6 Table borders

- With **Table borders** on, a thin line separates each row from the next, and each column from the next. This applies to the log, the search results and the logcat widget.
- The line of a row is under its last text line. So the user sees where each message ends.
- The line of a column is below the edge that the user drags in the header.
- The borders take no room. The text and the number of rows in view stay the same.
- The borders have the faint line color of the theme.

## 4. Targets

This section lists where the feature works, and the numbers that it must meet. Use a release build to measure the numbers.

| Target | Wrap |
|---|---|
| Integrated app, desktop and web | Yes: the Logcat page and the widget |
| Logcat app, desktop and web, also with a remote engine | Yes: the Logcat page |
| VSCode | No. It has its own table |

| What | Target |
|---|---|
| Time of a frame with a max of 1 | Not longer than before this feature |
| Time of a frame with a max of 10 | 1 ms longer at most |
| Memory | No growth with the number of rows |
| Opening time | Not longer than before this feature |

## 5. Out of scope

This section lists what the feature does not do. Each item can come later.

- Wrap in VSCode.
- Wrap of the tag or of another column.
- A button that changes the max lines outside the Settings page.
- Column widths that the viewer keeps between runs.
- A change to the **Selected line** panel. It has its own rule for breaks, so it can break a message at other places.
- A scroll to the side.
