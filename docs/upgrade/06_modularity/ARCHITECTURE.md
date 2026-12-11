# Phase 6: modularity and layering — architecture

**Status:** draft, awaiting review. This is the target picture, not the
design of a step: each step gets its own DESIGN.md, as
[../AGENT.md](../AGENT.md) says.

## 1. Summary

The module graph is already layered and without cycles, and
[tests/boundaries](../../../tests/boundaries) keeps it so. The engine sits
behind a message API (`post`/`drain`), and the app is MVU with its effects as
data. What is coupled is inside a few places: `Run` in the engine, the paths
that mean different things by their prefix, and the two file abstractions
side by side. This phase fixes those, and adds a presenter layer so that a
VSCode extension draws the UI while the C++ app decides it.

### 1.1 As-is / to-be

| # | Area | As-is | To-be | Reason |
|---|---|---|---|---|
| 1 | Engine: `Run` | One class, 51 fields: loading, caches, the capture's tail, rechecks, panels and fetches. 15 `on(...)` handlers | `Run` only wires `FileCaches` (one `FileCache` per file), `LoadPipeline`, `BlockList`, `Recheck` and `PanelSet` | One reason to change per class. Each part can be read and tested alone |
| 2 | Engine: cache or not | `useCache` and `m_usesCaches` branch the load into two paths | No cache is the `Text` state of each file, which a file with no store starts in | One path to read, trace and test |
| 3 | Engine: a file's cache state | Flags: `writes`, and `writer == nullptr` meaning "a write is under way" | An explicit `std::variant<Unchecked, Sealed, Idle, Writing, Following, Text>` | The states and their transitions are in the types, not in a moved-from pointer |
| 4 | Filter rules | `FilterEvaluator` in core, and `BlockProcessor::excludeByLevels` in the engine, called from 3 places | Core's static `FilterEvaluator::mayPass(filters, BlockSummary)`. The codec only makes the summary | One owner of which lines pass. The cache format does not know what the filters need |
| 5 | Devices | `Session` owns `DeviceFeed` and the ingest thread. `RetryDevices`, `DeviceList` and `StartStream` are engine messages | A device service beside the engine writes the capture. The engine opens it as a growing file | The log engine only queries logs. A host that has no devices gives none |
| 6 | File references | A bare `std::filesystem::path`, whose meaning depends on its prefix: the capture folder, the host's folder, `/download/`. Routed in 4 places | `FileRef{volume, path}`. One registry of volumes routes it | One routing point, and no prefix checks |
| 7 | Explorer roots | `roots`, plus `pastStreaming` and `hostFiles` handled apart in `ExplorerUpdate` and `ExplorerRows` | A list of volumes, each with capabilities: list, open, delete, save, permanent, label | The explorer treats every root one way. A new kind of root adds no branch |
| 8 | `Host` | 9 methods, with defaults that say "cannot", and `canOpenFolders`/`canSave` flags | The file methods move to volumes. `Host` keeps picking files, naming a save, and the clipboard | No fake implementations: a capability is data |
| 9 | File ports | `FileSystem`, `TempFileStore` (a `FileSystem` whose `list`/`remove` fail by default), `CacheStore`, `RoutedFileSystem`, `VirtualFileSystem`, `RemoteHostFiles`, `PickedFiles` | Engine side: `FileSystem` and `CacheStore`. App side: `Volume`. Each platform gives volumes | Two small abstractions, each with one user |
| 10 | App wiring | The `WebApp` constructor picks local or remote engine, and transport or none, with nested ternaries. `WebHost` takes 10 parameters, with nullable pairs that must agree | A `Topology` value chosen once, and wiring for each topology | The app's mode is explicit and in one place |
| 11 | Drawing | `logcat/ui` reads `AppState` directly, every frame | A new `logcat/presenter` makes a view-model per panel. ImGui and TS draw from them | One path for every frontend. The C++ UI policy is reused |
| 12 | Frontends | Desktop (ImGui), web (WASM + ImGui) | And VSCode: the extension host runs the app and engine in WASM, the webview draws in TS | A small webview, and no second copy of the UI policy |
| 13 | `iv_ui_table` | Named UI, but has no UI code: the app uses it for scrolling and selection | Renamed `iv_table_model` | The name says which layer it is in |
| 14 | Layer checks | The app cannot include the engine, nor core the engine | Also: the presenter cannot include ImGui, nor the engine adb. A build of the app without ImGui, and an engine-only WASM target | Each layer is verified on its own |

### 1.2 What does not change

| Kept | Reason |
|---|---|
| Two panels and three layers in the API | No third panel is planned. Generic views wait until one is |
| PIMPL only where it is now (`ThreadedEngine`) | All modules are static libraries of one build: there is no ABI to protect. The wire is the ABI boundary |
| The shape of the engine API | It is the contract of the remote engine, and of the VSCode extension. Its files become `FileRef`s in step 2, and `logcat.fbs` with them |
| The folder layout under `modules/` | It already follows the layers. Moving files does not untie `Run` |
| The pattern stages in core (`LiteralMatcher`, `PatternPlan`, `MessagePatterns`, `RowPatterns`) | They are already in one module, behind `FilterEvaluator` |

