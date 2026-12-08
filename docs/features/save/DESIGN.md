# Saving logs: design

**Status: built 2026-12-09, desktop only, awaiting your check by hand.**

## 1. What the user gets

- **Top bar, Open files group, second row: Save.** Enabled only while a stream is running. It asks where, with the system's save dialog, and writes the stream's capture so far to the file chosen. The dialog starts with the capture's own name, such as `logcat-1796752557077246000.log`.
- **Explorer header: Save next to Open, Delete at the right edge.** Save is enabled when the ticked files are all **past streaming data**, the captures of the app, as for Delete; with any other file ticked it is off. It asks where, and writes the content of all the ticked files into **one** file, one after the other, in the order of their file names (names as written, then paths, as the open dialog sorts them).
- **The status bar says how it went:** "Saving…", "Saved 12 MB to name.log", or why not, in red. The message goes when files are opened or a stream is started.
- **In the browser** the buttons are there and disabled, with the tooltip "Saving is not available in the browser".

## 2. Choices made

| Choice | Why, and the other way |
|---|---|
| The **whole capture**, as the device wrote it, not the rows the filters leave. | It is "the log". Saving the shown rows is a different button, later. |
| Enabled only **while streaming** (the stream is active), as asked. After **Stop** it is off, though the capture is still shown. | Easy to widen to "a stream is shown". |
| One **save dialog** to name the file: a new name, or an existing file, which the system asks about replacing. | The system's chooser does the asking. |
| The file is written beside the chosen one as `name.part` and renamed at the end, so a failure leaves the old file as it was. | |
| A file that is also one of the sources is **refused**. | Writing over what is being read would lose the log. |
| A capture still growing is copied up to the end it has when read. | The device goes on writing. |

## 3. Where it goes

```mermaid
flowchart LR
    TopBar -->|SavePressed| Save[app: save feature]
    Explorer -->|ExplorerSaveWanted| Save
    Save -->|ChooseSaveFile| Host
    Save -->|SaveFiles| Host
    Host -->|desktop: save dialog, copy on the pool| Disk
```

| Layer | Change |
|---|---|
| `iv_platform` | `FileConcat::write(sources, dest)`: copies in 1 MB pieces to `dest.part`, renames, refuses a source as the destination. |
| `ui::Window` | `saveFile(suggestedName, done)`, with `SDL_ShowSaveFileDialog`. |
| `Host` | `canSave()`, `chooseSaveFile(name, done)`, `saveFiles(sources, dest, done)`. The defaults refuse, so the web host stays as it is. |
| app: `save/` | `SaveState` (idle, choosing, writing, saved, failed), `SaveMsg`, `SaveUpdate`. One save at a time. |
| app: explorer | `SaveTickedPressed`, which sends the ticked files in the order above. |
| Views | The Save button in the top bar; Save and the moved Delete in the Explorer header; the note in the status bar. |

## 4. Not in this change

- Saving the filtered rows, or the search results.
- Saving in the browser (a download of the capture, which lives in the private file system).
