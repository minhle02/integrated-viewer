# Logcat painter: intent

A **painter** is a function of a plugin that colors parts of the log. The plugin decides which characters get a color. The app draws them.

The mockup is [logcat-painter](../../ui-mockup/logcat-painter/index.html).

## 1. Why

This section gives the reason for the feature.

- A filter colors a whole line. Often only a few characters matter, such as a duration, a state name or an error code.
- The rule that finds those characters is often special to one team or one product. It belongs in a plugin, not in the app.
- A search with several groups, such as `took (\d+)ms in (\w+)`, shows each match in one color. A plugin can give each group its own color.

## 2. Terms

This section gives the words that this feature uses.

| Term | Meaning |
|---|---|
| painter | The function that a plugin registers to color the rows of the log. |
| query painter | The function that a plugin registers to color the text of the active search. |
| paint | One answer of a painter: a range of text, a user color and a style. |
| range | Characters that follow each other in one row. |
| search line | The text of a row as the search reads it: time, PID, TID, level, tag with `:`, and message, joined by one space. |
| active search | The search that the engine took and that the results belong to. Text that the user types and has not sent is not part of it. |
| group | A part of the active search that can get its own color. Section 3.4 says what the groups are. |
| branches | The parts of a regular expression that a `\|` out of all parentheses and brackets cuts, such as `App.*` and `Data` in `App.*\|Data`. |

## 3. What the user gets

This section describes what the user sees.

### 3.1 Painted rows

- A painter colors rows of the **log** and of the **search results**. It also colors the rows of the small logcat view of the integrated view.
- A paint has one of the 40 [user colors](../user-colors/INTENT.md).
- A paint has one of the two styles of a filter: **Color** (the text takes the color) or **Highlight** (the color goes behind the text, which is black or white).
- A paint can cover a range, a whole field or a whole row.

### 3.2 Which color wins

- A paint wins over every color of the app: the level color, the filter color, and the highlight of search and quick filter matches.
- Where two paints cover the same character, the later one wins. Plugins paint in the order of their list on the Settings page.
- The winner replaces the text color and the background. A **Color** paint on a highlighted row has the background of the log behind it.
- A character with no paint looks as it does without the plugin.

### 3.3 The query copy

- When a query painter colors the active search, the header of **Search results** shows a copy of the query with those colors.
- The copy shows the active search. It does not change while the user types in the search box.
- A long query is cut with `…`. The tooltip shows all of it.
- With no query painter, or with no paint, the header is as it is now.
- The search box does not change.

### 3.4 The groups

The first rule that applies gives the groups.

| The active search | Groups | Example |
|---|---|---|
| **Re** off | One: the whole search | `App\|Data` is one group |
| **Re** on, with a capture group | The capture groups | `(App)Data\|Info` has one group, `(App)` |
| **Re** on, branches | One for each branch | `App.*\|took \d+` has two groups |
| **Re** on, any other expression | None | `took \d+` and `(?:App\|Data)` have none |

- Branches are a help for a user who does not write the parentheses.
- A capture group anywhere turns this help off.
- A flag at the start, such as `(?i)`, applies to all branches, as in the search. A flag that is set later, out of all parentheses, gives no groups.
- An empty branch, as in `App\|`, gives no groups.
- Where two branches can match at the same place, the first one wins, as in the search. In `App|Application`, the second branch never matches.

### 3.5 Control

- A painter is part of a plugin. The user turns the plugin off on the Settings page, and its colors go.
- A plugin can give an option to turn only the painting off.
- A painter that fails turns its plugin off, as each plugin error does. The colors of the other plugins stay.

## 4. What the author of a plugin gets

This section describes what a painter can read and do.

- One row: time, PID, TID, level, tag, message and the search line.
- The panel that shows the row: the log or the search results.
- The active search: the text, the **Re** setting and the case setting.
- The quick filter that is applied.
- The filters that are on.
- For each query and each filter field, a way to find its matches in a text. It uses the matcher of the app, so the plugin and the app agree.
- For the active search, the groups: where each is in the query, and where each is in a match.
- A call that asks the app to paint the rows again, for a plugin whose rules changed.

A painter reads. It does not change the search, the filters or the rows.

## 5. Targets

This section lists where the feature works.

| Target | Painters |
|---|---|
| Integrated app, desktop | Yes |
| Integrated app, web | Yes |
| Logcat app, web (`logcat-web/index.html`) | No. It runs no plugins |
| VSCode | No. It runs no plugins |

## 6. Out of scope

This section lists what the feature does not do. Each item can come later.

- Paints in the **Selected line** panel and in the bookmark list.
- Colors on the scrollbar.
- A painter that colors a row because of other rows. A painter sees one row at a time.
- Paints that find rows. A painter does not filter, and the rows that it colors are only the rows that the table shows.
- A change of the colors inside the search box.
- The active search and the filters for other parts of a plugin, such as a page or a task.
