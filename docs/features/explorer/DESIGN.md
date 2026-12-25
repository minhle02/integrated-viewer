# Explorer: design

This page describes how the app meets [INTENT.md](INTENT.md).

## 1. Summary

This section lists each need of the explorer and how the design meets it.

A **volume** is a place that files come from: the user's files, the captures, or the files of a host. A **capture** is the file that the app writes for one stream. A **tick** is a checkbox that selects a file for Save or Delete.

| Need | How the design meets it |
|---|---|
| One tree for the disk, the captures and the host's logs | Each source is a **volume**. A root is a `FolderRef`. A `FolderRef` holds a volume and a path. |
| What a root can do differs by app | A `VolumeSpec` says what its volume allows. Its `VolumeOps` do the work. An empty function means the volume cannot do that thing. |
| The explorer never waits | Each volume function answers later, on the UI thread. Work that waits for the disk or the browser runs on the pool. |
| Files in use cannot be ticked | The app tells the explorer which files are open or written to. |

**Philosophy**

- The explorer feature is pure. It has state, messages and outs. It asks its parent for all work.
- The explorer does not know desktop, web or host. It knows volumes.
- The app lists a folder only when the user opens it.
- A volume follows its own rules, whoever asks. It refuses a path that is not its own.
- The engine receives only files. It does not know folders.

## 2. Layout

This section shows the screen and the parts that draw it.

```
┌───────────────────────────────────────┐
│ File Explorer │ Filter & Bookmark     │  <- TabBar
├───────────────────────────────────────┤
│ [folder] [Open 2] [save]      [trash] │  <- header
│ ▾ past-streaming-data       [refresh] │
│    ☑ logcat-1733650000.log      12 MB │
│    ☐ logcat-1733670000.log     in use │  <- no checkbox
│ ▾ /Users/me/logs           [refresh x]│
│    ▸ .iv_cache               [delete] │
│    ☑ main-0001.log              12 MB │
├───────────────────────────────────────┤
│ open files, or the stream controls    │
└───────────────────────────────────────┘
```

- The tab shown is view memory, `AppViewMemory::sideTab`, in [AppView.h](../../../modules/logcat/ui/include/iv/logcat/ui/AppView.h). It is not app state. The app does not keep it after a restart.
- The ui-kit gives `TabBar`, the row of titles. It also gives `TreeRow`. A `TreeRow` has an indent, an arrow, a checkbox, a label, a note and buttons. The buttons list again, close and delete. Neither part knows about files.
- With no folder to show, the tree shows an empty state. On desktop, the empty state says "No folder open" with **Open a folder**. On the web, it says "Folders cannot be browsed here".

## 3. High-level design

The first diagram shows the parts and the messages between them. The second diagram shows one user action from start to end.

```mermaid
flowchart LR
    Panel[ExplorerPanel] -->|ExplorerMsg| Explorer[ExplorerUpdate]
    Explorer -->|ExplorerOut| App[AppUpdate]
    App -->|ListFolder, DeleteFolder, DeleteFiles, ChooseFolder| Effects[LogcatEffects]
    App -->|ExplorerOpenWanted| Files[files feature: put in order]
    App -->|ExplorerSaveWanted| Save[save feature]
    App -->|ExplorerBusyChanged| Explorer
    Effects -->|VolumeOps of the volume| Volumes
    Volumes -->|FolderListed, CacheDeleted, CapturesDeleted| Explorer
```

```mermaid
sequenceDiagram
    actor U as User
    participant P as ExplorerPanel
    participant X as ExplorerUpdate
    participant A as AppUpdate
    participant E as LogcatEffects
    participant V as Volume

    U->>P: opens a folder
    P->>X: FolderToggled
    X->>A: FolderListWanted (FolderRef)
    A->>E: ListFolder
    E->>V: list (on the pool)
    V-->>X: FolderListed (entries, or an error)
    U->>P: ticks files, presses Open
    P->>X: OpenPressed
    X->>A: ExplorerOpenWanted
    A->>A: files feature: the "put in order" dialog
```

## 4. Low-level design

This section lists the types, the files that hold them and the messages.

