# File explorer and tabbed side panel: design

**Status: questions answered 2026-12-08. Steps 1-5 built on desktop (2026-12-08), awaiting your check by hand. Not built: past-streaming-data on the web (see section 5), and the host-engine root.**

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
| The host's served names | no | no | yes, needs a new `ivRemote.list()` |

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
