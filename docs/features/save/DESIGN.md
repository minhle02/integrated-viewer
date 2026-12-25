# Save: design

This document describes how the app meets [INTENT.md](INTENT.md).

## 1. Summary

This section summarizes the save design. Three terms come up first:

- A **stream** is the live log of one device, which the app gets over ADB.
- A **capture** is the file that the app writes for one stream.
- A **volume** is a place that files come from: the user's files, the captures, or the files of a host.

| As the user sees it | How the design does it |
|---|---|
| One Save for a stream, one for ticked files | Both send the same message, `SavePressed`, with the files of one volume |
| A dialog on desktop, a download in the browser | Each volume says how its files save: `SAVE_KIND_FILE`, `SAVE_KIND_DOWNLOAD` or `SAVE_KIND_NONE` |
| A failed save changes nothing | The copy goes to a temporary file. The temporary file replaces the destination only at the end. |

**Philosophy**

- The save feature of the app decides. The volumes do the work.
- A volume that cannot save has no save function. The app shows the Save buttons of that volume as off.
- No copy holds a whole log in memory.
- The **pool** is the set of worker threads that the engine uses. Copies run on the pool. They wait for the disk or the browser there, never on the main thread.
- The **engine** is the part that reads, filters and searches the logs. The engine takes no part in a save. A save copies files. It does not read rows.

## 2. High-level design

This section shows the main parts and the messages between them. The first diagram shows the parts. The second diagram shows the steps of one save.

```mermaid
flowchart LR
    TopBar -->|SavePressed: the stream's capture| Save[app: save feature]
    Explorer -->|ExplorerSaveWanted: the ticked files| Save
    Save -->|ChooseSaveFile| Dialogs[FileDialogs]
    Save -->|SaveFiles| Effects[LogcatEffects]
    Effects -->|VolumeOps::save| Volume
    Volume -->|desktop: FileConcat| Disk
    Volume -->|web: ConcatToTemp, then BrowserDownload| Downloads
    Volume -->|web, host: RemoteHostFiles| Host
```

```mermaid
sequenceDiagram
    actor U as User
    participant V as Views
    participant S as Save feature
    participant E as LogcatEffects
    participant D as FileDialogs
    participant Vol as Volume
    participant P as Pool

    U->>V: Save
    V->>S: SavePressed (files of one volume)
    alt the volume saves to a file
        S->>E: ChooseSaveFile (suggested name)
        E->>D: chooseSaveFile
        U->>D: names a file, or cancels
        D-->>S: SaveDestinationChosen
    else the volume saves as a download
        Note over S: the name is the destination
    end
    S->>E: SaveFiles (sources, destination)
    E->>Vol: save
    Vol->>P: copy
    P-->>Vol: bytes written, or an error
    Vol-->>S: SaveFinished
    S-->>V: the status bar shows the result
```

## 3. Low-level design

This section names the code parts of the save design.

```mermaid
classDiagram
    class SaveState {
        vector~VolumeSpec~ volumes
        SavePhase phase
    }
    class SavePhase {
        <<variant>>
        SaveIdle
        SaveChoosing
        SaveWriting
        SaveSaved
        SaveFailed
    }
    class SaveUpdate {
        apply(state, msg) Step
        isBusy(state) bool
        kindOf(state, volume) SaveKind
        savesAny(state) bool
    }
    class VolumeOps {
        save(files, destination, done)
    }
    class FileConcat {
        write(sources, destination)$
    }
    class ConcatToTemp {
        run(files, sources, target)$
    }
    class BrowserDownload {
        start(folder, name, downloadName, done)
    }
    SaveState --> SavePhase
    SaveUpdate ..> SaveState
    VolumeOps ..> FileConcat : desktop
    VolumeOps ..> ConcatToTemp : web
    VolumeOps ..> BrowserDownload : web
```

| Part | What it does |
|---|---|
| [SaveState.h](../../../modules/logcat/app/include/iv/logcat/app/save/SaveState.h), [SaveMsg.h](../../../modules/logcat/app/include/iv/logcat/app/save/SaveMsg.h), [SaveUpdate](../../../modules/logcat/app/src/save/SaveUpdate.cpp) | The save feature of the app. It allows one save at a time. |
| [VolumeSpec.h](../../../modules/logcat/app/include/iv/logcat/app/volumes/VolumeSpec.h) | The `SaveKind` of each volume |
| [Volumes.h](../../../modules/logcat/app/include/iv/logcat/app/volumes/Volumes.h) | `VolumeOps::save`. It is empty only when the volume's `SaveKind` is `SAVE_KIND_NONE`. |
| [FileDialogs.h](../../../modules/logcat/app/include/iv/logcat/app/FileDialogs.h) | `chooseSaveFile`, on systems with named files. A browser has no `FileDialogs`. |
| [FileConcat.h](../../../modules/platform/include/iv/platform/FileConcat.h) | Desktop: joins files on the disk |
| [ConcatToTemp.h](../../../modules/platform/include/iv/platform/ConcatToTemp.h) | Web: joins files into one new file in a temporary store |
| [BrowserDownload.h](../../../modules/platform/include/iv/platform/BrowserDownload.h) | Web: gives a file in the private file system to the browser as a download |
| [DesktopVolumes.cpp](../../../apps/integrated-desktop/DesktopVolumes.cpp), [WebVolumes.cpp](../../../apps/logcat-web/WebVolumes.cpp) | Make the volumes of each app and their save functions |

