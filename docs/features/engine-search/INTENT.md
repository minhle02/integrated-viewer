# Engine search: intent

A search finds the lines that hold a pattern. It shows them in a separate results panel. This file says what the user gets. [DESIGN.md](DESIGN.md) tells how the engine does it.

The search field and its buttons are part of the top bar. [The app UI intent](../app-ui/INTENT.md) tells where they are.

## 1. What the user does

This section lists the actions that the user takes, and what each action does.

- The user types a pattern in the search field and presses **Enter**. The search starts.
- **Ctrl+F** (⌘F on macOS) moves the keyboard focus to the search field and selects its text.
- The **Re** button sets how the engine reads the pattern:
  - Off (the default): the engine finds the pattern as it is. Each punctuation mark matches only itself.
  - On: the pattern is a regular expression, in RE2 syntax.
- The case button sets whether the search ignores letter case.
- The two buttons do not start a search. Only Enter starts a search.
- The results panel lists the lines found. When the user clicks a result, the log goes to that line and selects it.
- The UI highlights the matching text in the log and in the results panel.

## 2. What a search looks at

This section says which text a search matches.

- A search matches the **row** as the user sees it. It does not match the line as the file has it.
- A row has these fields: time, PID, TID, level, tag and message. One space separates each field. The row has no `:` after the tag, and no padding:

  ```text
  11-29 00:00:00.001 16320 16329 I WindowManager Start activity
  ```

- The date has the form that the file has: `MM-DD`, or `YYYY-MM-DD`.
- An empty field is not in the row.
- The line number is not part of the row.
- A line that is not logcat has only its text.
- So `WindowManager Start` finds the line above. `WindowManager: Start` does not.
- The text pipeline and the cache pipeline make the row the same way, from the fields of the line. So a search gives the same lines from the two pipelines.

## 3. Which lines a search covers

This section says which lines a search checks, and when the set of lines changes.

- A search looks only at the lines that the log shows. These are the lines that pass the filter list and the quick filter.
- A search is a **snapshot**. It covers the lines that the log shows when the user presses Enter. This is also true while the engine loads or streams.
- A line that loads after that is not part of the search.
- To include the new lines, the user presses Enter again. This starts a new search.
- The results panel shows how much of the log the search checked. It also shows how many lines the search found.
- A new search stops the previous search.
- A change of filters does not stop the current search. The engine runs the same search again, on the same lines, with the new filters. Then it builds the results again.
- An empty pattern, or a pattern that does not compile, is not a search. The engine reports the error. The previous search stays.

## 4. Copy

This section says what a copy of a row contains.

- A copy of a row gives a **logcat line**. The line uses the `threadtime` layout of logcat:

  ```text
  11-29 00:00:00.001 16320 16329 I WindowManager: Start activity
  ```

  The PID and TID are right-aligned to 5 characters. The tag is padded to 8 characters. Then `: ` follows the tag. A longer field is not cut.
- A line that is not logcat gives its text.
- The copy is a correct logcat line. It is not always the same bytes as the file. On the two emulator dumps that we measured, all lines came back byte for byte.
- The cache keeps the byte position of each line in its file. So the engine can read the original line again while the file is there.

## 5. Speed

This section says what the engine must do to be fast.

- Nearly all that users type is one word, or a short list of words. A list puts `|` between the words. The engine must find these quickly, also on a log of many gigabytes.
- A faster path must give the same lines as RE2 gives. If the engine cannot prove that a faster path is correct for a pattern, the engine uses RE2.
- The search uses the same code as the message box of the quick filter. So the two get the same speed and give the same lines.