A `FileRef` refers to one file. The **pool** is the set of worker threads that the engine uses. It runs work off the UI thread.

```mermaid
classDiagram
    class ExplorerState {
        vector~VolumeSpec~ volumes
        vector~FolderRef~ roots
        map~FolderRef, Listing~ listings
        set~FolderRef~ expanded
        set~FileRef~ ticked
        optional~CacheDelete~ deleting
        optional~CaptureDelete~ deletingCaptures
        set~path~ busy
        set~path~ viewed
        optional~Error~ problem
    }
    class Listing {
        <<variant>>
        ListingLoading
        ListingDone
        ListingFailed
    }
    class ExplorerRows {
        of(state) vector~ExplorerRow~$
        canOpenFolders(state) bool$
        tickedVolume(state) VolumeSpec$
        savable(state) bool$
        deletable(state) bool$
        filesUnder(state, folder) vector~FileRef~$
    }
    class VolumeSpec {
        VolumeId id
        optional~path~ root
        string label
        bool opensFolders
        SaveKind save
        bool deletesFiles
        bool deletesCaches
    }
    class VolumeOps {
        list(folder, done)
        removeFiles(files, done)
        removeCaches(folder, done)
        save(files, destination, done)
    }
    class Volumes {
        add(spec, ops)
        specs()
        ops(id)
    }
    ExplorerState --> Listing
    ExplorerState --> VolumeSpec
    ExplorerRows ..> ExplorerState
    Volumes --> VolumeSpec
    Volumes --> VolumeOps
```

| Part | Where |
|---|---|
| State, messages, outs, update | [explorer/](../../../modules/logcat/app/include/iv/logcat/app/explorer/), [ExplorerUpdate.cpp](../../../modules/logcat/app/src/explorer/ExplorerUpdate.cpp) |
| The rows of the tree, and the rules for Save and Delete | [ExplorerRows.h](../../../modules/logcat/app/include/iv/logcat/app/explorer/ExplorerRows.h) |
| Volumes | [volumes/](../../../modules/logcat/app/include/iv/logcat/app/volumes/) |
| The panel | [ExplorerPanel.cpp](../../../modules/logcat/ui/src/ExplorerPanel.cpp) |
| The captures volume, for all apps | [CaptureVolume.h](../../../apps/common/CaptureVolume.h), [CaptureListing](../../../apps/common/CaptureListing.h), [CaptureDeletion](../../../apps/common/CaptureDeletion.h) |
| The volumes of each app | [DesktopVolumes.cpp](../../../apps/integrated-desktop/DesktopVolumes.cpp), [WebVolumes.cpp](../../../apps/logcat-web/WebVolumes.cpp) |

**Messages** are the inputs to the explorer: `ExplorerStarted`, `FolderPressed`, `FolderChosen`, `RootRemoved`, `FolderToggled`, `FileTicked`, `FolderTicked`, `FileOpened`, `Refreshed`, `OpenPressed`, `SaveTickedPressed`, `FolderListed`, `CacheDeletePressed`, `CacheDeleteConfirmed`, `CacheDeleteCancelled`, `CacheDeleted`, `ExplorerProblemDismissed`, `DeletePressed`, `CapturesDeleteConfirmed`, `CapturesDeleteCancelled`, `CapturesDeleted`, `ExplorerBusyChanged`.

**Outs** are the requests that the explorer sends to its parent: `FolderChoiceWanted`, `FolderListWanted`, `ExplorerOpenWanted`, `CacheDeleteWanted`, `CapturesDeleteWanted`, `ExplorerSaveWanted`. `AppUpdate` turns each out into a `Cmd`, or into a message for another feature.

## 5. The tree

This section says what the tree lists, and when it lists it.

