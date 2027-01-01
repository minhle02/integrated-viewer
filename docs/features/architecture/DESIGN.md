# Architecture: design

This file tells how the code divides into layers and modules. It also tells how the parts connect, and how an app starts and stops. The rules that this design follows are in [INTENT.md](INTENT.md). The inside of the engine is in [engine](../engine/DESIGN.md).

## 1. Summary

The code has four layers. A layer is a set of CMake libraries. A library sees only the headers of the libraries that it links. So the build keeps the layers separate.

A **module** is one CMake library. The build keeps each module in its own folder under `modules/`.

| Layer | Does | Modules |
|---|---|---|
| Front ends | Draw the state of the app. Turn input into messages. | `logcat/ui`, `ui-kit`, `ui-window`, `logcat/client`, and the TypeScript UI of VSCode |
| App | Decide what the user sees. Hold the filters, the files, the scroll position, the selection and the bookmarks. | `logcat/app`, `mvu`, `table-model` |
| Engine | Index, cache, filter and search logs. | `logcat/api`, `logcat/engine`, `logcat/core`, `logcat/wire`, `bridge/local`, `bridge/rpc`, `bridge/switch` |
| Platform | Open and make files. Run threads. Reach devices. | `ports`, `platform`, `device`, `adb`, `logcat/capture`, `base` |

Two more parts are next to the layers:

- `host` holds one engine, for a host at the other end of two pipes. The program `iv_logcat_host` consists of `host`. See [remote-engine](../remote-engine/DESIGN.md).
- `logcat/capture` streams the logs of devices into files. The engine reads those files like any other file. See [adb-streaming](../adb-streaming/DESIGN.md).

### 1.1 Philosophy

This section lists the principles that the design follows.

- Give each class one reason to change.
- Model each state as a type, not a flag.
- Give each rule one owner.
- Name each file by its volume and its path. Never name a file by a prefix of its path.
- Only the platform reads a path. The engine forwards it.
- Make a capability data. Do not make it a default method that fails.
- The engine queries logs. It does not manage devices.
- The app decides. The front ends draw.
- The wire is the only boundary between processes. The wire is the FlatBuffers message format.
- The build checks a layer, not a review.

## 2. Blocks

This section shows the parts and how they connect.

Solid arrows are calls. Dotted arrows are events.

```mermaid
flowchart TB
    subgraph Frontends["Front ends: draw only"]
        Desktop["apps/integrated-desktop<br/>ImGui"]
        Web["apps/logcat-web<br/>WASM + ImGui"]
        VSC["VSCode webview<br/>TypeScript"]
    end

    Client["logcat/client<br/>intents in, state out"]

    subgraph App["App: decides"]
        LApp["logcat/app<br/>AppUpdate, LogcatEffects, Volumes"]
        Mvu["mvu<br/>Runtime"]
        TM["table-model"]
    end

    subgraph Engine["Engine: queries logs"]
        Api["logcat/api<br/>Engine, Streamer, Request, Event"]
        BLocal["bridge/local"]
        BRpc["bridge/rpc<br/>RpcBridge, RemoteStreamer"]
        Eng["logcat/engine"]
        Core["logcat/core"]
        Wire["logcat/wire"]
    end

    Capture["logcat/capture<br/>CaptureService"]
    Host["host<br/>HostProgram, HostEngine"]

    subgraph Platform["Platform: backs the ports"]
        Ports["ports"]
        Plat["platform"]
        Device["device"]
        Adb["adb"]
    end

    Desktop & Web --> LApp
    VSC --> Client --> LApp
    LApp --> Mvu & TM & Api
    LApp -->|requests| BLocal & BRpc
    BLocal --> Eng
    BRpc --> Wire
    Eng -.->|events| LApp
    Eng --> Core & Ports
    Capture --> Ports
    Host --> BLocal & Capture & Wire
    Plat -.->|implements| Ports
    Device -.->|implements| Ports
    Device & Plat --> Adb
```

