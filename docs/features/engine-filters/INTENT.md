# Engine filters: intent

A **filter** decides which lines the log shows, and which color a line has. This file says what the user gets from filters. The search is also a filter. It is on its own layer. See [engine-search](../engine-search/INTENT.md).

## 1. Kinds of filter

This section describes the three kinds of filter, and the order in which the engine evaluates them.

Each filter has a checkbox. The checkbox enables or disables the filter.

There are three kinds of filter:

| Kind | Effect |
|---|---|
| Positive | Keeps the lines that match. It can also give them a color. |
| Negative | Removes the lines that match. |
| Color | Colors the lines that match. It never changes which lines are shown. |

The engine evaluates the filters that are on in this order:

1. If a line matches any negative filter, the engine hides the line.
2. If there are positive filters, the engine tries them in order. It stops at the first match, and that match gives the line its color. If no positive filter matches the line, the engine hides the line.
3. The first color filter that matches replaces the line's color.
4. The quick filter narrows the result further. A line must pass steps 1 to 3, and must also match the quick filter.

## 2. Conditions

This section lists what a filter can test, and when a test matches a line.

A filter can test these fields:

- level
- PID
- TID
- tag
- message

All conditions of one filter must match. A condition on an empty field does not match.

| Condition | Matches when |
|---|---|
| Level | The level of the line is one of the chosen levels. If no level is chosen, any level matches. |
| PID, TID, tag, message | A regular expression (RE2 syntax) is found anywhere in the field. This means `12` also matches the PID 1277, and `^12$` matches only 12. |

- Each field can ignore case, or not. When a field ignores case, this also applies to accented letters and to letters that are not English.
- The engine does not support look-aheads, look-behinds, or back-references. No pattern can make the load hang.
- A line that does not parse has only a message. Only conditions on the message, or on the whole line, can match that line. See [engine-loading](../engine-loading/INTENT.md).

## 3. The filter list and the quick filter

This section describes the quick filter, how filters get names, and when a change applies.

The app has one **quick filter**. It is in the top bar, and it has these fields:

- level
- PID
- TID
- tag
- message

Each level has a button. The quick filter has no name. It shows in the filter panel while it is on. The user can clear it there.

The app highlights, in the log, the text that the quick filter matched. The app does not highlight text for other filters, for now.

A filter can have a name. If a filter has no name, the app shows a summary of its conditions.

One checkbox enables or disables all filters at once.

The app has no ready-made filters for the levels. Warning, error, and fatal lines have colors without a filter.

About 10 filters are on at the same time, and up to 20 are.

When changes apply:

- A change to the filter list that changes which lines the log shows applies when the user presses **Apply** or **Enter**.
- The quick filter applies when the user presses **Enter**. It also applies automatically once the user stops typing **(assumed)**. A level button applies when the user presses it. Neither the quick filter nor a level button applies changes that wait in the filter list.

Some changes only redraw the rows. The user does not need **Apply** for them, and no file is read for them. These changes are:

- a change to a color filter
- a change to the color of a filter
- a change to the order of the filters

What the engine rejects:

- The UI makes an ID for each filter. The engine rejects the whole set of filters if an ID is repeated, or if a pattern is not valid. The patterns of filters that are off are not checked.
- A filter that is on must have at least one condition. The engine rejects a set that has an empty filter. An empty filter would match every line.
- The error names the filter that is wrong.

## 4. Layers

This section describes the four layers, and how a change moves through them.

The time filter, the filter list, the quick filter, and the search are four **layers**. A line passes the layers one after another, in the order of the table below.

| Layer | Holds |
|---|---|
| 1 | The time filter: see the [time filter intent](../logcat-time-filter/INTENT.md) |
| 2 | The filter list: the positive and negative filters that are on |
| 3 | The quick filter |
| 4 | The search |

- A line passes a layer only if it also passes every layer before that layer. The rules in "Kinds of filter" above apply to layer 2.
- An empty layer passes every line.
- A change to a layer evaluates that layer, and the layers that come after it, again. The engine evaluates a layer only on the lines that passed the layer before it.
- So a change to the quick filter evaluates again only the lines that passed the filter list. A change to the filter list evaluates again only the lines that passed the time filter.
- A change of filters never reads the files from the start. It never stops a load or a stream. The engine evaluates again what is loaded, and evaluates what loads later with the new filters at once.

## 5. Panels

This section says which lines each panel shows.

| Panel | Shows the lines that pass |
|---|---|
| Log | layers 1, 2 and 3 |
| Search | all four layers |

- Every line in the search panel is also in the log panel. So a jump from a search result always lands on a row.
- A search evaluates only the lines in the log panel.
- One engine serves both panels.

## 6. Colors belong to the app

This section says which part colors the lines.

- The engine takes only positive and negative filters. It knows nothing about color filters. It rejects a color filter.
- Rows from the engine do not carry a list of the matching filters.
- The app colors the rows on the screen itself. It uses the matching rules of `core`, in the order given in "Kinds of filter" above.
- A change to a color filter only redraws the rows. It never reads the logs again.

## 7. Speed

This section says how fast filtering must be.

- The quick filter must be fast on a cached log. While typing, the user must be able to use the level buttons and the PID, TID, and tag boxes.
- A level that no line of a block has costs nothing for that block.
- Each filter keeps its meaning. A faster way to evaluate a filter must give the same lines as the plain way.