- `ExplorerStarted` gives the volumes. Each volume that has a root shows that root first, in volume order. These roots are permanent. The folders that the user opens come after them. The user can close those folders.
- The app lists a folder only when the user expands it. `Refreshed` lists it again.
- `ListingDone` puts folders first. Then it sorts files by name as written, the same way the files feature sorts them. It keeps at most `EXPLORER_ENTRY_LIMIT` (2,000) entries. It counts the others in `hidden`. `ExplorerRows::of` shows the hidden entries as a row "n more".
- `FolderTicked` ticks the files that `ExplorerRows::filesUnder` gives. Those are the listed files under the folder. They include files in its open subfolders. They do not include files in use.
- `ExplorerRows::canOpenFolders` is true when a volume has `opensFolders`. Only the disk volume of the desktop has it.
- A double-click on a file sends `FileOpened`, which opens that file alone.

## 6. Volumes of each app

This section lists the volumes of each app and what each volume allows.

| App | Volume | Root | List | Delete files | Delete caches | Save |
|---|---|---|---|---|---|---|
| Desktop | `VOLUME_ID_CAPTURES` | `past-streaming-data`, the `temp-live-run` folder beside the program | the store's own files | yes | — | to a file |
| Desktop | `VOLUME_ID_FILES` | none. The user opens folders. | `DiskFolders` | — | `.iv_cache` folders | — |
| Web, engine in the page | `VOLUME_ID_CAPTURES` | `past-streaming-data`, the `temp-live-run` folder of the private file system (OPFS) | the store's own files | yes | — | as a download |
| Web, host's engine | `VOLUME_ID_HOST` | the ticket's name | the host | — | — | as a download, if the host offers it |

- The web app adds the captures volume only when the page can stream. Without that volume, the explorer has no root.
- **On both platforms, the captures list through their store.** The store lists only the files with names that it gives. So the tree never shows the `.iv_cache` folder of the captures. The user cannot delete a file that is not a capture. Deleting a capture also deletes its cache.
- Every other disk folder lists through `DiskFolders`, which shows everything in the folder.

### 6.1 Reading a capture in the browser

This section explains how the browser reads a capture.

The engine opens each file through one `FileSystem`. In the page, this is a `RoutedFileSystem`, in [RoutedFileSystem.h](../../../modules/platform/include/iv/platform/RoutedFileSystem.h). It sends each `FileRef` to the file system of its volume.

```mermaid
classDiagram
    class FileSystem {
        <<interface>>
        open(FileRef) ByteSource
        identity(FileRef) string
    }
    class RoutedFileSystem {
        route(volume, FileSystem)
    }
    class TempFileStore {
        <<interface>>
        list() vector~StoredFile~
        remove(path) RemoveOutcome
        removeOlderThan(limit)
    }
    FileSystem <|-- RoutedFileSystem
    FileSystem <|-- TempFileStore
    RoutedFileSystem --> FileSystem : files of each volume
    TempFileStore <|.. OpfsTempFileStore
    TempFileStore <|.. DiskTempFileStore
```

- The picked files go to the browser's file system. The captures go to the capture store. A file of a volume with no route is not found.
- The `RoutedFileSystem` has no browser code. So it is in `iv_platform` for all builds. The native tests cover it.
- The engine, the caches and the app do not change. A capture that opens this way is a file like any other. The identity of a capture is its name. So its cache is `.iv_cache/<name>/<identity>/`, in the browser's cache store.
- A call to the store waits for the browser. So the app never makes that call on the main thread. The capture volume runs the call on the pool. The answer then comes back to the main thread.

## 7. Deleting

This section explains how the app deletes captures and cache folders.

### 7.1 Captures

The first diagram shows the delete flow, from the user's press to the list refresh. The bullets after it give the rules.

```mermaid
sequenceDiagram
    actor U as User
    participant X as ExplorerUpdate
    participant A as AppUpdate
    participant V as Captures volume

    U->>X: DeletePressed
    X->>X: deletingCaptures (files, bytes), the question shows
    U->>X: CapturesDeleteConfirmed
    X->>A: CapturesDeleteWanted
    opt the log shows one of them
        A->>A: close the log first
    end
    A->>V: removeFiles (on the pool)
    V-->>X: CapturesDeleted (removed, kept, error)
    X->>X: list the folder again, drop the ticks of removed files
```