| Part | Owns | Responsible for | Never |
|---|---|---|---|
| Front end | state of its widgets only | drawing, turning input into messages or intents | reads files, holds more log data than it shows |
| App | filter list, file order, scroll position, search text, selection, bookmarks, the rows held | the update functions, and the requests to the engine | parses or filters logs |
| Engine | the current load: its blocks, layers, panels and caches | handling requests one at a time, serving rows, publishing events | draws, finds devices, reads a path itself |
| `logcat/core` | nothing shared | parsing, line indexes, filter and search matching | I/O, threads |
| Ports | interfaces only | saying what the engine and the app need from outside | implementations |
| Platform | the OS objects | files, threads, sockets, ADB, the browser | knows a feature |

## 3. Module dependencies

This section shows which modules may depend on which. Each module is a library. The `iv_add_module` function in [cmake/Module.cmake](../../../cmake/Module.cmake) makes each module. A module keeps its public headers in `include/`. A dependency listed in `DEPS` is public. The diagram does not draw `iv_base` or the standard library.

```mermaid
flowchart TB
    APPS["apps/*"]
    LUI["iv_logcat_ui"]
    KIT["iv_ui_kit"]
    WIN["iv_ui_window"]
    CLIENT["iv_logcat_client"]
    LAPP["iv_logcat_app"]
    MVU["iv_mvu"]
    TABLE["iv_table_model"]
    HOST["iv_host"]
    LOCAL["iv_bridge_local"]
    RPC["iv_bridge_rpc"]
    WIRE["iv_logcat_wire"]
    CAP["iv_logcat_capture"]
    LENG["iv_logcat_engine"]
    LAPI["iv_logcat_api"]
    LCORE["iv_logcat_core"]
    PORTS["iv_ports"]
    DEV["iv_device"]
    PLAT["iv_platform"]
    ADB["iv_adb"]

    APPS --> LUI & WIN & CLIENT & HOST & LOCAL & RPC & CAP & DEV & PLAT
    LUI --> LAPP & KIT
    KIT --> TABLE
    CLIENT --> LAPP & RPC
    LAPP --> LAPI & LCORE & MVU & PORTS & TABLE
    HOST --> LOCAL & CAP & WIRE & PLAT
    LOCAL --> LAPI & LENG
    RPC --> LAPI & WIRE & PORTS
    WIRE --> LAPI
    CAP --> LAPI & LCORE & PORTS
    LENG --> LAPI & LCORE & PORTS
    LAPI --> LCORE & PORTS
    DEV --> ADB & PORTS
    PLAT --> ADB & PORTS
```

| Module | Depends on | Must not contain |
|---|---|---|
| `iv_base` | the standard library | code of a feature |
| `iv_ports` | `iv_base` | implementations |
| `iv_mvu` | nothing | logcat, ImGui, OS calls |
| `iv_io` | `iv_base`, `iv_mvu`, `iv_ports` | code of a feature, OS calls. It holds the router of the device loop: the features come to it, it does not know them |
| `iv_table_model` | nothing | ImGui, logcat |
| `iv_logcat_core` | `iv_base`, RE2 | I/O, threads, UI |
| `iv_logcat_api` | `iv_logcat_core`, `iv_ports` | implementations. It is header-only. It holds `Engine`, `Streamer`, the requests, the events and the rows |
| `iv_logcat_engine` | `iv_logcat_api`, `iv_logcat_core`, `iv_ports`, zstd | UI, OS calls. Any public header besides `ThreadedEngine.h`, `Ports.h` and `EngineSettings.h` |
| `iv_logcat_wire` | `iv_logcat_api`, FlatBuffers | anything but encoding and decoding the wire |
| `iv_logcat_capture` | `iv_adb`, `iv_io`, `iv_logcat_api`, `iv_logcat_core`, `iv_ports` | UI, OS calls |
| `iv_bridge_local` | `iv_logcat_api`, `iv_logcat_engine` | anything but giving the app an engine in its own process |
| `iv_bridge_rpc` | `iv_logcat_api`, `iv_logcat_wire`, `iv_ports` | the network. It receives a link |
| `iv_bridge_switch` | `iv_logcat_api`, `iv_ports` | what an engine is made of. It receives the engines |
| `iv_logcat_app` | `iv_logcat_api`, `iv_logcat_core`, `iv_mvu`, `iv_ports`, `iv_table_model` | ImGui, OS calls, the engine |
| `iv_logcat_client` | `iv_logcat_app`, `iv_bridge_rpc`, FlatBuffers | ImGui, the engine |
| `iv_logcat_ui` | `iv_logcat_app`, `iv_ui_kit`, Dear ImGui | log processing |
| `iv_ui_kit` | `iv_base`, `iv_table_model`, Dear ImGui | logcat |
| `iv_ui_window` | `iv_base`, SDL3, Dear ImGui | logcat |
| `iv_adb` | `iv_base`. It defines the transport that it needs | OS calls, I/O, threads |
| `iv_device` | `iv_adb`, `iv_io`, `iv_ports` | code of a feature, OS calls |
| `iv_platform` | `iv_adb`, `iv_io`, `iv_ports`, the OS | code of a feature, UI |
| `iv_host` | `iv_bridge_local`, `iv_io`, `iv_logcat_capture`, `iv_logcat_wire`, `iv_platform`, FlatBuffers | UI |

