# Phase 6, step 7: the app client and the TypeScript SDK — design

**Status:** built, not committed. §12 has what was measured, and where the
code differs from the first proposal.

Step 7 of [../ARCHITECTURE.md §5](../ARCHITECTURE.md#5-order-of-work). It takes
the place of the presenter that step 7 first planned.

**The goal:** VSCode gets a UI of its own, written in TypeScript, on the app
logic that exists. The app is compiled to WASM without ImGui, and reaches the
engine through `RpcBridge`. A TypeScript SDK holds it, and starts the engine
program. A web page with a native UI can use the same later.

The ImGui screens do not change, and the VSCode screens are step 8, so there is
no mockup. The code below is pseudocode: it fixes names and shapes.

## 1. Summary

### 1.1 Why

| | As-is | To-be |
|---|---|---|
| App logic | Used only by apps that draw with ImGui | Also compiled to a WASM module with no drawing library |
| Highlighting, level colors | In `logcat/ui` | In `logcat/app` |
| TypeScript to app | Nothing | The **view bridge**: intents in, state out, as FlatBuffers |
| App to engine, in VSCode | Nothing | `RpcBridge` and `RemoteStreamer`, which exist |
| SDKs | Python | Python and TypeScript |
| Scroll and selection for another UI | Inside the ImGui table widget | `TableControl`, in C++ |
| Web build | Needs threads, so cross-origin isolation | A second preset without threads, ImGui, SDL or fonts |

There are two links, not to be confused:

| Link | Between | Carries |
|---|---|---|
| View bridge (new) | TypeScript UI and the WASM app, in one page | `view.fbs`: intents and state |
| RPC bridge (exists) | The WASM app and `iv_engine`, across processes | `logcat.fbs`, `stream.fbs` |

### 1.2 Philosophy

- TypeScript draws and takes input; C++ decides.
- No pattern is matched in TypeScript.
- No scroll or selection arithmetic in TypeScript.
- An intent is what a user can do, and nothing else.
- State is sent in sections, and only those that changed.
- Text crosses as UTF-8 bytes, and spans count bytes.
- The client has no thread and never waits.
- The client knows no VSCode: it asks a host for what it needs.
- Words, layout, icons and shortcuts are the UI's.

## 2. High-level design

### 2.1 Blocks

```mermaid
flowchart LR
    subgraph Webview["Webview, or a web page"]
        TsUi["TS UI<br/>step 8"]
        Web["SDK: ivlogcat/web<br/>Viewer"]
        Client["WASM: logcat/client<br/>AppClient + app<br/>+ RpcBridge"]
    end
    subgraph ExtHost["Extension host, or a server"]
        Node["SDK: ivlogcat/node<br/>Program"]
    end
    subgraph Native["iv_engine"]
        Engine["engine + CaptureService"]
    end

    TsUi <--> Web
    Web <-->|"view.fbs"| Client
    Web <-->|"frames: kind + bytes<br/>postMessage, or a socket"| Node
    Node <-->|"stdin and stdout"| Engine
```

The relay between `Viewer` and `Program` is the caller's: `postMessage` in
VSCode, a socket on a web page. The SDK gives both ends the same two calls.

### 2.2 Opening files

```mermaid
sequenceDiagram
    participant TS as TS UI
    participant C as AppClient
    participant R as Runtime
    participant B as RpcBridge
    participant P as iv_engine

    TS->>C: intent(OpenPaths)
    C->>R: FilesChosen, FilesOpenPressed
    R->>B: post(OpenFiles)
    B->>P: frame, kind 0
    C-->>TS: state(Files)
    P->>B: frame, kind 0, events
    B->>C: wake
    C->>R: step()
    R->>B: post(FetchRows)
    B->>P: frame, kind 0
    P->>B: frame, kind 0, rows
    C->>R: step()
    C-->>TS: state(Files), state(Log)
```

### 2.3 Scrolling

```mermaid
sequenceDiagram
    participant TS as TS UI
    participant C as AppClient
    participant T as TableControl
    participant R as Runtime

    TS->>C: intent(TableScrolled)
    C->>T: apply(rows, gesture)
    T-->>C: RowsReported
    C->>R: ToLog(RowsReported)
    R->>R: update, fetch rows if needed
    C-->>TS: state(Log)
```

The state goes back in the same task, so a scroll costs no extra frame. Rows
not held yet are placeholders until the fetch returns, as now.

## 3. Shared logic that moves

| What | From | To |
|---|---|---|
| `Highlighter`, `HighlightPatterns` | `logcat/ui` | `logcat/app/rows` |
| Which patterns a panel highlights | `LogView.cpp`, `SearchPanel.cpp` | `Highlighter::patternsOf` |
| Row style: filter color, or else by level | `RowSource::style` | `logcat/app/rows/RowStyles` |
| `LogColumn` | `logcat/ui` | `logcat/app/rows` |
| Whether a line can be bookmarked | `RowMenu.cpp` | `BookmarkList::choiceFor` |
| `TextSpan`, `RowStyle`, `MarkColor` | `ui-kit` | `table-model`, which the app can include |

`modules/ui-table` is renamed `modules/table-model`, target `iv_table_model`
(row 13 of ARCHITECTURE.md). Include paths and namespaces stay. `logcat/ui`
calls the moved code, so ImGui and TypeScript color a row by one rule.

## 4. The view bridge

### 4.1 Encoding

FlatBuffers, in a new `modules/logcat/client/schema/view.fbs`.

| Choice | Against it |
|---|---|
| **FlatBuffers** | Chosen: already a dependency, makes C++ and TypeScript from one schema, small |
| JSON | Needs a C++ writer or library, has no checked types, and log bytes may not be UTF-8 |
| embind | Adds code to the module, and a call per field |

### 4.2 Intents: TypeScript to app

| Group | Intents | Becomes |
|---|---|---|
| Files | `OpenPaths{paths, arrange}` | `FilesChosen`, then `FilesOpenPressed` unless `arrange` |
| | `FilesBrowse`, `FilesArrange`, `FilesMove`, `FilesRemove`, `FilesOpen`, `FilesCancel`, `FilesClose` | The `FilesMsg` of the same name |
| Filters | `FilterAdd`, `FilterChange`, `FilterRemove`, `FilterMove`, `FilterToggle`, `FiltersToggleAll`, `FiltersApply` | The `FiltersMsg` of the same name |
| Quick filter | `QuickEdit{pid, tid, tag, message}`, `QuickApply`, `QuickClear`, `LevelToggle` | The `FiltersMsg` of the same name |
| Search | `SearchEdit`, `SearchRegex`, `Search`, `SearchClear` | The `SearchMsg` of the same name |
| Tables, with a panel | `TableResized{visibleRows, track}`, `TableScrolled{rows}`, `TablePaged{up}`, `TableToEnd{bottom}`, `ThumbDragged{top}`, `ThumbReleased`, `RowPressed{row, extend}`, `RowDragged{row}`, `RowMenuOpened{row}`, `SelectionStepped{up, extend}` | `TableControl`, then `RowsReported`; a press on a result also `SearchResultPressed` |
| | `CopySelection`, `BookmarkRow{row}` | `RowsCopyPressed`, `BookmarkAdded` with the row held |
| Bookmarks | `BookmarkPress`, `BookmarkRemove` | The `BookmarksMsg` of the same name |
| Stream | `DeviceChoose`, `StreamStart`, `StreamStop`, `DevicesRetry`, `StreamPause`, `StreamResume`, `StreamSave` | The `StreamMsg` of the same name; `SavePressed` |

Engine events, file listings and save results are not intents, so TypeScript
cannot send them.

The wait for a pause in typing before `QuickApply` is the UI's.

### 4.3 State: app to TypeScript

| Section | Holds |
|---|---|
| `Files` | Open and ordering paths, phase, cache check, lines loaded, load bar, problems |
| `Filters` | Items, quick filter, rejected and color errors, whether Apply does anything |
| `Log` | Row count, following, selection, thumb, held rows, row menu, selected line, lines checked |
| `Search` | The field, regex, refusal, phase, counts, and a table as in `Log` |
| `Stream` | Devices, chosen one, phase, file, counts, errors, whether Start does anything |
| `Bookmarks` | Line number, tag, message, hidden |
| `Notices` | How the last copy and save went |

- A section is sent whole. After each step every section is encoded, and one
  whose bytes are the same as last time is not sent.
- Flags that the app works out, such as `StreamUpdate::canStart`, are sent, so
  that TypeScript does not work them out again.
- A table sends the rows the app holds, which is what is in view and some
  around it. There is no call to ask for rows.
- A cell is its bytes and its highlighted spans. TypeScript cuts the bytes at
  the spans and then decodes each part, so offsets never need converting.
- A color is the number of a mark color; the UI maps it to its theme.

### 4.4 `TableControl`

It does for a remote UI what `VirtualTable` and `RowTable` do for ImGui, with
the same `TableScroll` and `TableSelect`. It keeps one thing per table that the
app does not: how many rows fit, and the scrollbar's track.

### 4.5 What the client asks of its host

```ts
// What a Viewer is given. The extension, or a web page, implements it.
export interface ViewerHost {
  send(kind: FrameKind, bytes: Uint8Array): void;  // on to the program
  chooseFiles(): Promise<string[]>;
  chooseSaveFile(suggestedName: string): Promise<string | undefined>;
  copyFile(source: string, destination: string): Promise<number>;  // bytes
  setClipboard(text: string): void;
}

export class Viewer {
  static create(wasm: WasmSource, host: ViewerHost,
                options: { streams: boolean }): Promise<Viewer>;
  send(intent: Intent): void;
  // Replays the newest of each section. Returns what takes the listener away.
  onState(listener: (section: Section) => void): () => void;
  received(kind: FrameKind, bytes: Uint8Array): void;  // from the program
  closed(why: string): void;                           // the program is gone
  dispose(): void;
}
```

`Intent` and `Section` are the types that `flatc` makes from `view.fbs`: the
object classes (`OpenPathsT` and so on) for intents, and the readers, which
copy nothing, for sections. No `ViewerHost` method may call the viewer before
it returns.

## 5. The TypeScript SDK

`sdk/typescript`, one npm package, `ivlogcat`, with two entry points.

| Entry | Runs in | Holds |
|---|---|---|
| `ivlogcat/web` | A webview or a browser | `Viewer`, the WASM module, the types of `view.fbs` |
| `ivlogcat/node` | The extension host or a server | `Program`, the frame reader and writer, the log records |

```ts
export class Program {
  // Starts iv_engine, with --open-paths, and with --streams if there is a
  // capture folder.
  static start(options?: { captureFolder?: string; cacheFolder?: string;
                           logLevel?: LogLevel;
                           program?: string | string[] }): Program;
  send(kind: FrameKind, bytes: Uint8Array): void;       // only kinds 0 and 3
  onMessage(listener: (kind: FrameKind, bytes: Uint8Array) => void): void;
  onLog(listener: (record: LogRecord) => void): void;   // frames of kind 2
  onClose(listener: (why: string) => void): void;       // with stderr's last lines
  close(): Promise<void>;                               // closes stdin
}
```

- It follows the rules of the pipes of step 6 (§2.5): it always reads stdout
  and stderr, and `send` only queues.
- `Program` does not decode engine messages. It passes them on.
- The package's only runtime dependency is `flatbuffers`, of the version that
  makes the code.
- It opens real paths. Virtual files, which the Python SDK has, are left out
  until a TypeScript host needs them.
- `--open-paths` lets whoever sends intents read any file of the machine. A
  server that serves others must not pass it on.

A web page later uses `ivlogcat/web` as it is, and a server that relays with
`ivlogcat/node`, or with the Python SDK.

## 6. Low-level design

```mermaid
classDiagram
    class AppClient {
        +intent(bytes)
        +received(kind, bytes)
        +closed(why)
        +pump()
    }
    class ClientPort {
        <<interface>>
        +state(bytes)
        +toProgram(kind, bytes)
        +schedulePump()
        +chooseFiles(done)
        +chooseSaveFile(name, done)
        +copyFile(source, destination, done)
        +setClipboard(text)
    }
    class IntentReader {
        +read(bytes)$ optional~Intent~
    }
    class StateWriter {
        +write(SectionKind, AppState, tables) bytes
    }
    class TableControl {
        +apply(RowListState, gesture) Outcome
        +settle(RowListState) optional~RowsReported~
    }
    class Runtime {
        <<mvu>>
    }
    class RpcBridge
    class RemoteStreamer
    class LogcatEffects

    ClientPort <|.. WasmPort
    ClientPort <|.. FakePort
    AppClient ..> ClientPort
    AppClient ..> IntentReader
    AppClient ..> StateWriter
    AppClient *-- "2" TableControl
    AppClient *-- Runtime
    AppClient *-- RpcBridge
    AppClient *-- RemoteStreamer
    AppClient *-- LogcatEffects
```

`AppClient` is portable C++ and is tested natively with a `FakePort`.
`WasmPort`, in `apps/webview`, is the only code that knows Emscripten.

`AppClient` also implements what the effects need, `Host` and `FileDialogs`,
through the port. It adds two volumes with no root, so the app's explorer stays
empty: `FILES`, and `CAPTURES`, which saves by `copyFile`.

## 7. Pseudo code

```cpp
void AppClient::intent(std::span<const std::byte> i_bytes) {
  m_intents.push(i_bytes);
  pump();
}

void AppClient::apply(std::span<const std::byte> i_bytes) {
  const auto intent = IntentReader::read(i_bytes);
  if (!intent) return;  // logged
  on a table gesture:
      outcome = m_tables[panel].apply(rowsOf(panel), gesture)
      dispatch what it gives: RowsReported, SearchResultPressed
  on BookmarkRow:
      if (row = RowList::at(rowsOf(panel), number)) dispatch BookmarkAdded{*row}
  otherwise:
      dispatch the message of §4.2
}

void AppClient::received(FrameKind i_kind, std::span<const std::byte> i_bytes) {
  kind 0: m_engine.received(i_bytes);    // RpcBridge wakes: schedulePump
  kind 3: m_streamer.received(i_bytes);  // RemoteStreamer wakes too
}

void AppClient::pump() {
  if (m_pumping) return;  // an intent sent from within state(): taken below
  do {
    m_runtime.step();
    // One at a time, so that each acts on the state the last one left.
    while (intent = m_intents.pop()) { apply(intent); m_runtime.step(); }
    // As a drawn table does each frame: stay at the end, make a jump asked for.
    for (table : tables)
      if (report = table.settle(rowsOf(table))) { dispatch(*report); m_runtime.step(); }
    for (section : sections) {
      bytes = m_writer.write(section, m_runtime.state(), tables);
      if (bytes != m_sent[section]) { m_sent[section] = bytes; m_port.state(bytes); }
    }
  } while (!m_intents.empty());
}
```

`schedulePump` runs `pump` in a later task, once however many events came.

## 8. The WASM build

- `cmake/Web.cmake` gets `IV_WEB_THREADS`, on by default.
- A preset `webview-release` turns it off, with `IV_BUILD_UI` off.
- `apps/webview` builds `iv_client.js` and `iv_client.wasm`.
- The webview then needs no `SharedArrayBuffer`.
- The size of the `.wasm`, and the time to load it, are written here once
  measured, as they are why a native web UI is wanted.

## 9. Files to change

| Where | What |
|---|---|
| `modules/table-model` | The renamed `ui-table`, and a new `RowStyle.h` with `TextSpan`, `RowStyle`, `MarkColor` |
| `modules/ui-kit` | `Tokens.h` and `TableSource.h` include it |
| `modules/logcat/app` | `rows/Highlighter`, `rows/RowStyles`, `rows/RowCells.h`, `rows/LogColumn.h`, `filters/FilterRules`, `log/EmptyLog`, `BookmarkList::choiceFor`, `RowList::news` |
| `modules/logcat/ui` | Calls the moved code |
| `modules/logcat/client` | New: `AppClient`, `ClientPort`, `IntentReader`, `StateWriter`, `TableControl`, `schema/view.fbs` |
| `apps/webview` | New: `Main.cpp`, `WasmPort`, the JavaScript library |
| `sdk/typescript` | New: `src/web`, `src/node`, `tests`, `package.json`, the build script |
| `cmake`, `CMakePresets.json` | `IV_WEB_THREADS`, `webview-release`, `flatc --ts` |
| `tests` | `logcat/client`; `HighlighterTest` moves to `logcat/app`; a boundary test that the client cannot include ImGui or the engine |
| `docs` | `ARCHITECTURE.md`: rows 11, 12 and 14, §4, §5 |

### 9.1 Order

Each part builds and passes on its own, and can be one commit.

| Part | What |
|---|---|
| A | The rename and the moves of §3 |
| B | Proof: `webview-release` builds the app and `RpcBridge`, and they run under node. Its size is measured |
| C | `logcat/client`, natively, with its tests |
| D | `apps/webview` |
| E | `sdk/typescript` |

B comes before C because everything after it depends on it.

## 10. Verification

| What | How |
|---|---|
| Moved code | `HighlighterTest`, new tests of `RowStyles`; `DesktopUiTest` passes unchanged |
| Table gestures | `TableControlTest`: each gesture, following, jumps, the ends |
| Intents and state | `AppClientTest` with a `FakePort`: bytes in, messages out, only changed sections |
| Client with engine | Through the real `HostProgram` over pipes in memory: open, filter, search, scroll, copy, stream from a fake device |
| Frames in TypeScript | `node --test` against `tests/data/host/frames.hex` |
| SDK whole | `node --test`: `Program` and `Viewer` joined in one process, open a file, read its rows |
| Builds | `macos-debug`, `macos-release`, `web-release`, `webview-release`, clang-tidy, `tsc`. Sanitizers when the step is done |

**By hand, by you:** in step 8, in VSCode. This step has no screen.

## 11. Risks and open points

| What | Note |
|---|---|
| Building without threads | Works: RE2 and Abseil build and run |
| Windows paths | WASM's `std::filesystem` does not split on `\`. The SDK sends paths with `/`, and the program writes capture paths so. Not tried on Windows |
| Filter rules | Moved to `filters/FilterRules`; the dialog and the client use them |
| Past captures and caches | The program lists and deletes none (step 6, §7.9). VSCode needs a command for it, later |
| npm `flatbuffers` | `flatc` is 25.12.19, which npm does not have. Pinned to 25.9.23: its TypeScript differs only for a table over 32 KB |

**Left for step 8:** the screens, the relay over `postMessage`, the webview's
content security policy for WASM, what `ViewerHost` calls in VSCode, and one
package per platform.

## 12. As built

### 12.1 Measured

On an Apple silicon Mac, node 24, `webview-release` (`MinSizeRel`).

| What | Value |
|---|---|
| `iv_client.wasm` | 902 KB; 384 KB gzip, 296 KB brotli |
| `iv_client.js` | 17 KB; 6 KB gzip |
| `Viewer.create`, bytes in hand | 6 ms the first time, 2 ms after |
| One scroll, `Viewer.send` | median 0.6 ms, p95 1.1 ms, worst 3.1 ms |
| One step for rows that arrived | worst 1.8 ms |

The steps were measured with a file of 200,000 lines, 100 rows in view (300
held), and a listener that decodes every cell.

So the app runs **on the webview's main thread**: a step is well inside a
16 ms frame, and a worker would add a copy and a `postMessage` to every intent
and state. Not measured in VSCode itself; step 8 does.

### 12.2 Differences from the proposal

| What | Built |
|---|---|
| `StateWriter::write` | A member, not static: it keeps a `Highlighter` for each panel |
| Intents | `ThumbReleased`, `RowDragged` and `RowMenuOpened` added |
| `Program.start` | `captureFolder` instead of `streams`, as `iv_engine --streams` needs it. `cacheFolder` is optional: it is for virtual files, which the SDK has none of |
| Generated TypeScript | The CMake build of `webview-release` makes it; `scripts/build.mjs` takes it, with the module, into the package |
| Packaging | The program is not in the package yet: `program`, or `IV_ENGINE_PROGRAM`. Per platform in step 8 |

### 12.3 Using the package

```sh
cd sdk/typescript
npm install
npm run build     # the webview-release build, then tsc
npm test          # takes the program of the macos-release build
```

The tests are not in `ctest`, as they need `npm install`.