- The app does not ask the volume to delete anything before the user says yes. Only one question shows at a time. The cache folder and the captures share that question, and each one excludes the other.
- `DeletePressed` does nothing when no file is ticked. It also does nothing when the ticked volume does not delete files.
- After each message, `AppUpdate` finds the files in use. These are the open files, and the file of the stream that shows. It sends `ExplorerBusyChanged` when they change. The user cannot tick a file in use. The explorer clears the tick on a ticked file that becomes in use.
- `viewed` holds the capture of a stream that stopped while the log still shows it. The user can tick it. Its deletion closes the log first.
- `TempFileStore::remove` answers `REMOVE_OUTCOME_REMOVED`, `REMOVE_OUTCOME_IN_USE` or `REMOVE_OUTCOME_GONE`. Gone counts as deleted. In use counts as kept, and the explorer says "k kept: in use by another window."
- The store refuses:
  - a path outside its folder
  - a name that it does not give
  - anything that is not a plain file
- `DiskTempFileStore` deletes the file and its cache. `OpfsTempFileStore` leaves a file that another tab holds, and says so. The browser's cache of a capture is deleted at the next start.

### 7.2 Cache folders

This section covers the delete button on `.iv_cache` folders.

- A folder named `.iv_cache` (`cacheFolderName()`) has a delete button. `CacheDeleteConfirmed` sends `CacheDeleteWanted`. The volume's `removeCaches` deletes the folder on the pool. The tree lists the parent again.
- The volume accepts only that name. It refuses any other folder.
- A cache that a window still holds is "in use". It stays.

## 8. The host's files

This section describes the calls that let the page list and save the host's logs.

With a host's engine, `window.ivRemote` can also list the host's logs and save them. These calls belong to the host's own API. They sit next to `chooseFiles`. They are not engine requests. So the wire format does not change, and an older host still works.

```ts
interface IvRemote {
  // send, onReceive, onClose, chooseFiles ...
  /** The ticket's name: the root folder of list(). Without it, no root. */
  rootFolder?: string;
  /** What is in a folder of the host: `rootFolder`, or one of its folders. */
  list?(folder: string): Promise<IvRemoteEntry[]>;
  /** Starts a download of these files, one after another, as one file. */
  save?(names: string[], fileName: string): Promise<void>;
}
interface IvRemoteEntry { name: string; folder: boolean; size?: number }
```

The full interface is in [IvRemote.ts](../../../apps/web-common/server/src/IvRemote.ts).

- `list` and `save` are optional. [RemoteHostFiles](../../../modules/platform/include/iv/platform/RemoteHostFiles.h) asks `offersList()` and `offersSave()`. Then `WebVolumes::addHost` makes the volume from the answers.
- The root's path is the ticket's name. A `name` is the whole name, such as `android-logs/log01`. `OpenFiles` takes that name. So ticked rows open with no change.
- The host makes the joined download. The page only starts it. The browser streams the file from the host, so no log sits in the page's memory. The host checks access.
- The page cannot know when a download ends. So "Saved" means that the download started. The size is not known.
- A user can change the page. So the host must check each name against the ticket.

The example host, [host.py](../../../sdk/python/examples/host.py), answers with JSON text messages and one HTTP route:

```text
-> {"list": "android-logs"}                  <- {"entries": [{"name": "...", "folder": false, "size": 123}]}
-> {"save": ["android-logs/log01", ...]}     <- {"url": "/remote/save/<token>"}   (or {"error": "..."})
```

The page then fetches the URL with an `<a download>`. This JSON belongs to the example only. A real host can answer the promises in any way.

## 9. Risks

This section lists the known risks and what each one does.

- **A capture of another tab.** Tabs share OPFS. The tree lists a file that another tab still writes. A read goes through a `File` snapshot. The snapshot locks nothing. So the file opens as it was at that time.
- **A stale list.** The cleanup at start, or another tab, can delete a capture between the listing and the click. `remove` then says gone. That counts as a success. Opening the capture gives "could not be read".
- **Another desktop window.** Desktop captures have no lock. Only the window that writes a capture shows it as in use. A second window can delete it.
- **Windows.** Windows does not delete a file that a program holds open. Windows gives an error from the system. It does not give "in use".
