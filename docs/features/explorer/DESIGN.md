# File explorer and tabbed side panel: design

**Status: questions answered 2026-12-08. Steps 1-5 built on desktop (2026-12-08), awaiting your check by hand. past-streaming-data on the web: built, not yet seen in a browser (section 7). Not built: the host-engine root. Deleting past streaming data (section 8) is built, awaiting your check.**

## 1. What the user asked for

- The left panel gets two tabs, **File Explorer** and **Filter & Bookmark**, with the titles on a top row. Clicking a title switches.
- The File Explorer browses files and folders as a tree, lets the user tick several, and opens them.
- On desktop the user can open any folder. On the web that is disabled.

## 2. Layout

```
┌───────────────────────────────────────┐
│ File Explorer │ Filter & Bookmark     │  <- tab row (new TabBar component)
├───────────────────────────────────────┤
│ tab content                           │
└───────────────────────────────────────┘
```

- **Filter & Bookmark** tab: what the panel is today, without the files: the filters on top, taking the height left, and the bookmarks under them.
- **File Explorer** tab: two stacks.
  1. The tree (section 3), taking the height left.
  2. Under it, what is open: today's open-files list, or the stream controls while a stream is shown. It keeps its fixed height.
- Which tab is shown is view memory (`AppViewMemory::sideTab`), not app state. It is not saved between runs.
- Starting a stream or opening files does not switch tabs.

## 3. Explorer tab

```
 [folder-open] Open folder…      [x] Open (3)
 ▾ /Users/me/logs
    ▸ 2026-12
    ▾ 2026-11
       ☑ main-0001.log   12 MB
       ☑ main-0002.log   10 MB
       ☐ notes.txt
```

- A tree of folders and files under one or more **roots**. Folders expand and collapse by arrow or double-click.
- Ticking a file selects it. Ticking a folder selects its files, and only those that are loaded. Ctrl/Shift click select ranges.
- **Open (n)** sends the ticked files as the existing `FilesChosen`. The "put in order" dialog, name sorting, loading and caches then work unchanged. Double-clicking a single file opens it the same way.
- **Open folder…** is desktop only. It asks the OS for a folder and adds it as a root. On the web the button is disabled, with the tooltip "Not available in the browser".
- **Deleting caches.** A folder named `.iv_cache` has a delete button in its row, and in its context menu. Deleting asks first, in a dialog that names the folder and says that caches are rebuilt when a file is opened again. It sends `CacheFolderDeleteWanted{path}` to the host, which removes the folder off the UI thread, and the tree lists the parent again. Only a folder with exactly that name gets it. A cache that a window still holds locked (see DESIGN.md, caches) is reported as "in use", and stays.
- Files in the tree show their size. Marking the files that are open already is not built. Files that are open already are marked.

### Roots

| Root | Desktop | Web, own files | Web, host engine |
|---|---|---|---|
| A folder the user opened | yes | no | no |
| past-streaming-data (the `temp-live-run` folder on the host) | yes | yes (OPFS) | no |
| The host's served names (the ticket's folder) | no | no | yes, by `ivRemote.list()`: [remote-files](../remote-files/DESIGN.md) |

**past-streaming-data** is the folder of earlier stream captures on the host, not the Android device. Browsing the device over ADB is not part of this.

## 4. Components and code

New, by the layers in [app-layer](../app-layer/DESIGN.md):

| Where | What |
|---|---|
| `modules/ui-kit` | `TabBar`: titles in a row, the chosen one marked, returns the title clicked. `TreeRow`: indent, expand arrow, checkbox, icon, label, note. It does not know about files. |
| `modules/logcat/app/explorer/` | `ExplorerState`, `ExplorerMsg`, `ExplorerUpdate`, `ExplorerOut` |
| `modules/logcat/ui` | `ExplorerPanel`; `AppView::sidePanel` draws the tab row and the chosen tab |
| `Host` | `chooseFolder(FolderDone)`, `deleteFolder(path, Done)`, `listFolder(path, ListDone)`, and `canOpenFolders()` |
| `Window` | `chooseFolder`, with `SDL_ShowOpenFolderDialog`, the way `chooseFiles` uses the file dialog |

State:

```cpp
struct ExplorerState {
  std::vector<Root> roots;              // each with a tree of nodes
  std::set<std::filesystem::path> ticked;
  std::set<std::filesystem::path> expanded;
  bool canOpenFolders = false;          // set once by the host
};
```