### 1.3 Philosophy

- A class has one reason to change.
- A state is a type, not a flag.
- One owner per rule.
- No mode where a state will do.
- A file is named by its volume and its path, never by a prefix.
- A capability is data, not a default method that fails.
- The engine queries logs; it does not manage devices.
- The app decides; the frontends draw.
- The wire is the only boundary between processes.
- A layer is checked by the build, not by review.

## 2. Current blocks

Red: where the coupling is. Arrows: what links what, as in the CMake files.

```mermaid
flowchart TB
    subgraph Apps["apps/"]
        Desktop["desktop<br/>DesktopHost"]
        Web["web<br/>WebApp, WebHost"]
        Cli["cli"]
        Common["common"]
    end

    subgraph UI["UI"]
        LUI["logcat/ui<br/>reads AppState"]
        Kit["ui-kit"]
        Win["ui-window"]
    end

    subgraph AppState["App state"]
        LApp["logcat/app<br/>AppUpdate, Host, Explorer"]
        Mvu["mvu"]
        Table["ui-table<br/>(no UI code)"]
    end

    subgraph EngineLayer["Engine"]
        Api["logcat/api<br/>Request, Event, 2 panels"]
        Eng["logcat/engine<br/>Session, Run"]
        Core["logcat/core<br/>parse, FilterEvaluator"]
        Wire["logcat/wire"]
        BLocal["bridge/local"]
        BRpc["bridge/rpc"]
        HostEng["host<br/>HostEngine, VirtualFileSystem"]
    end

    subgraph Platform["Platform"]
        Ports["ports<br/>FileSystem, TempFileStore,<br/>CacheStore, DeviceService"]
        Plat["platform<br/>Disk/Opfs stores, Routed,<br/>RemoteHostFiles, PickedFiles"]
        Device["device"]
        Adb["adb"]
        Base["base"]
    end

    Desktop --> Common & LUI & Win & BLocal & Device
    Web --> Common & LUI & Win & BLocal & BRpc & Device
    Cli --> BLocal & Device & Plat
    Common --> LApp & Kit & Plat
    LUI --> LApp & Kit
    Kit --> Table
    LApp --> Api & Core & Mvu & Table
    BLocal --> Eng
    BRpc --> Wire & Ports
    HostEng --> BLocal & Wire & Plat
    Eng --> Api & Core & Ports
    Wire --> Api
    Api --> Core & Ports
    Core --> Base
    Plat --> Ports & Adb
    Device --> Adb & Ports
    Ports --> Base

    classDef hot fill:#f8d7da,stroke:#b02a37,color:#000
    class Eng,LApp,Web,Plat hot
```

What is red, and why:

- **logcat/engine**: `Run` holds every concern of a load, and `Session` holds the devices.
- **logcat/app**: the explorer and `Host` route files by their path's prefix.
- **apps/web**: the wiring is an implicit state machine of local or remote, and transport or none.
- **platform**: seven file abstractions, some sharing one interface with methods that fail.

### 2.1 Inside the engine, now

```mermaid
flowchart LR
    TE["ThreadedEngine"] --> S["Session"]
    S --> DF["DeviceFeed"]
    S --> IT["IngestThread"]
    S --> R["Run<br/>51 fields"]
    R --> PS["PlanSource"]
    R --> CF["CacheFolders"]
    R --> CW["CacheWriter"]
    R --> JW["JournalWatcher"]
    R --> BR["BlockRereader"]
    R --> P["PanelState x2"]
    R --> T["RunTasks"]
    T --> BP["BlockProcessor<br/>excludeByLevels"]
    BP --> FE["FilterEvaluator"]
    R -.->|"also calls"| BP

    classDef hot fill:#f8d7da,stroke:#b02a37,color:#000
    class R,S,BP hot
```

## 3. Future blocks

Green: new. Yellow: changed.