## 4. The save feature

This section describes the phases of a save and the rules for starting one. `SaveState` has these phases:

| Phase | Means | Next |
|---|---|---|
| `SaveIdle` | No save | On `SavePressed`: `SaveChoosing` for a file, or `SaveWriting` for a download |
| `SaveChoosing` | The user names the file | `SaveDestinationChosen` leads to `SaveWriting`. If the user cancels, the phase is `SaveIdle`. |
| `SaveWriting` | The volume copies the files | `SaveFinished` leads to `SaveSaved` or `SaveFailed` |
| `SaveSaved` | It holds the bytes written, or 0 if the size is not known. It also holds the destination. | `SaveDismissed` leads to `SaveIdle` |
| `SaveFailed` | The error | `SaveDismissed` leads to `SaveIdle` |

- `SavePressed` does nothing in these cases:
  - The volume cannot save.
  - A save is running.
  - There are no files.
- The suggested name is the file name of the one source. If there are several sources, it is `combined.log`.
- Each new load sends `SaveDismissed`. The status bar then stops showing a save of other logs.
- The top bar sends the stream's capture. The top bar's button is on when all of these are true:
  - The stream is active.
  - The stream has a file.
  - No save is running.
  - The captures volume can save.
- The Explorer sends the ticked files. It sorts them by file name, then by path. The Explorer's button is on when all the ticked files are in one volume, and that volume can save. See [ExplorerRows::savable](../../../modules/logcat/app/src/explorer/ExplorerRows.cpp).

## 5. Volumes and their saves

This section lists how each volume saves, for each app.

| App | Volume | `SaveKind` | How it saves |
|---|---|---|---|
| Desktop | captures | `SAVE_KIND_FILE` | `FileConcat::write`, on the pool |
| Desktop | the user's files | `SAVE_KIND_NONE` | — |
| Web, engine in the page | captures | `SAVE_KIND_DOWNLOAD` | `ConcatToTemp` on the pool, then `BrowserDownload` on the main thread |
| Web, host's engine | the host's files | `SAVE_KIND_DOWNLOAD`, if the host offers saves | the host makes the download (`RemoteHostFiles::save`) |
| VSCode (the app client) | captures | `SAVE_KIND_FILE` | One capture at a time. The extension copies the file (`ClientPort::copyFile`). |

### 5.1 Desktop: FileConcat

This subsection describes how the desktop app joins files.

- `FileConcat::write` copies the sources in order. It copies in pieces of 1 MB to `<destination>.part`. At the end, it renames that file to the destination. If the copy fails, it deletes the `.part` file. The old destination stays as it was.
- It refuses a source that is the destination.
- If a source grows while the copy reads it, the copy goes up to the end the source reaches when the copy reads it.

### 5.2 Web: a snapshot, then a download

This subsection describes the two parts of the web save.

The thread of its store holds a capture that the app is writing. Only that thread can read it. The main thread cannot read it. So the web save has two parts:

1. **Snapshot, on the pool.** `ConcatToTemp::run` reads the sources in pieces through the store. It writes the pieces in order to one new file in a second store, `temp-save`. Memory use is one piece.
2. **Download, on the main thread.** The snapshot is a closed file. The main thread can read a closed file. `BrowserDownload` makes a Blob URL of the snapshot. It then clicks a link, `<a download="name">`.

The page cannot know when the browser finishes a download. A Blob URL of a file in the private file system can stop working if the file goes too soon. So the snapshot stays. At each start, the app deletes the files of `temp-save` that are older than 24 hours. The code for this is `PruneTask`.

**Risks that only a browser shows:**

- **Twice the disk, for a time.** The snapshot is a copy. A very large capture needs room for the copy in the quota of the origin. A quota error shows in the status bar, like other errors.
- **A late download.** The copy takes time. So the click is old when the download starts. Chrome, Edge and Firefox allow that. **Safari may refuse a download that does not follow a click closely.**
- **Several downloads.** A browser can ask once if the site may download several files.
- **Names.** The browser can change the name. The status bar shows the name that the page asked for.
