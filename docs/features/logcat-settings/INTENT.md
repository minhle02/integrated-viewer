# Logcat settings: intent

The logcat viewer keeps the filters of the user between runs. It keeps the
case buttons of the quick filter, and the case and regex buttons of the search.
It also keeps
the values that the user recently used in the quick filter and in the search.
While a field has the keyboard, the drop-down under the field shows the recent
values that match the text in the field. The user can choose a value from the
drop-down.

This document uses these words:

| Word | Meaning |
|---|---|
| filter list | The filters in the filter panel, in the order of the user. Each filter has a kind, a name, a color, a checkbox, levels and patterns |
| quick field | One of the four fields of the quick filter: PID, TID, Tag and Message |
| recent list | The values that the user recently used in one field. The newest value is first |
| drop-down | The list under a field that has the keyboard |
| query | The text in the field, as the drop-down compares it with the recent list |
| distance | The number of characters of the query that a recent value does not have in order. See section 2 |
| spread | The number of other characters between the first and the last matched character of a value. See section 2 |
| setting, section, store | The words of [kvstorage](../kvstorage/INTENT.md) |

## 1. What the user gets

This section describes what the user sees.

### 1.1 The filter list

- **The filter list is there after a restart.** The viewer keeps each filter:
  its kind, name, color, checkbox, levels and patterns. It also keeps the order
  of the filters.
  - The viewer keeps the filter list as the panel shows it. It also keeps the
    changes that the user did not apply.
  - When the viewer starts, it applies the filter list. So the first file that
    the user opens shows the filtered lines.
- **The user can edit the settings file.** On desktop, the filter list is in
  the file `logcat.filters.toml`, with one block for each filter. A regular
  expression stays as the user wrote it.

### 1.2 The recent lists

- **Each quick field and the search field has a recent list.** Each list holds
  the 20 newest values of its field.
- **A quick field value goes into its list when the user leaves the field.**
  The user leaves the field with Enter, a click outside the field, the Tab key,
  or a choice from the drop-down. The value goes into the list only if the
  engine took the quick filter with that value. A value that the engine
  refused does not go into the list. An empty field adds nothing.
  - When the user leaves the field, the quick filter applies at once, if the
    pause in typing did not apply it yet.
  - Text that applied after a pause in typing does not go into the list before
    the user leaves the field. So a half-typed value does not go into the list.
- **A search pattern goes into its list when the user presses Enter**, and the
  engine took the search. When the user leaves the search field, no search
  starts, so nothing goes into the list.
- **A recent list has no copies.** When a value is in the list already, it
  moves to the top.
- **The recent list of the search field keeps only the text.** It does not keep the regex button or
  the case button. When the user chooses a pattern, the field gets the text,
  and the two buttons do not change. Then the search starts.

### 1.3 The drop-down

- **The drop-down is open while the field has the keyboard.** It opens when the
  field gets the keyboard, and it stays open while the user types. Enter,
  Escape, a click outside, the Tab key, or a choice closes it. The next key
  that the user types in the field opens it again.
- **An empty field shows all values of the recent list.** The newest value is
  first.
- **A field with text shows the values that match the query.**
  - A value matches when it has all the characters of the query in the same
    order, with other characters between them. The case of the letters does
    not matter. For example, `actmgr` matches `ActivityManager`. The
    drop-down marks the matched characters in each value.
  - A value with distance 1 or 2 also shows, with the chip "Did you mean", if
    the query is long enough (section 2). For example, the query
    `ActvtyMangr` matches `ActivityManager` with distance 0. If the query is
    the typo `ActivityMnaager`, the value `ActivityManager` has distance 1. So
    it shows with the chip.
  - The drop-down sorts the values by distance, smallest first. Then it sorts
    the values with the same distance by spread, smallest first. So a value that has
    the query in one piece comes before a value that has it in parts. For values
    with the same distance and the same spread, the newest value is first.
- **The drop-down is never blank.** If no value shows, the drop-down shows one
  short line. With text in the field, the line is "Enter or click outside
  to keep this value". With no text and no recent values, the line is "No
  recent values".