Messages: `FolderPressed`, `FolderChosen`, `FolderListed` (the entries of one folder, or an error), `NodeToggled`, `NodeTicked`, `OpenPressed`, `RootRemoved`, `Refreshed`, `CacheDeletePressed`, `CacheDeleteConfirmed`, `CacheDeleteCancelled`, `CacheDeleted`.

Outs: `FolderChoiceWanted`, `FolderListWanted{path}`, and `FilesChosen` to the files feature, routed by the parent as every feature output is.

- **Listing is asynchronous.** `listFolder` runs on a worker and answers on the UI thread, like `chooseFiles`. A folder is listed only when it is expanded. The Windows disk-latency notes make a listing on the UI thread unsafe.
- Entries are sorted folders first, then by name as written, as `FilesUpdate` does.
- A very large folder shows its first 2,000 entries and a "n more" row. This number needs your say .
- The web host sets `canOpenFolders = false`, and never sends the folder messages.
- All update functions are pure, so they get tests like the other features. The build for Windows is not checked on this Mac (see the xwin note).

## 5. Steps

1. `TabBar`, `TreeRow`, shown in the UI gallery for your look check (Graphite).
2. Tabbed side panel with the Filter tab only, so nothing is lost.
3. `explorer/` state and update, with tests.
4. `Host` additions, desktop host, and `ExplorerPanel`.
5. The past-streaming-data root. Built on desktop. Not on the web: the page's engine opens files by the names the browser gave, so it cannot open a path in OPFS, and listing OPFS needs the store's own thread. It needs its own design, and a check in a browser.
6. Host-engine root, if wanted.

## 6. Decided

- Two tabs, **File Explorer** and **Filter & Bookmark**. The open files are the lower stack of the File Explorer (2026-12-08).
- The limit is 2,000 entries per folder.
- Open folders are not remembered between runs for now. Later work.

## 7. past-streaming-data on the web (steps 1-4 built 2026-12-08, awaiting a check in a browser)

**Goal.** In the web viewer that runs its engine in the page, the tree has the same first root as on desktop. It lists the captures of earlier streams, which are kept in the browser's private file system (OPFS), and the user can tick some and open them.

**Where it applies.** Only where the page has a capture store: the engine runs in the page, and the page can reach ADB (`m_captures` in WebApp). With a host's engine (`window.ivRemote`) the captures are on the host, and that is the host-engine root, not this. Without a store the root is not offered, as on a desktop that cannot stream.

### 7.1 The problem

The engine opens a file through one `FileSystem`. In the page that is `BrowserFileSystem`, which knows only the paths it made up for picked files (`/picked/<id>/<name>`). A capture is read through `OpfsTempFileStore`, which the engine uses only for the stream it is showing. So a path of a capture given to `OpenFiles` is not known to the file system, and fails. And nothing can list the captures: the store lists them only inside its cleanup, on its own thread.

### 7.2 The idea: route by folder, and change no engine code

A capture path is `temp-live-run/<name>`. A new `RoutedFileSystem` is the `FileSystem` the engine gets in the page. It sends paths under `temp-live-run` to the capture store, which is already a `FileSystem` (`open` reads by file name, `identity` is the name), and every other path to `BrowserFileSystem`.

```mermaid
classDiagram
    class FileSystem {
        <<interface>>
        +open(path) expected~ByteSource~
        +identity(path) expected~string~
    }
    class RoutedFileSystem {
        +RoutedFileSystem(fallback)
        +route(folder, FileSystem) void
    }
    class BrowserFileSystem
    class TempFileStore {
        <<interface>>
        +list() expected~vector~StoredFile~~
    }
    FileSystem <|-- RoutedFileSystem
    FileSystem <|-- BrowserFileSystem
    FileSystem <|-- TempFileStore
    RoutedFileSystem --> BrowserFileSystem : other paths
    RoutedFileSystem --> TempFileStore : temp-live-run/...
    TempFileStore <|.. OpfsTempFileStore
    TempFileStore <|.. DiskTempFileStore
```

- `RoutedFileSystem` has no browser code, so it lives in `iv_platform` for all builds and is tested natively. A path is routed if its first component is the folder given. Anything else, and `identity`, follow the same rule.
- The engine, the caches and the app layer do not change. A capture opened this way is a file like any other: its cache is kept by its name, `.iv_cache/<name>/<identity>/`, in the browser's cache store.

### 7.3 Listing

