# Phase 6, step 2: volumes — design

**Status:** approved; implemented in sub-steps A to D (§5.1). The web wiring is
not yet checked in a browser (§7).

Step 2 of [../ARCHITECTURE.md §5](../ARCHITECTURE.md#5-order-of-work): rows 6
to 10 of its table.

**The goal:** the engine indexes, caches and queries. Where a file is, how it
is opened and how it is made belong to the platform. So the engine is given a
`FileRef` and hands it back to the platform, without reading it.

The engine's ports and API, the wire and the app change. The cache format and
the screens do not, so there is no mockup. The code below is pseudocode: it
fixes names and shapes, not every detail.

A **volume** is a place files come from, as the engine in use sees it. The
platform decides what is behind each:

| Volume | Its files |
|---|---|
| `FILES` | The user's own files: paths on desktop, or files picked in a browser |
| `CAPTURES` | The logs the app wrote from streams |
| `HOST` | Files a remote host serves, whichever engine reads them |

## 1. Summary

### 1.1 Why

| | As-is | To-be |
|---|---|---|
| A file | A bare path, whose meaning is guessed from its start | `FileRef{volume, path}`, from the screen to the platform |
| The engine opens files | Through `FileSystem`, and for a capture through the `TempFileStore` it swaps in | Through one `FileSystem` |
| The engine makes files | `TempFileStore`, which it can also read, list and delete through | `CaptureStore`, which only makes them |
| Routing | By folder prefix, web only | By volume, on every platform |
| Explorer roots | `roots`, `pastStreaming`, `hostFiles`, each with its own branches | A list of `FileRef`, and volumes that say what they can do |
| `Host` | 8 methods, 6 with a default that fails or gives up, and two `can…` flags | `Host`: files and clipboard. `FileDialogs`: folder and save name, only on desktop |
| File operations of the app | `DesktopHost` and `WebHost`, with `if` on the path | The volume of the file |
| Web wiring | Nested ternaries, four pointers that are null together, `WebHost` takes 10 arguments | `LocalWiring` or `RemoteWiring`, chosen once |
| Files and folders | Both a bare path | A file is a `FileRef`, a folder a `FolderRef` |
| Web caches (a bug) | Foldered by file name only, so two files named `main.log` delete each other's | `removeOthers` leaves them: all are cleared at startup anyway |

### 1.2 Differences from ARCHITECTURE.md

| ARCHITECTURE.md says | This design | Reason |
|---|---|---|
| The engine API and `logcat.fbs` do not change | Both carry `FileRef`. The wire gets a new identifier | The goal above. Only the web build uses the wire, so both ends are rebuilt together |
| `Volume` replaces the file ports | The engine keeps `FileSystem` and `CacheStore`, and gets `CaptureStore`. `Volume` is the app's side | The engine reads files; it never lists, deletes or saves them |
| Capabilities: list, open, delete, save, permanent, label | No `list` or `open` flag | Every volume in the explorer has both |
| `Host` keeps picking files and naming a save | Folder and save name move to `FileDialogs` | A browser has neither, and would need two methods that only give up |
| A `Topology` value | The wiring object is the choice | A value beside the object would say the same twice |

### 1.3 Philosophy

- A file is a volume and a path.
- A volume and a path name one file.
- A folder is another type than a file.
- Only the platform reads a path; the engine passes it on.
- The engine has one way to open a file.
- A new place for files is a new volume, not a new branch.
- A volume is data in the state and functions in the effects.
- A missing capability is an empty function, never a failing one.
- The app decides what is allowed; the volume only does it.
- Optional things come and go together, in one `std::optional`.

## 2. High-level design

### 2.1 What the engine asks of the platform

```mermaid
flowchart LR
    subgraph Engine["Engine: index, cache, query"]
        S["Session"]
        R["Run"]
    end
    subgraph Platform
        FS["FileSystem<br/>open, identity"]
        CS["CaptureStore<br/>create"]
        Cache["CacheStore<br/>open, removeOthers"]
    end
    R -->|FileRef| FS
    R -->|FileRef| Cache
    S -->|new stream| CS
```

`FileSystem` is `RoutedFileSystem`, which sends each ref to the file system of
its volume:

| Platform | `FILES` | `CAPTURES` | `HOST` |
|---|---|---|---|
| Desktop | `StdFileSystem` | `DiskTempFileStore` | |
| CLI | `StdFileSystem` | | |
| Web, its own engine | `BrowserFileSystem` | `OpfsTempFileStore` | |
| Host engine | | | `VirtualFileSystem` |

### 2.2 Where a FileRef is made

```mermaid
flowchart LR
    P["Pickers<br/>FILES, HOST"] --> A["app"]
    X["Explorer roots<br/>FILES, CAPTURES, HOST"] --> A
    CLI["Command line<br/>FILES"] --> E["engine"]
    A -->|OpenFiles| E
    E -->|"StreamChanged: CAPTURES"| A
```

The engine makes one kind: the capture it asked `CaptureStore` for.

### 2.3 The app's side

```mermaid
sequenceDiagram
    participant A as App (desktop or web)
    participant V as Volumes
    participant U as AppUpdate
    participant E as LogcatEffects

    A->>V: add(spec, ops), once for each volume
    A->>U: AppStarted(V.specs())
    Note over U: explorer and save keep the specs
    U->>E: ListFolder(folder)
    E->>V: ops(folder.volume).list(folder.path)
    V-->>E: listing, each entry a file or a folder
    E->>U: FolderListed(folder, listing)
```

A browser's `FILES` are only opened: the web app gives the explorer no `FILES`
volume.

| Volume | Listed on | Roots | Can |
|---|---|---|---|
| `FILES` | Desktop | Folders the user opens | Delete a folder of caches |
| `CAPTURES` | Desktop, web with devices | past-streaming-data, which stays | Delete files. Save to a named file (desktop) or as a download (web) |
| `HOST` | Web, if the host offers a listing | The host's root, which stays | Save as a download, if the host offers it |

## 3. Low-level design

```mermaid
classDiagram
    class FileRef {
        <<struct>>
        VolumeId volume
        path path
    }
    class FileSystem {
        <<interface>>
        +open(FileRef)
        +identity(FileRef)
    }
    class CaptureStore {
        <<interface>>
        +create() TempFile
    }
    class CacheStore {
        <<interface>>
        +open(FileRef, identity)
        +removeOthers(FileRef, identity)
    }
    class TempFileStore {
        <<interface>>
        +list()
        +remove(path)
        +removeOlderThan(time)
    }
    class RoutedFileSystem {
        +route(VolumeId, FileSystem)
    }

    FileSystem <|-- TempFileStore
    CaptureStore <|-- TempFileStore
    FileSystem <|-- RoutedFileSystem
    RoutedFileSystem o-- FileSystem
```

The app:

```mermaid
classDiagram
    class FolderRef {
        <<struct>>
        VolumeId volume
        path path
    }
    class VolumeSpec {
        <<struct>>
        VolumeId id
        optional~path~ root
        string label
        bool opensFolders
        SaveKind save
        bool deletesFiles
        bool deletesCaches
    }
    class VolumeOps {
        <<struct>>
        function list
        function removeFiles
        function removeCaches
        function save
    }
    class Volumes {
        +add(VolumeSpec, VolumeOps)
        +specs() vector~VolumeSpec~
        +ops(VolumeId) VolumeOps
    }
    class Host {
        <<interface>>
        +chooseFiles(done)
        +setClipboard(text)
    }
    class FileDialogs {
        <<interface>>
        +chooseFolder(done)
        +chooseSaveFile(name, done)
    }
    class Wiring {
        <<interface>>
        +engine() Engine
        +chooseFiles(done)
        +addVolumes(Volumes)
        +offersDevices() bool
    }

    Volumes o-- VolumeSpec
    Volumes o-- VolumeOps
    DesktopHost ..|> Host
    DesktopHost ..|> FileDialogs
    WebHost ..|> Host
    WebHost --> Wiring
    Wiring <|-- LocalWiring
    Wiring <|-- RemoteWiring
```

`LocalWiring` holds the transport, the device service, the captures and the
saves in one `std::optional`: a page has all four or none.

## 4. Pseudo code

### 4.1 Ports

```cpp
// modules/ports
enum VolumeId : uint8_t {
  VOLUME_ID_FILES = 0,
  VOLUME_ID_CAPTURES,
  VOLUME_ID_HOST,
  VOLUME_ID_MAX,
};

struct FileRef {
  VolumeId volume = VOLUME_ID_FILES;
  // What the volume calls the file: no two of its files are called the same.
  std::filesystem::path path;
  auto operator<=>(const FileRef&) const = default;
};

std::expected<..> RoutedFileSystem::open(const FileRef& i_file) {
  FileSystem* const target = m_targets[i_file.volume];
  if (target == nullptr) {
    return error(NOT_FOUND, "this app has no such files");
  }
  return target->open(i_file);
}
```

### 4.2 The engine

```cpp
struct Ports {
  ports::FileSystem& files;
  ports::Executor& executor;
  ports::DeviceService* devices = nullptr;
  ports::CaptureStore* captures = nullptr;  // was TempFileStore
  ports::CacheStore* caches = nullptr;
};

void Session::startStream(serial) {
  auto file = m_ports.captures->create();
  const ports::FileRef ref{VOLUME_ID_CAPTURES, (*file)->path()};
  // ...
}
```

`Session::reload` no longer builds other `Ports` for a capture: `files` opens
it. Everywhere else, `std::filesystem::path` becomes `ports::FileRef`, and the
engine reads `path` only to log it.

### 4.3 API and wire

```cpp
struct OpenFiles { std::vector<ports::FileRef> files; };
struct StreamChanged { ...; ports::FileRef file; };  // empty path: none
```

```fbs
file_identifier "IVLD";  // was IVLC: an older peer is refused, not misread

enum VolumeId : ubyte { Files, Captures, Host }
table FileRef { volume: VolumeId; path: string; }
table OpenFiles { files: [FileRef]; }
table StreamChanged { run: ulong; status: StreamStatus; error: Error;
                      file: FileRef; }
```

### 4.4 The host engine

`HostEngine` adapts the engine's `FileSystem` to the host's table of names. A
ref of another volume than `HOST` is not found. `VirtualFileSystem` keeps
taking names, so the Python SDK does not change.

### 4.5 The app

```cpp
void Volumes::add(VolumeSpec i_spec, VolumeOps i_ops) {
  assert(i_ops.list);
  assert((i_spec.save != SAVE_KIND_NONE) == static_cast<bool>(i_ops.save));
  i_spec.deletesFiles = static_cast<bool>(i_ops.removeFiles);
  i_spec.deletesCaches = static_cast<bool>(i_ops.removeCaches);
  // kept in the order added, which is the order of the roots
}

struct ExplorerState {
  std::vector<VolumeSpec> volumes;  // set once
  std::vector<FolderRef> roots;
  std::map<FolderRef, Listing> listings;
  std::set<FolderRef> expanded;
  std::set<ports::FileRef> ticked;
  // Paths: a file in use is in use in whichever tree shows it.
  std::set<std::filesystem::path> busy;
  std::set<std::filesystem::path> viewed;
};
```

`FolderRef` is the app's alone: the engine is only ever given files. Which a
row is comes from the listing: each volume's `list` says it of every entry, and
nothing is guessed from a name. So the messages say which they mean:

```cpp
struct FileTicked { ports::FileRef file; };      // were NodeTicked
struct FolderTicked { FolderRef folder; };
struct FileOpened { ports::FileRef file; };
struct FolderToggled { FolderRef folder; };      // was NodeToggled
struct Refreshed { FolderRef folder; };
```

Ticked files can be saved or deleted if all are of one volume that can.

```cpp
void on(const SavePressed& i_msg, SaveState& o_state, Outs& o_out) {
  const SaveKind kind = saveKindOf(o_state.volumes, i_msg.files.volume);
  if (kind == SAVE_KIND_NONE || isBusy(o_state) || i_msg.files.paths.empty()) {
    return;
  }
  if (kind == SAVE_KIND_FILE) {  // ask for a name first
    o_state.phase = SaveChoosing{i_msg.files};
    o_out.emplace_back(SaveChooseWanted{suggestedNameOf(i_msg.files)});
  } else {  // a download: the destination is only a name, no "/download/"
    write(i_msg.files, suggestedNameOf(i_msg.files), o_state, o_out);
  }
}
```

### 4.6 The web app

```cpp
// WebApp, once. index.html has loaded host.js before this.
if (platform::BrowserRemote::isOffered()) {
  m_wiring = RemoteWiring::create(waker);
} else {
  m_wiring = LocalWiring::create(*m_pool, *m_caches, waker);
}
m_wiring->addVolumes(m_volumes);
m_runtime.dispatch(logcat::AppStarted{m_volumes.specs()});
```

### 4.7 Web caches

```cpp
// A folder is named by the file's name, which other files may have too, so
// which of its caches are old versions of this file cannot be told.
void OpfsCacheStore::removeOthers(source, identity) {}  // removeAll cleans up
```

`CacheStore::removeOthers` says that a store may leave them. The disk's store
does not change: its folders are beside each file.

## 5. Files to change

| Where | Change |
|---|---|
| `ports/` | New `FileRef.h`, `FileRefs.h`, `CaptureStore.h`. `FileSystem`, `CacheStore` take `FileRef`. `TempFileStore` is also a `CaptureStore`; `list` and `remove` pure virtual |
| `logcat/api`, `logcat/wire` | §4.3 |
| `logcat/engine` | §4.2 |
| `platform/` | `StdFileSystem`, `BrowserFileSystem`, both temp stores, both cache stores take `FileRef`. `RoutedFileSystem` routes by volume |
| `platform/web/OpfsCacheStore`, `ports/CacheStore.h` | §4.7 |
| `host/` | `HostEngine` adapts names; `RootedCacheStore` takes `FileRef`; `VirtualFileSystem` is no longer a `ports::FileSystem` |
| `logcat/app/.../volumes/` (new) | `FolderRef.h`, `VolumeSpec.h`, `VolumeFiles.h`, `Listing.h` (from `ExplorerState.h`), `Volumes.h/.cpp` |
| `logcat/app` | Explorer, files, save, stream state on `FileRef`; `Host` and `FileDialogs`; `AppStarted`; effects route to volumes |
| `logcat/ui` | `ExplorerPanel`, `TopBar`, `StatusLine`: send and show `FileRef` |
| `apps/common/CaptureVolume.h/.cpp` (new) | `list` and `removeFiles` of a capture store, on the pool |
| `apps/desktop`, `apps/cli` | Routes of §2.1; `DesktopVolumes` (new); `DesktopHost` keeps choosers and clipboard |
| `apps/web` | New `Wiring.h`, `LocalWiring`, `RemoteWiring`, `WebVolumes`; `WebApp`, `WebHost`, `Provider` reduced |
| `sdk/python` | The test builds `FileRef`s; the identifier in its notes |
| `tests/` | See §7 |

### 5.1 Order

Each sub-step builds and passes every test before the next.

| | What |
|---|---|
| A | The web cache fix, its test first. Then `FileRef`, the volume types, `Volumes`, `CaptureVolume`, with tests, not used yet |
| B | The app's explorer and save switch to volumes; `Host` and `FileDialogs`. The engine still gets `ref.path` |
| C | `FileRef` goes down: app's open files, API, wire, engine, ports, platform, host |
| D | `LocalWiring` and `RemoteWiring` |

## 6. Behaviour changes

| Where | Now | After |
|---|---|---|
| Desktop: a capture opened from past-streaming-data | Its identity comes from its content, so the cache made while it streamed is dropped and made again | Its identity is its name, so that cache is used |
| Desktop: the capture folder reached through a folder you opened | Listed as the capture store lists it; its files can be saved and deleted | Listed as the disk has it, caches included; not saved or deleted there. The past-streaming-data root is as before |
| Ticks | One for each path, in every tree that shows it | One for each tree |
| A host's folder named `.iv_cache` | Has a delete button, which fails | No button |
| Web: an older version of a file's cache | Removed when the file is opened | Stays until the app next starts |
| A web page and host of different versions | Work | Refused: rebuild both |

## 7. Verification

- Engine tests: `SessionHarness` turns the names into `FILES` refs, so most
  cases stay as they are.
- `OpfsCacheStoreTest` (web): a sealed cache of one `main.log` survives the
  check of another. This fails today.
- `RoutedFileSystemTest`: by volume, and a volume with no route is not found.
- `WireTest`: a `FileRef` round trip; an unknown volume is refused.
- `HostEngineTest` and `test_engine.py`: `HOST` refs open; others do not.
- `ExplorerUpdateTest` keeps its cases on `FileRef`, and adds: one path in two
  volumes is ticked apart; files of two volumes are neither saved nor deleted;
  no delete button without `deletesCaches`.
- `SaveUpdateTest`: a file volume asks first, a download volume writes at once,
  a volume that cannot save does nothing.
- New `VolumesTest` and `CaptureVolumeTest`, with a fake store.
- `macos-debug`, `macos-release`, `web-release` at each sub-step; ASan and TSan
  once, after D.

The web wiring needs a browser, so no unit test covers it. **By hand (you):**

1. A page with devices: stream; past-streaming-data lists; Save downloads;
   Delete works.
2. A page with `host.py` and a ticket: the host's root lists; files open; Save
   downloads; Delete is greyed out.
3. A page without devices: no root, and Browse still opens files.
4. Desktop: stream, then open that capture from past-streaming-data; open a
   folder and delete its caches.

## 8. Later: host and local files in one app

A goal, not part of this step, and how is not decided. A web app still has one
engine, its own or the host's.

| Way | What it takes | Local and host files in one view |
|---|---|---|
| The browser's engine reads the host's files | A `FileSystem` for `HOST` that fetches byte ranges, and its route | Yes, with no change to the engine. The first open downloads the whole file |
| Two engines in one app | A class that presents both as one | No |

Either way `HOST` stays its own volume: it says where a file is, not which
engine reads it.