- **The drop-down is wider than a narrow field.** Its width fits the longest
  value that it shows, but it is at least as wide as the field. It has a
  minimum width and a maximum width (section 3). A value that is too long ends
  in "…".
- **The keys:** Down and Up move the selection in the drop-down. At first, no
  value is selected. Enter picks the selected value. With no selection, Enter
  keeps the text in the field.

### 1.4 The width of the field in use

- **The PID, TID or Tag field gets wider while the user is in it.** It takes the
  width from the Message field. When the user leaves the field, it gets its
  normal width again. The Message field and the search field are wide already.
- **The width that it takes is 360 at most.** The Message field keeps 60 at
  least. So in a narrow window the field gets less, or nothing.
- **Nothing moves while the mouse button is down.** So a click on a field or a
  button at the right of the wide field is never lost.

### 1.5 Turning the recent values off

The switch **Recent values** is on the Settings page, in the Logcat part. See
[logcat plugins](../logcat-plugins/INTENT.md), section 3.7.

## 2. Rules

This section lists the rules.

- **Distance.** Find the longest subsequence of the query that the value has
  in order. The distance is the count of query characters that are not in that
  subsequence. This is the length of the query minus the length of the longest
  common subsequence of the query and the value. Characters of the value that are not in
  the query do not count. Letters compare with no case.
- **Spread.** The value can have the matched characters in more than one
  place. The spread is the smallest count of other characters between the
  first and the last matched character, in any of those places. The
  drop-down marks the characters of that place. For the query `mgr`:
  - `xxmgr` has spread 0: the query is in one piece,
  - `xmxgxr` has spread 2,
  - `xmxxxxgxxxr` has spread 7.
- **Which values show.** A value with distance 0 shows. A value with distance 1
  or 2 shows with the chip "Did you mean", if the query is long enough:
  - a query of 1 or 2 characters allows distance 0 only,
  - a query of 3 to 5 characters allows distance 1,
  - a query of 6 characters or more allows distance 2.
- **The spread limit.** A value does not show if its spread is more than 3
  times the length of the query. A long value has most letters somewhere, so
  without the limit it would match almost every query. For example, `actmgr`
  matches `ActivityManager` with spread 9, and the limit is 18. So it shows.
  - For a value with distance 1 or 2, the spread counts only the characters
    of the query that matched. For the query `mgrz`, the typo `z` does not
    count, and the value `mxxxxmgr` has spread 0, at its last `mgr`.
- The viewer keeps each recent list as one setting. It keeps the filter list as
  one setting. When two windows change the same list, the last write is the one
  that stays.
- A window does not show the changes of another window before it starts again.
- The viewer keeps the case button of each quick field, the case button of the
  search, and the regex button. A button is as the user left it when the viewer
  starts again. The file is `logcat.toggles.toml`.
- The viewer does not keep the quick filter as entered, and it does not keep
  the level buttons. They are empty when the viewer starts.
- The viewer does not keep the search as entered. It also does not keep the
  results of the search.
- A recent list does not keep a value that is longer than 1,000 characters.
- If a filter in the file has a field of the wrong type, the filter gets the
  default for that field. The viewer does not use a filter with a kind that it
  does not know. It removes that filter at the next write.
- If the file of the filter list comes from a newer build, the viewer reads the
  filters that it can. It does not write the filter list. The changes of the
  user stay until the viewer closes.

## 3. Targets

This section gives the targets.

| Item | Target |
|---|---|
| Values in one recent list | 20 |
| Width of the drop-down | At least 240 px, at most 480 px, and never past the edge of the window |
| Time to update the drop-down after a key | Less than 1 ms |
| Time to read the settings when the viewer starts | Less than 5 ms, as for the store |

## 4. Not in this feature

This section lists work that this feature does not do. A later feature can add
it.

- Remove one value from a recent list.
- Keep the regex button and the case button with each search pattern.
- Keep the quick filter, the level buttons, or the search, as entered.
- Sets of filters with names, that the user can choose from.
- Export and import of the filter list.
