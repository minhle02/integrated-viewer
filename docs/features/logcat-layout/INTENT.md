# Logcat layout: intent

This file says what the user gets when the Logcat page has its new layout.

Now the area under the log always holds two panels side by side: the search results and the selected line. While there is no search, the search results panel only says **No search yet**, and it takes room from the log.

After this feature, the selected line is at the bottom of the side panel, and the search results show only while there is a search. While there is no search, the log takes all the height. The layout has no settings.

The [logcat layout mockup](../../ui-mockup/logcat-layout/index.html) shows each case. The [menu bar](../menu-bar/INTENT.md) feature comes after this one, and keeps this layout.

These words have one meaning in the documents of this feature. The words standalone app, integrated app and logcat view have the meanings that the [logcat in one view intent](../logcat-one-view/INTENT.md) gives.

| Term | Meaning |
|---|---|
| side panel | The panel at the left of the log, with the tabs **File Explorer** and **Filter & Bookmark**. |
| search results | The panel that lists the lines that the search finds, under a header that says how the search goes. |
| selected line | The panel that shows all the fields of the line that the user clicked. |
| search | What starts when the user presses Enter in the search field, until the user ends it. |

## 1. What the user gets

This section lists what the user can do.

### 1.1 The selected line in the side panel

- The selected line is at the bottom of the side panel, under the content of both tabs. It stays when the user changes the tab.
- A splitter is above it. The user drags the splitter to give the selected line more or less height. The tab above it keeps a smallest height, and so does the selected line.
- The fields of the line go in one column when the side panel is too narrow for two, as the selected line does now when it is narrow.
- The selected line works as now: the user can select and copy each field, and the header says the number of the line.
- With no line clicked, it says **Click a line to see all of it**, as now.

### 1.2 The search results on demand

- While there is no search, there are no search results. The log takes all the height, down to the status line.
- The search results open under the log when a search starts: the user presses Enter in the search field. ⌘F (Ctrl+F) goes to the search field, as now.
- The search results take all the width under the log. A splitter is above them, as now.
- The × of their header (**Clear the search**) ends the search, as now. The search results then close, and the log takes all the height again. The text stays in the search field, so Enter searches again.
- When the engine refuses a search, such as a regular expression that is not valid, the search results open to say why, as now. They close when the user changes the text or **Re**.
- The highlight of the hits in the log goes with the search, as now.

### 1.3 Where it applies

- The Logcat page of the integrated app and the standalone app have the same layout.
- The logcat widget of the Integrated page does not change.
- The device bar does not change.

## 2. Where it works

This section lists each target.

| Target | Layout |
|---|---|
| Integrated app, desktop and web: the Logcat page | The new layout. |
| Standalone app, desktop and web, also with a remote engine | The new layout. |
| Integrated app: the logcat widget | No change. |

The VSCode extension does not change. It has its own TypeScript UI.

## 3. Targets

This section lists the numbers that the feature must meet. Use a release build to measure them.

| What | Target |
|---|---|
| The first frame of each app | Not later than before this feature. |
| Enter in the search field | The search results show in the next frame. |
| The × of the search results | The log takes all the height in the next frame. |

## 4. Not in this feature

This section lists what this feature does not do. Each item can come later.

- A setting that brings back the old layout.
- Sizes of the panels that the app keeps between runs.
- A change to the logcat widget.