- Features depend on `ports`, never on `platform`. `platform` depends on no feature.
- `iv_device` gives device tracking and streams. Logcat, the terminal and the scrcpy viewer use it.
- Only `apps/` and `host` link `iv_bridge_local`. So they choose where an engine runs.
- The command-line tool uses the engine through the same bridge as the apps.

### 3.1 What the build checks

This section lists the checks that the build makes.

| Check | How |
|---|---|
| The app does not include the engine | [tests/boundaries/AppIncludesEngine.cpp](../../../tests/boundaries/AppIncludesEngine.cpp) must fail to compile |
| Core does not include the engine | [CoreIncludesEngine.cpp](../../../tests/boundaries/CoreIncludesEngine.cpp) must fail to compile |
| The client includes neither the engine nor ImGui | [ClientIncludesEngine.cpp](../../../tests/boundaries/ClientIncludesEngine.cpp) and [ClientIncludesImGui.cpp](../../../tests/boundaries/ClientIncludesImGui.cpp) must fail to compile |
| A type with no provider does not compile | [MissingProvider.cpp](../../../tests/boundaries/MissingProvider.cpp) must fail to compile |
| Nothing outside the UI needs the UI | `IV_BUILD_UI=OFF` builds the engine side without SDL3, Dear ImGui and the window apps. The Linux presets use it. |
| The app logic needs no threads | The `webview-release` preset builds `logcat/client` with `IV_WEB_THREADS=OFF` |

## 4. Ports

This section describes the ports. A **port** is an interface to the outside world. The ports are in `modules/ports`.

The engine receives its ports in one struct. The struct is in [Ports.h](../../../modules/logcat/engine/include/iv/logcat/engine/Ports.h).

```cpp
struct Ports {
  ports::FileSystem& files;
  ports::Executor& executor;
  ports::GrowingFiles* growing = nullptr;  // without it, every file is read as it is
  ports::CacheStore* caches = nullptr;     // without it, every file is read as text
};
```

```mermaid
classDiagram
    direction TB
    class FileSystem {
        <<interface>>
        +open(FileRef) ByteSource
        +identity(FileRef) string
    }
    class ByteSource {
        <<interface>>
        +size() uint64_t
        +read(offset, buffer) size_t
    }
    class CacheStore {
        <<interface>>
        +open(FileRef, identity) CacheFolder
        +removeOthers(FileRef, identity)
    }
    class CaptureStore {
        <<interface>>
        +create() TempFile
    }
    class TempFileStore {
        <<interface>>
        +list()
        +remove(path)
        +removeOlderThan(time)
    }
    class GrowingFiles {
        <<interface>>
        +follow(FileRef, listener) FileExtent
        +unfollow(listener)
    }
    class DeviceService {
        <<interface>>
        +watch(listener)
        +retry()
    }
    class Executor {
        <<interface>>
        +post(Task)
    }
    class ByteLink {
        <<interface>>
        +send(message)
    }

    FileSystem ..> ByteSource : opens
    FileSystem <|-- TempFileStore
    CaptureStore <|-- TempFileStore
```

