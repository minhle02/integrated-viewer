# Engine loading: intent

This file says how the engine opens log files and reads their lines. The **engine** is the part that reads, filters and searches the logs. For what the engine gives its caller in general, see [engine](../engine/INTENT.md).

## 1. Log input

This section lists what log files the engine must accept.

| Item | Requirement |
|---|---|
| Volume | 20 GB or more, in files of about 100 MB |
| Format | `threadtime`, with or without a year |
| Timestamp format | The same in every line of one file **(assumed)**. The files of one group can differ. Some have a year. Some do not. |
| File order | The user decides the order. The app first sorts the files by name. The user can change the order. The engine takes the given order as time order. |
| Line boundaries | A line is never split across two files. |
| Line length | Very long lines are assumed not to occur. Nothing limits their length. A file without line breaks would be held in memory whole. |
| Live input | A file that is still being written. An example is the file of a device stream. See [adb-streaming](../adb-streaming/INTENT.md). |

## 2. Opening and loading

This section says how the engine loads files and shows rows during the load.

- The user selects the files. The latest filters apply while the files load.
- Rows appear as each part of the input is ready. Nothing waits for the whole load.
- A new filter does not stop the load or the stream. This holds during the load and after it.
- The engine checks again, with the new filter, what it already loaded.
- The engine checks what loads later with the new filter at once.
- If a file cannot be opened or read, the engine shows an error that names the file. The load continues with the next file. The rows loaded before the error stay.

## 3. Lines that do not parse

This section says how the engine shows a line that is not logcat.

- The engine keeps a line that is not logcat, such as `--------- beginning of crash`. It shows the line where it is, greyed out.
- The whole text of the line is its message. Its level is unknown. Its other fields are empty.
- The line counts for line numbers, like any other line.
- Only conditions on the message, conditions on the whole line, and search can match it.
- A condition on PID, TID, level or tag never matches it. So a level button hides it. The user chooses with the filters.
- Copy gives the line exactly as written.

## 4. Order and dates

This section sets the rules for line order and dates.

- The year is often missing, so the engine never sorts lines by time. The order is file order, then line order.
- The engine guesses no year. No part of the engine shows, sorts, filters or jumps by date. The cache stores dates as written. See [engine-cache](../engine-cache/INTENT.md).
- A feature that needs real dates will work out a year from the date of each block. Merging files by time is one example of such a feature. The rule below is the starting point. The rule does not need to be exact, but it must be stable:
  1. The anchor is the last-modified time of the file, not the date of today.
  2. The last line of the file takes the year of the anchor. Then:
     - The line keeps that year if its date is at most 2 days after the anchor date. The reason is that the logs come from Korea and the users read them in Vietnam.
     - If the date is later than that, the line takes the year before.
  3. The engine goes backward from the end of the file to the start. The year goes down by one only where the date goes from January back to December.
  4. Any other backward jump is a clock change, not a new year. An example is a device that logs `01-01` at boot, before its clock is set.
  5. A file whose timestamps have a year uses them as written.

## 5. Targets

This section lists the speed and memory targets.

| Item | Target |
|---|---|
| First rows visible after opening | less than 1 s |
| 10 GB loaded and filtered, from a local SSD | 15 s at most |
| Scrolled rows on screen | in one or two frames |
| Memory | less than 500 MB |