- `ports::TempFileStore` gets `list()`: the store's own files, as name, size and time of writing. `OpfsTempFileStore` does it with the call it already has, `ivWebOpfsList`, which also reports the size (the `File` is already got there for its time). `DiskTempFileStore` does it from its folder, so the two are alike.
- A call of the store sleeps until the browser answers, so **it is never made on the main thread**. `WebHost::listFolder` runs it as a task on the pool, and the answer returns to the main thread through `Window::poster()`, as on desktop. The small task class that `DesktopHost` has moves to `apps/common`, so that both hosts use it.
- `WebHost::listFolder` answers only for `temp-live-run`, and an error for any other folder. `canOpenFolders()` stays false, so Open folder stays off. `deleteFolder` stays "cannot": the browser's caches are removed by the app itself at the start.
- The app sends `ExplorerStarted` with `pastStreaming = "temp-live-run"` where there is a store, so the tree needs no new message. A folder that is not made yet is empty, as on desktop.

### 7.4 Files and what stays the same

| Change | Where |
|---|---|
| `RoutedFileSystem` + native test | `iv_platform`, `tests/platform` |
| `TempFileStore::list()`, both stores | `ports`, `iv_platform`; web test in `tests/platform/web` |
| `ivWebOpfsList` reports the size | `BrowserOpfs.js` |
| Shared folder task | `apps/common` |
| `WebHost` lists the folder; `Provider<ports::FileSystem>` gives the routed one | `apps/web` |
| `ExplorerStarted` with the folder | `WebApp` |

### 7.5 Risks to check in a browser

- **A capture of another tab.** OPFS is shared by tabs. A file another tab is still writing is listed, and read through a `File` snapshot, which locks nothing, so it opens as it was at that moment. The time and size shown are of the listing.
- **The capture of this tab, while streaming.** Opening files ends the stream (the app already does this), so the capture is finished first. To be tried: the cache the stream's session holds is let go before the file's own cache is made.
- **Pruning.** Captures older than 3 days are deleted at the start, on the pool. A listing made before that finishes may show a file that is then gone; opening it gives "could not be read", as for any file that is gone.
- **Two pool threads at once.** The store has one thread of its own and queues calls, so a listing waits for a write in progress and no more.

### 7.6 Steps

1. `RoutedFileSystem`, with tests, and `TempFileStore::list()` for the disk store, with a test.
2. The OPFS list and its size, with a test for the browser.
3. The shared folder task, and `WebHost` listing it.
4. The routed file system in the web provider, and `ExplorerStarted` in `WebApp`.
5. Your check in a browser, then a line in [the web checklist](../web/CHECKLIST.md).

Steps 1 and 3 are checked by the compiler and tests on this Mac. Steps 2 and 4, and the risks, only in a browser.

## 8. Deleting past streaming data (built 2026-12-08, awaiting your check on desktop and in a browser)

**Goal.** The user ticks captures in the past-streaming-data root, presses **Delete**, and confirms in a popup. It works on desktop and on the web. Today captures leave only by age: the app removes those last written more than 3 days ago at each start.

### 8.1 What the user sees

```
 [folder] [Open 2] [trash 2]                <- header: Delete is new
 ▾ past-streaming-data        [refresh]
    ☑ logcat-1733650000.log  12 MB
    ☑ logcat-1733660000.log  3 MB
    ☐ logcat-1733670000.log  in use         <- no checkbox
```

- **The tickboxes stay as they are.** Ticking a file ticks it. Ticking the root, or a folder, ticks all the files listed under it, so ticking past-streaming-data selects every capture: that is "delete all".
- **Delete** is a button in the header, beside Open. It shows the count of what is ticked, and is enabled only when **every ticked file is a capture** of this root. If any ticked file is from another folder, it is disabled, with the tooltip "Only past streaming data can be deleted". Open and Delete act on the same ticks.
- A capture that is **in use** has no checkbox and says "in use". In use means the stream that is running is writing to it, or it is among the open files. **When the stream stops, its capture is free**: it can be ticked, opened, saved and deleted. The log still shows it, so deleting it closes the log first, as Close does, and the popup says so. Only the app knows what is in use, so it is part of the app state (8.3).
- **The popup** opens when Delete is pressed. It says:

  > **Delete captures**
  > Delete 3 captures (47 MB)?
  > logcat-1733650000.log, logcat-1733660000.log, and 1 more
  > Their caches are deleted too. This cannot be undone.
  > [Cancel] [Delete]

  Up to 5 names are listed, then "and n more". Escape and Cancel close it, and nothing is deleted. Enter and Delete confirm.