| Port | Says | Implementations |
|---|---|---|
| `FileSystem`, `ByteSource` | Open a file. Read its bytes at an offset. Give an identity that changes when its content can change. | `StdFileSystem`, `BrowserFileSystem`, `RoutedFileSystem`, the files of `HostEngine` |
| `CacheStore` | Where the cache store keeps a file's cache, and its writer lock | `DiskCacheStore`, `OpfsCacheStore`, `RootedCacheStore`, `VolumeCacheStore` |
| `CaptureStore`, `TempFileStore` | Make the files of streams. List, remove and prune them. | `DiskTempFileStore`, `OpfsTempFileStore` |
| `GrowingFiles` | Which files are still written, and how far they go | `CaptureService` |
| `DeviceService`, `ServerLauncher` | The devices, and the program that starts their server | `AdbDeviceService`, `ProcessServerLauncher` |
| `Reactor` | The channels to the adb server and to programs, and the timers of the device loop. Nothing in it waits. | `PollReactor`, `BrowserReactor` |
| `Executor`, `Task` | Run work on threads, by priority | `ThreadPool` |
| `ByteLink` | Send one whole message to the other end of a connection | `BrowserRemote`, `FrameLink` |
| `PipeIn`, `PipeOut` | The ends of a pipe | `StdioPipes` |

- A `ByteSource` only reads. Any thread may call `FileSystem::open`.
- An identity never waits for the file. A file system whose files are still on their way knows their identities before they arrive. See [engine-cache](../engine-cache/DESIGN.md).
- In the browser, a read of a picked file must go to the main thread. See [web](../web/DESIGN.md).

## 5. Files and volumes

This section says how the engine refers to files. The engine indexes, caches and queries logs. The platform decides where each file is. It also decides how the platform opens files and how it makes them. So the engine receives a `FileRef`. It returns the `FileRef` to the platform without reading the file.

```cpp
enum VolumeId : uint8_t {
  VOLUME_ID_FILES = 0,  // the user's own: on disk, or picked in a browser
  VOLUME_ID_CAPTURES,   // the logs the app wrote from streams
  VOLUME_ID_HOST,       // those a remote host serves
  VOLUME_ID_TEMP,       // those the plugins' helpers made
  VOLUME_ID_MAX,
};

struct FileRef {
  VolumeId volume = VOLUME_ID_FILES;
  std::filesystem::path path;  // what the volume calls the file
};
```

A **volume** is a place that files come from: the user's files, the captures, or the files of a host. Each volume has a `VolumeId`. A **capture** is the file that the app writes for one stream.

A volume and a path name one file. A file is never a folder. The app has its own `FolderRef`, for the tree of the explorer. The engine only ever receives files.

### 5.1 The engine side

This section says which file system opens the files of each volume.

The engine opens every file through one `FileSystem`. An app gives the engine a `RoutedFileSystem` ([RoutedFileSystem.h](../../../modules/platform/include/iv/platform/RoutedFileSystem.h)). The `RoutedFileSystem` sends each `FileRef` to the file system of its volume. A volume that the app does not route is "not found".

| App | `FILES` | `CAPTURES` | `HOST` | `TEMP` |
|---|---|---|---|---|
| Desktop | `StdFileSystem` | `DiskTempFileStore` | — | `DiskFolderStore` |
| Command line | `StdFileSystem` | — | — | — |
| Web, with its own engine | `BrowserFileSystem` | `OpfsTempFileStore`, if the page offers devices | — | `OpfsFolderStore` |
| `iv_logcat_host` | `StdFileSystem`, only with `--open-paths` | `DiskTempFileStore`, only with `--streams` | `VirtualFileSystem` | — |

```mermaid
flowchart LR
    Pickers["file choosers<br/>FILES, HOST"] --> App["app"]
    Roots["explorer roots<br/>FILES, CAPTURES, HOST"] --> App
    Cli["command line<br/>FILES"] --> Engine["engine"]
    App -->|OpenFiles| Engine
    Streamer["Streamer"] -->|"StreamChanged: CAPTURES"| App
```

