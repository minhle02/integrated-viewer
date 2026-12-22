# Engine search: intent

A search finds the lines that hold a pattern. It shows them in a separate results panel. This file says what the user gets. [DESIGN.md](DESIGN.md) tells how the engine does it.

The search field and its buttons are part of the top bar. [The app UI intent](../app-ui/INTENT.md) tells where they are.

## 1. What the user does

This section lists the actions that the user takes, and what each action does.

- The user types a pattern in the search field and presses **Enter**. The search starts.
- **Ctrl+F** (⌘F on macOS) moves the keyboard focus to the search field and selects its text.
- The **Re** button sets how the engine reads the pattern:
  - Off (the default): the engine finds the **words** of the pattern, in order. Section 2.2 tells how.
  - On: the pattern is a regular expression, in RE2 syntax. Section 2.3 tells how.
- The case button sets whether the search ignores letter case.
- The two buttons do not start a search. Only Enter starts a search.
- The results panel lists the lines found. When the user clicks a result, the log goes to that line and selects it.
- The UI highlights the matching text in the log and in the results panel. For words, the highlight covers the words and the text between them.

## 2. What a search looks at

This section says which text a search matches, and how the engine reads the pattern.

### 2.1 The search line

- A search matches the **search line** of each row. It does not match the line as the file has it.
- The search line has these fields: time, PID, TID, level, tag and message. One space separates each field. A `:` follows the tag. The search line has no padding:

  ```text
  11-29 00:00:00.001 16320 16329 I WindowManager: Start activity
  ```

- The `:` is also there when the tag is empty: `11-29 00:00:00.001 16320 16329 I : Start activity`.
- The date has the form that the file has: `MM-DD`, or `YYYY-MM-DD`.
- An empty field is not in the search line.
- The line number is not part of the search line.
- A line that is not logcat has only its text. It has no `:` that the engine adds.
- The search line is not the copy of section 4. The copy has padding. The search line has none.
- The text pipeline and the cache pipeline make the search line the same way, from the fields of the line. So a search gives the same lines from the two pipelines.

### 2.2 Words: Re off

- The engine divides the pattern into **words**. A space, a tab, or a separator ends a word.
- The separators are the ASCII punctuation marks below. They are the default word separators of VSCode:

  ```text
  ` ~ ! @ # $ % ^ & * ( ) - = + [ { ] } \ | ; : ' " , . < > / ?
  ```

- `_` is not a separator. Letters, digits, `_`, and the characters that are not ASCII are parts of words.
- A row is found when its search line has the words of the pattern **in the same order, next to each other**.
- Between two words, the search line has one or more spaces or separators. These do not have to be the same as in the pattern.
- The first word can be the end of a word of the search line. The last word can be the start of a word of the search line. Each other word must be a full word of the search line.
- The engine ignores the spaces and the separators at the start and at the end of the pattern.
- A pattern of one word finds that word at any position, also in a longer word.
- A pattern that has no words, such as `->`, is found as it is. Each character matches only itself.

The table shows which patterns find the row `11-29 00:00:00.001 16320 16329 I WindowManager: Start activity`.

| Pattern | Found | Why |
|---|---|---|
| `WindowManager Start` | yes | the two words, in order |
| `WindowManager: Start` | yes | the same words |
| `11-29 00:00:00.001 16320 16329 I WindowManager: Start activity` | yes | a copied line: its padding and its `:` are not words |
| `Manager: Sta` | yes | the end of a word, then the start of a word |
| `Start WindowManager` | no | the order is not the same |
| `Window Start` | no | `Window` is not the end of `WindowManager` |
| `I Manager Start` | no | `Manager` is in the middle, so it must be a full word |

### 2.3 Regular expressions: Re on

- The engine matches the regular expression on the search line, as RE2 reads it. The match is exact: the engine does not read words, and a separator matches only itself.
- A list of words with `|` between them, such as `timeout|connect`, is as fast as one word (section 5).
- `Zygote Class|timeout` finds `Zygote Class` with one space, and not `Zygote: Class`.
- `WindowManager: S.art` finds the row of 2.2. `WindowManager S.art` does not, because the search line has a `:` after the tag.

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
- A pattern of two or more words (2.2) can take as long as RE2 on each line. A faster path for it is good to have.
- A faster path must give the same lines as RE2 gives. If the engine cannot prove that a faster path is correct for a pattern, the engine uses RE2.
- The search uses the same evaluator as the message box of the quick filter. So the two get the same speed for the same pattern.
- The message box of the quick filter does not use words. It reads its text as a regular expression.