```mermaid
flowchart TB
    subgraph Frontends["Frontends: draw only"]
        Desktop["desktop<br/>ImGui"]
        Web["web<br/>WASM + ImGui"]
        VSC["VSCode webview<br/>TS"]
    end

    subgraph Pres["Presenter"]
        Presenter["logcat/presenter<br/>view-model per panel,<br/>intents in"]
    end

    subgraph AppState["App state: decides"]
        LApp["logcat/app<br/>AppUpdate, small Host"]
        Vol["volumes<br/>FileRef, capabilities"]
        Mvu["mvu"]
        TM["table-model"]
    end

    subgraph EngineLayer["Engine: queries logs"]
        Api["logcat/api"]
        Eng["logcat/engine<br/>Run = parts"]
        Core["logcat/core<br/>FilterEvaluator.mayPass"]
        Wire["logcat/wire"]
        Bridges["bridge/local, bridge/rpc"]
    end

    subgraph Services["Beside the engine"]
        DevSvc["device service<br/>writes captures"]
    end

    subgraph Platform["Platform: backs ports and volumes"]
        Ports["ports<br/>FileSystem, CacheStore"]
        Plat["platform<br/>desktop, browser, Node"]
        Adb["adb"]
    end

    Desktop & Web & VSC --> Presenter
    Presenter --> LApp
    LApp --> Vol & Mvu & TM & Api
    LApp --> Bridges
    Bridges --> Eng & Wire
    Eng --> Core & Ports
    Vol --> Plat
    DevSvc --> Adb & Ports
    Plat --> Ports

    classDef new fill:#d1e7dd,stroke:#146c43,color:#000
    classDef changed fill:#fff3cd,stroke:#997404,color:#000
    class Presenter,Vol,VSC,DevSvc new
    class Eng,Core,LApp,TM,Plat changed
```

### 3.1 Inside the engine, then

Step 1 built this: see [01_run_split/DESIGN.md](01_run_split/DESIGN.md).
Step 3 added `mayPass`: see [03_may_pass/DESIGN.md](03_may_pass/DESIGN.md).

```mermaid
flowchart LR
    TE["ThreadedEngine"] --> S["Session"]
    S --> R["Run<br/>wires the parts"]
    R --> FC["FileCaches<br/>one FileCache per file"]
    R --> LP["LoadPipeline<br/>read, parse, write, in order<br/>CaptureTail"]
    R --> BL["BlockList"]
    R --> RC["Recheck"]
    R --> PS["PanelSet"]
    LP --> FC
    RC --> BL
    RC --> PS
    PS --> BL
    LP --> BP["BlockProcessor"]
    RC --> BP
    BP --> FE["FilterEvaluator<br/>mayPass(BlockSummary)"]
    FC --> Codec["BlockCodec<br/>makes BlockSummary"]

    classDef new fill:#d1e7dd,stroke:#146c43,color:#000
    class LP,FC,BL,RC,PS new
```

The cache state of one file:

```mermaid
stateDiagram-v2
    [*] --> Unchecked: there is a store
    [*] --> Text: no store
    Unchecked --> Sealed: whole cache found
    Unchecked --> Idle: none or part, lock taken
    Unchecked --> Following: another engine writes it
    Unchecked --> Text: cannot be kept
    Idle --> Writing: block ready
    Writing --> Idle: block written
    Writing --> Sealed: last block written
    Writing --> Text: write failed
    Idle --> Sealed: end of file
    Following --> Idle: writer gone, lock taken
    Following --> Sealed: writer sealed it
```

## 4. VSCode

The app and the engine are the C++ ones, built to WASM without ImGui. They run
in the extension host, where Node gives threads and `SharedArrayBuffer`
without cross-origin isolation. The webview only draws.

```mermaid
flowchart LR
    subgraph Webview["Webview (TS)"]
        Draw["draws view-models"]
    end
    subgraph ExtHost["Extension host (Node)"]
        Wasm["WASM<br/>presenter + app + engine"]
        Cmds["TS: runs Cmds<br/>showOpenDialog, workspace.fs,<br/>env.clipboard"]
        NodeFs["TS: Node volumes<br/>and FileSystem"]
    end
    Draw -->|"intents"| Wasm
    Wasm -->|"view-models"| Draw
    Wasm -->|"Cmd"| Cmds
    Cmds -->|"AppMsg"| Wasm
    Wasm <-->|"read files"| NodeFs
```

Instead of a WASM engine, the extension may talk to a native `HostEngine`
over the wire that exists now.

## 5. Order of work

| Step | What | Depends on |
|---|---|---|
| 1 | Split `Run`, and make each file's cache state a variant (rows 1-3) | — |
| 2 | `Volume` and `FileRef`: explorer roots, `Host`, file ports, web wiring (rows 6-10) | — |
| 3 | `BlockSummary` and `mayPass` in core (row 4) | 1 |
| 4 | Devices out of the engine (row 5) | 1 |
| 5 | `logcat/presenter`, and `logcat/ui` drawing from it (row 11) | 2 |
| 6 | VSCode extension (row 12) | 5 |
| — | Rename `ui-table`, and the new layer checks (rows 13-14) | with the step that touches them |

## 6. Open questions

- The size of the WASM of app, core and engine without ImGui. Not measured yet.
- Whether a VSCode webview can be cross-origin isolated. If it can, everything
  may run in the webview, without the hop to the extension host.
- Step 4 answered whether a capture keeps its own request: it is an
  `OpenFiles` of a file that grows. See
  [04_devices/DESIGN.md](04_devices/DESIGN.md).