The engine makes no `FileRef` of its own. The `Streamer` that writes a capture gives the capture its `FileRef`.

### 5.2 The app side

This section says how the app keeps its volumes.

The app holds a list of volumes in `Volumes` ([Volumes.h](../../../modules/logcat/app/include/iv/logcat/app/volumes/Volumes.h)). A `VolumeSpec` is data in the state. It has the root, the label, whether the user can open folders of the volume, and the save kind of its files. A `VolumeOps` holds the functions that do the work: `list`, `removeFiles`, `removeCaches` and `save`. An empty function means that the volume cannot do that work.

```mermaid
classDiagram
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
    Volumes o-- VolumeSpec
    Volumes o-- VolumeOps
    DesktopHost ..|> Host
    DesktopHost ..|> FileDialogs
    WebHost ..|> Host
    AppClient ..|> Host
    AppClient ..|> FileDialogs
```

- `Host` holds what every system provides: choosing files and the clipboard.
- `FileDialogs` is only for a system with folders and named files. A browser has no folders and no named files. So a browser has no `FileDialogs`.
- The app decides what the volumes may do. A volume only performs it.

| Volume | Shown on | Roots | Can |
|---|---|---|---|
| `FILES` | desktop | the folders the user opens | remove a folder of caches |
| `CAPTURES` | desktop, and a web page with devices | `past-streaming-data`, which stays | remove files. Save to a named file (desktop), or as a download (web) |
| `HOST` | web, if the host offers a listing | the root of the host, which stays | save as a download, if the host offers it |

See [explorer](../explorer/DESIGN.md) and [save](../save/DESIGN.md) for the explorer and saving.

## 6. Startup and shutdown

This section says how the app makes its objects, and how it stops them. Modules receive their dependencies through constructors. A **provider** is the factory for one type. The web app, the command-line tool and the UI gallery have providers that make the objects. The integrated desktop app makes its objects in `run` in `Main.cpp`, with no providers. In each app, `Main.cpp` owns the objects. There is no service locator and no dependency injection (DI) framework.

### 6.1 Rules

This section lists the rules for providers.

1. `Provider<T>::create(...)` is a factory. It takes dependencies as parameters. It returns a `std::unique_ptr<T>`. Where the creation can fail, such as for a window, it returns a `std::expected` of one.
2. Only code under `apps/` includes `Provider.h`. Code under `modules/` never does.
3. `tests/` and `bench/` construct modules directly. They use fakes, or the objects that they measure.
4. Services are never singletons.

This design rejected a service locator inside the modules. A service locator hides what a module needs. It also makes the logic hard to follow.

### 6.2 Providers

This section shows one provider, from the web app.

```cpp
// apps/logcat-web/Provider.h: the dependency map of the web app
template <class T>
class Provider {
  static_assert(false, "no provider for this type");
};

template <>
class Provider<logcat::Engine> {
 public:
  // An engine in this process, through LocalBridge. It starts its thread.
  static std::unique_ptr<logcat::Engine> create(const logcat::Ports i_ports,
                                                std::function<void()> i_wake);
};
// ...one specialization for each service
```

`Provider.cpp` defines each `create`. So concrete types and OS headers do not appear in the header. The full map is in [apps/logcat-web/Provider.h](../../../apps/logcat-web/Provider.h).

| Mistake | Result |
|---|---|
| No provider for a type | compile error |
| Wrong or missing dependency | compile error |
| `create` declared but not defined | link error |

### 6.3 The desktop app

This section lists the order in which the desktop app makes its objects.

`run` in [apps/integrated-desktop/Main.cpp](../../../apps/integrated-desktop/Main.cpp) makes the objects in this order:

1. The fonts and the window.
2. The ADB launcher, the loop of the device features (`ProgramLoop`), the device service and the hub of the mirrors.
3. The settings store. A picture reads no settings, so it has none.
4. The two mirrors with their plugins, and the terminal.
5. The file system of the disk and the capture store. Then the `CaptureService`, and the start of the loop.
6. The `RoutedFileSystem`, over the disk and the captures. The cache store, the thread pool and the engine. A picture has no cache store.
7. The host, the volumes, the `LogcatEffects` and the `Runtime` of the log. The app then dispatches `AppStarted`, with the specs of the volumes. It opens the files of the command line.
8. The links, the menu bar, the shell and the window.