- Afterwards the folder is listed again. If some could not be deleted, the line under the header (where `.iv_cache` reports its problems) says "*k* kept: in use by another window." or the host's error. The ticks of the deleted files go.
- The `.iv_cache` trash button of section 3 stays, and uses the same popup style.

### 8.2 One list, from the store, on both platforms

Section 7 lists the web captures through `TempFileStore::list()`. Desktop lists this root with `DiskFolders`, which shows everything in the folder, `.iv_cache` included. A user could then tick and delete a file that is not a capture, or a capture and leave its cache. So **desktop lists this root through the store too**, as the web does: only the files with the store's names, and no `.iv_cache` folder. The cache of a capture goes with it, as the 3-day cleanup already does. Every other root still lists through `DiskFolders`.

### 8.3 Changes

| Layer | Change |
|---|---|
| `ports::TempFileStore` | `remove(name)` answers removed, in use, or already gone. |
| `DiskTempFileStore` | Removes the file and its cache (`DiskCacheStore::cachesOf`). A failure to delete is an error. |
| `OpfsTempFileStore` | `ivWebOpfsRemove` already leaves a file another tab holds, and says nothing. It now answers 1 for that, which the cleanup ignores, so `remove` can say "in use". Its cache is the browser's own, removed at the next start, so nothing else. |
| `Host` | `deleteCaptures(paths, done)`. The host keeps to its capture folder and to the store's own names, and refuses any other path, as `deleteFolder` does. `done` gets what was removed, how many were kept, and the first error. |
| `ExplorerState` | `deletingCaptures` (the paths, their total size, whether it started), and `busy`, the paths in use. |
| `ExplorerMsg` | `DeletePressed`, `CapturesDeleteConfirmed`, `CapturesDeleteCancelled`, `CapturesDeleted{removed, kept, error}`, `ExplorerBusyChanged{paths}`. |
| `ExplorerOut` | `CapturesDeleteWanted{paths}`; the parent turns it into a `Cmd` and the host's call. |
| `ExplorerRows` | A row in use says so, and `filesUnder` leaves such files out, so ticking a folder skips them. A new `ExplorerRows::deletable(state)` says whether the ticks can all be deleted: they are not empty, and each is a file of the past-streaming-data folder. |
| `AppUpdate` | After each message it works out the paths in use (the open files, and the stream's file if one is shown) and tells the explorer when they change. The explorer cannot read the other features, so the parent tells it. |
| Views | The Delete button of the header, the "in use" rows, and the popup, which `.iv_cache` shares. |

Only one deletion is asked about at a time: the cache folder of section 3 and this one share the popup and exclude each other.

### 8.4 Rules the tests hold

- Nothing is asked of the host before the user confirms.
- Delete does nothing when no file is ticked, or when one ticked file is not a capture.
- A capture in use cannot be ticked, and ticking its folder skips it. A capture that becomes in use while ticked is dropped from the ticks.
- After the answer the folder is listed again, and the ticks of the deleted files go.
- The host refuses a path outside the capture folder, and a name the store does not give.
- A link, or a folder, in the capture folder is never touched.

### 8.5 Risks

- **The header is narrow.** The folder button, Open n and Delete n have to fit in a panel as narrow as 220 px. Delete shows the trash icon and the count. I would first show it in the gallery for your look.
- **Another window of the app on the same machine.** Desktop captures have no lock, so a second window streaming into a capture would be deleted under it, and go on writing into a file nobody sees. The window that writes it shows it as in use, and only that one. The popup says what it deletes, and I do not add a lock for this.
- **A stale list.** A capture can be deleted by the cleanup at the start, or by another tab, between listing and the click. `remove` says "already gone", which is a success.
- **The web.** `remove` of a file another tab holds is left, and counted as kept. Checked only in a browser.
- **Windows.** A file a window has open cannot be deleted there, which is an error, not "in use": the message is the system's. Unchecked here, as the other Windows code.

### 8.6 Steps

1. `TempFileStore::remove`, both stores, with tests (a native one for the disk store and its cache, the fake-OPFS one for the web).
2. The explorer feature: state, messages, update and rows, with tests, and the parent's work of telling it what is in use, with a test in `AppUpdateTest`.
3. The hosts: `deleteCaptures`, and desktop listing this root through the store.
4. The views: the Delete button, the "in use" rows and the popup. The header goes into the gallery first, to check that it fits.
5. Your check, on desktop and in a browser, then lines in the checklists.
