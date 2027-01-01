# Time filter: intent

This file says what the user gets from the **time filter**: the Logcat page shows only the lines between two times.

The mockup is [logcat-time-filter](../../ui-mockup/logcat-time-filter/index.html).

## 1. Why

This section gives the reasons for the feature.

- A bug report often gives a time. The user must scroll to find that time in the log.
- Only a small part of a large log matters for one bug. Without a time filter, each filter and each search works on the whole log.

## 2. Terms

This section gives the words of this feature. The words fork and widget have the meanings of the [logcat fork intent](../logcat-fork/INTENT.md).

| Term | Meaning |
|---|---|
| time filter | The two limits, **From** and **To**, that a line must be between. |
| limit | A day and a time of day, such as `11-20 14:05:00.000`. |

## 3. What the user gets

This section describes what the user sees.

### 3.1 The time filter

- The time filter is a button in the first row of the top bar, before the PID field of the quick filter. The fields then have the order of the columns of the log. The time filter and the quick filter decide which lines the log shows. The search, in the second row, finds lines in that log.
- While the time filter is off, the button says **Time**. While it is on, the button shows a short form of the limits, and a **×** in the button clears both limits:
  - On one day, it shows the times, such as `14:05–14:10`. A whole day shows as the day, such as `11-20`.
  - Over several days, it shows the days, such as `11-20–11-22`.
  - With one limit, it shows `from 14:05` or `to 14:05`.
  - It shows seconds only when both limits are in the same minute.
  - The tooltip gives the full limits.
- The button looks like the fields beside it: dim while it is empty, and plain text while it has a value. It has the focus color only while its panel is open.
- A click on the button opens a small panel with **From** and **To**. Each limit has a day drop-down and a time field.
- The day drop-down lists the days that the log has, in the order of the log. While the log loads, new days appear in the list.
- The user can leave out a limit:
  - With only **From**, the log shows all the lines from that time on. Lines that a stream adds later show too.
  - With only **To**, the log shows all the lines up to that time.
- The time can be short. `14:05` in **From** means `14:05:00.000`. `14:05` in **To** means `14:05:59.999`.
- The user can paste a whole timestamp, such as `11-20 14:05:06.163`, into a time field that is empty or has only whitespace. **Copy as: Time** in the right-click menu gives one. The day goes to the drop-down and the time stays in the field. It applies with **Enter** or **Apply**. In a field with other text, the app changes nothing.
- What the user enters stays in the panel until it is applied, also when the panel closes. So the user can copy the time of one line, paste it, and go back to the log for the second line. Another log or stream drops it.
- While something is entered that is not applied, **Apply** stands out and a **Reset** button shows. **Reset** brings back the times that are applied now. At other times **Apply** is dim.
- A limit with a day and no time covers the whole day.
- The right-click menu of one line has **Show from this time** and **Show up to this time**. Each one sets a limit to the time of that line. The menu of the search results has them too. The menu of the widget does not, as it has no bookmarks either.
- With more than one line selected, the same menus have **Show in this range: 14:05:06.163 - 14:07:12.480** instead. It sets both limits, to the times of the first and the last selected line. The item also shows the days if they are not the same. If the first or the last line has no time, the item is there but disabled.
- The time filter applies when the user presses **Enter** or the **Apply** button, picks a day, or uses the right-click menu.
- The filter list, the quick filter and the search work on the lines that the time filter lets through.
- When the app opens another log or starts a new stream, the time filter goes off. A time belongs to one log.
- **New window** gives the new window the time filter, with the quick filter and the filter list.

The time filter needs room in the first row, so the level buttons become narrower:

- The level buttons are one strip with no gaps. Each level is still one click.
- The strip has six levels: Verbose, Debug, Info, Warning, Error and Fatal. It has no button for Silent, because logs have practically no lines of that level. Such a line still shows while no level is chosen.
- The widget has the same strip.

### 3.2 The widget

The widget of the Integrated page shows a chip for the time filter when it is on, as it does for the filter list. The widget has no fields for the time.

## 4. Rules

This section lists the rules.

- The app compares the day and the time as they are written in the log. It does not guess a year, and it does not sort lines.
- The limits are part of the range. A line with exactly the time of a limit passes.
- When a line or a limit has no year, the app compares only the month, the day and the time.
- A log without years can go over the end of a year. A range from `12-31` to `01-01` then shows the lines from `12-31` on and the lines up to `01-01`.
- A **From** that is later than **To** is an error. This is so when the day of **From** comes after the day of **To** in the list of days, or when the day is the same and the time is later. The app says so and does not apply it.
- A line that is not logcat has no time. The time filter hides it.
- The clock of a device can jump, for example at boot. The time filter shows each line whose written time is between the limits, wherever it is in the log.

This changes one rule of [engine loading](../engine-loading/INTENT.md), section 4: the engine can now filter by date as text. The rules about the year and the order stay.

## 5. Where it works

This section lists each target.

| Target | Time filter |
|---|---|
| Desktop: the standalone app, and the Logcat page of the integrated app | Yes |
| Web, with the engine in the page or a remote engine | Yes. A remote engine from before this feature refuses it, and the app says so. |
| The widget of the Integrated page | It shows a chip. |
| VSCode | No |

## 6. Targets

This section lists the numbers that the feature must meet. Use a release build to measure them.

| What | Target |
|---|---|
| The days of a log that is loaded | They show in the next frame. Nothing is read again. |
| First rows after a change of the time filter, on a cached 10 GB log | Less than 300 ms |
| A time filter of 5 minutes on a cached 10 GB log | It does not read the blocks that are outside the limits. |
| The memory of a log with no time filter | The same as before this feature |

## 7. Not in this feature

This section lists what this feature does not do.

- The same hours on several days in one time filter.
- A part of a log as a log of its own, in a tab or in a file.
- A time filter in a filter set or in a configuration file. A time belongs to one log.
- The time filter in VSCode.