```mermaid
sequenceDiagram
    actor U as User
    participant M as Main
    participant W as Window
    participant R as Runtime
    participant E as Engine

    U->>M: start
    M->>W: create
    M->>E: create, through LocalBridge (starts its thread)
    M->>R: create (effects, sources)
    M->>R: dispatch AppStarted
    loop each frame that has work
        M->>W: frame(draw)
        W->>R: step, then the views draw
    end
    U->>W: close the window
    M->>E: reset (stops the engine's thread)
    M->>M: pool shutdown, then the objects go in reverse order
```

- The engine goes before the pool that it uses.
- Anything that owns threads has an explicit stop. Destructors are a backstop only.
- A missing `adb` does not stop the startup. File viewing works, and the device list shows the error.
- Startup never blocks the UI on `adb`.

### 6.4 Other apps

- **Web.** `main` returns. The loop then continues through callbacks. So the objects live in a `WebApp` on the heap, for as long as the page is open. Nothing may rely on a destructor to save data. A `Wiring` object is chosen once. It gives the engine, the file chooser, the volumes and the streamer. `LocalWiring` is for an engine in the page. `RemoteWiring` is for an engine that a host runs. See [web](../web/DESIGN.md).
- **Command line.** `iv_cli` makes a `StdFileSystem`, a pool and an engine through `LocalBridge`.
- **`iv_logcat_host`.** It reads its arguments. It takes control of stdin and stdout. It makes its ports. It runs a `HostProgram`. See [remote-engine](../remote-engine/DESIGN.md).
- **VSCode.** The app runs in WebAssembly as an `AppClient`. The engine runs in `iv_logcat_host`. See [vscode](../vscode/DESIGN.md).

## 7. Ownership and errors

This section says which C++ type shows ownership, and how the code handles a failure.

| Meaning | Type |
|---|---|
| Creating and giving ownership | `std::unique_ptr<T>` |
| Using something owned elsewhere | `T&` |
| Same, but it can be absent | `T*` |
| Lifetime truly shared, such as a `Looper` and a `Run` that tasks keep alive | `std::shared_ptr<T>`, rarely |

| Situation | Use | Examples |
|---|---|---|
| A failure that is expected, and that the caller handles | `std::expected<T, base::Error>` | file not found, read error, regex not valid |
| A failure that cannot be recovered locally | the exception continues | out of memory |
| A bug in the code | `assert`, then fix it | index out of range |

- Check a `std::expected` before `*` or `->`. On an error, using `*` or `->` causes undefined behaviour. `.value()` throws instead.
- `std::expected` does not catch exceptions. Code that must turn an exception into an error value catches it explicitly.
- **No exception may leave `main` or the function of a thread.** Such an exception calls `std::terminate`. `main` catches everything. `Task::run` is `noexcept`. A task posts its failure as a result. The engine reports that failure as `EngineError`.

## 8. Files and folders

This section says what each folder and file of the repository is for.

### 8.1 Top level

| Path | Role |
|---|---|
| `CMakeLists.txt`, `CMakePresets.json` | the build, and the named builds. See [development.md](../../development.md) |
| `cmake/` | shared build rules |
| `modules/` | all reusable code, one library for each folder |
| `apps/` | programs: providers and `main`, kept thin |
| `sdk/` | the Python SDK and the TypeScript SDK |
| `tests/` | tests, one folder for each module, with integration and boundary tests beside them |
| `bench/` | `iv_bench`, and the prototype of the cache format |
| `scripts/` | Python tools: the test log generator, dropping files from the file cache, the Linux build |
| `docker/` | the containers of the Linux builds |
| `assets/` | the bundled fonts and icons, and their licences |
| `docs/` | these documents |

