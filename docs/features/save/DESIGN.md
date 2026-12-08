# Saving logs: design

**Status: built 2026-12-09, on desktop and in the browser (section 5), awaiting your check by hand; the browser part has not been seen in a browser.**

## 1. What the user gets

- **Top bar, Open files group, second row: Save.** Enabled only while a stream is running. It asks where, with the system's save dialog, and writes the stream's capture so far to the file chosen. The dialog starts with the capture's own name, such as `logcat-1796752557077246000.log`.
- **Explorer header: Save next to Open, Delete at the right edge.** Save is enabled when the ticked files are all **past streaming data**, the captures of the app, as for Delete; with any other file ticked it is off. It asks where, and writes the content of all the ticked files into **one** file, one after the other, in the order of their file names (names as written, then paths, as the open dialog sorts them).
- **The status bar says how it went:** "Saving…", "Saved 12 MB to name.log", or why not, in red. The message goes when files are opened or a stream is started.
- **In the browser** the same buttons download the log (section 5).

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
- Saving in the browser has no dialog: section 5.

## 5. Saving in the browser (built, not yet seen in a browser)

**Goal.** The same two buttons work in the web viewer whose engine runs in the page: the stream's capture from the top bar, and the ticked past-streaming-data captures from the Explorer. In every browser the result is the same: **a download**, to the browser's download folder. There is no save dialog in a browser, even in Chrome and Edge where one exists, so that all browsers behave alike. Where a page has no capture store (it talks to a host's engine, or has no devices), Save stays off, as the Explorer's root does. Desktop keeps its dialog (section 1).

### 5.1 What the user sees

- Press Save: the file appears in the downloads of the browser, named like the capture (`logcat-….log`), or `combined.log` for several. The browser may add `(1)` to a name it has already.
- The status bar says "Saved 12 MB as logcat-….log" when the file has been handed to the browser. The browser's own download list shows the rest.
- A page that is not on HTTPS or localhost, or a browser that blocks downloads, shows the reason in red.

### 5.2 The host's two calls stay as they are

`chooseSaveFile(name)` answers at once, without asking anyone, with the path `/download/<name>`; `saveFiles(sources, path)` is then given it. So the app layer does not change at all: not the messages, not the status bar, and the Explorer and top bar buttons are the ones of desktop.

### 5.3 Copying: never the whole log in memory

A capture that is being written is held by the store's own thread, and can only be read there: that is how `ivWebOpfsRead` reads it. The main thread, which starts the download, cannot read it. So the work is in two parts:

1. **Snapshot, on the pool.** The files are read in pieces, through the store, and appended in order to **one new file in a second folder, `temp-save`**, made with a second `OpfsTempFileStore("temp-save", "save")`. It is the browser's `FileConcat`, over the same ports, and takes no more memory than a piece.
2. **Download, on the main thread.** The snapshot is a closed file, which the main thread can read as a `File`: a Blob URL of it, an `<a download="name">` clicked, and the URL let go later.

### 5.4 Parts

| Part | What |
|---|---|
| `ConcatToTemp` (`iv_platform`) | The snapshot: sources in order, a `ports::FileSystem` and a `ports::TempFileStore` to make the file in. Not web code, so it is tested on the disk store as well. |
| `BrowserDownload` (`iv_platform`, web) | Main thread only. `start(folder, name, downloadName, done)`, and `BrowserDownload.js` with the Blob URL and the link. |
| `WebHost` | `canSave()` is true where there is a capture store; `chooseSaveFile` answers `/download/<name>`; `saveFiles` (pool: snapshot; main thread: download). |
| `WebApp` | The second store, `temp-save`, and `SaveAvailable`. The start prunes `temp-save` of files older than a day. |

### 5.5 Risks, only to be seen in a browser

- **When the snapshot may go.** The end of a download is not known to the page, and a Blob URL of a file in the private file system may stop working if the file is removed too early. So the snapshot is **left for the next start's prune**, which removes files of a day or more. If browsers are found to keep the data, it can be removed at once.
- **Twice the disk, for a while.** The snapshot is a copy. A very large capture needs room for it in the origin's quota. An error of the quota is shown in the status bar like any other.
- **A download that starts late.** The copy takes time, so the click that started the save is gone when the download starts. Chrome, Edge and Firefox allow that; **Safari may refuse a download that does not follow a click closely**. If it does, the copy can be made first, and the download offered as a second step: a "Download" note in the status bar to click. To be seen in Safari.
- **Several downloads.** A browser may ask once whether the site may download several files.
- **Names.** The browser may change the name, and the status bar says the one the page asked for.

### 5.6 Steps

1. `ConcatToTemp`, with tests on the disk store, and on the fake private file system under node.
2. `BrowserDownload` and its JavaScript; `WebHost`, `WebApp`.
3. Your check in Chrome, Firefox and Safari, and checklist rows.