| `cmake/` file | Role |
|---|---|
| `Module.cmake` | `iv_add_module`, the shape of every library |
| `Dependencies.cmake` | third-party code, pinned by version and hash |
| `Warnings.cmake` | compiler warnings |
| `Sanitizers.cmake` | AddressSanitizer, UBSan and ThreadSanitizer |
| `Lint.cmake` | the `format`, `format-check` and `tidy` targets |
| `Web.cmake` | the flags of the Emscripten builds, and `IV_WEB_THREADS` |
| `WindowsGuiApp.cmake` | a window app on Windows |
| `ClangXwin.cmake` | the Windows cross-build |

### 8.2 Shape of a module

This section shows the folder layout of one module.

```
modules/logcat/engine/
├── CMakeLists.txt
├── include/iv/logcat/engine/    # public headers: only what another module includes
└── src/                         # implementation and internal headers
```

- A module sees only the headers of the libraries it links.
- Folders follow the namespaces under `iv`, such as `iv::logcat`.
- Make a folder when there is code for it.
- Each feature has its own folder beside `logcat/`, such as `modules/scrcpy/` and `modules/terminal/`.

### 8.3 Modules

The public headers of each module show what it gives. This table says what each module is for.

| Module | For |
|---|---|
| `base` | errors, logging, path text, hashing |
| `ports` | the interfaces of section 4 |
| `platform` | the OS and browser implementations of the ports: files, caches, captures, threads, sockets, pipes, finding `adb`, the browser's files, downloads and remote link |
| `adb` | the ADB protocol, without I/O |
| `device` | `AdbDeviceService`: the devices, over ADB |
| `mvu` | the Elm runtime, templates only |
| `table-model` | the position, selection and style of a table, with no UI |
| `ui-kit` | ImGui components that are not tied to logcat: tokens, themes, fonts, icons, controls, the virtual table, layout |
| `ui-window` | the SDL3 window, its renderer, the Dear ImGui frame, the system's file chooser and the clipboard |
| `logcat/core` | parsing, line indexes, filters, pattern matching, block summaries. No I/O, no threads |
| `logcat/api` | what the app and an engine share: `Engine`, `Streamer`, the requests, the events, the rows |
| `logcat/engine` | the engine. Its public headers are `ThreadedEngine.h`, `Ports.h` and `EngineSettings.h` |
| `logcat/wire` | the FlatBuffers wire of the engine and of the streams: `Wire`, `StreamWire` |
| `logcat/capture` | `CaptureService`: streams the logs of devices into captures |
| `bridge/local` | `LocalBridge`: an engine in the process of the app |
| `bridge/rpc` | `RpcBridge` and `RemoteStreamer`: an engine and a streamer at the other end of a link |
| `bridge/switch` | `EngineSwitch`: one engine for the app, in front of a local one and a remote one |
| `host` | `HostProgram`, `HostEngine`, `VirtualFileSystem`, the frames and their codecs |
| `logcat/app` | the Elm layer, one folder for each feature: files, rows, log, filters, search, copy, bookmarks, stream, explorer, save, volumes |
| `logcat/client` | `AppClient`: the app for a UI in another language, with `view.fbs` |
| `logcat/ui` | the ImGui views |

### 8.4 Apps and tests

This section says what each app and test folder is.

| Path | Program, or role |
|---|---|
| `apps/integrated-desktop/` | `iv_integrated_desktop`, the desktop app: the scrcpy mirror, the terminal and the logcat viewer in one window |
| `apps/logcat-web/` | `iv_logcat_web`, the web viewer, and its host website in `server/` |
| `apps/logcat-webview/` | `iv_client`, the app in WebAssembly for the TypeScript SDK |
| `apps/logcat-engine/` | `iv_logcat_host`, the program that holds one engine |
| `apps/cli/` | `iv_cli`, the command-line tool |
| `apps/ui-gallery/` | `iv_ui_gallery`, every component of the UI kit |
| `apps/common/` | what the window apps share: the bundled fonts, the captures volume, pruning old captures, tasks that answer on the window's thread |
| `apps/vscode/` | the VSCode extension |
| `tests/<module>/` | unit tests, one executable for each module |
| `tests/integration/` | the engine on its own thread, with the real pool and files, alone and under the app |
| `tests/boundaries/` | code that must fail to compile |
| `tests/data/` | small sample logs, and the golden frames of the host program |
