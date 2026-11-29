# Integrated Viewer: high-level architecture

Status: draft for review. Phase 1 covers the Logcat Viewer's structure, with the log engine separated from the UI.

## 1. Goals and constraints

- A log engine with no UI dependency, usable from any front end.
- Desktop (Windows, macOS) first. Web (WASM) second.
- Open 10 GB of logs split into files of about 100 MB.
- Stream live logs from a device over ADB.
- Parse `threadtime` lines, and cope with lines that are not `threadtime`.
- Use far less RAM than the current web app.

## 2. Layers

Code is grouped by feature, then by layer. Logcat has its own layers, and code that other features will need sits beside it.

```
  apps/*           create and wire everything
    |
  logcat/ui        view(model): draws, emits Msg              --> ui-kit
    |
  logcat/app       Elm: Model, Msg, update, Cmd. No ImGui.
    |
  logcat/engine    sessions, indexing, views, scheduling      --> logcat/core, ports

  logcat/core      parsing, filters, line sets
  ports            interfaces: files, spool, executor, devices
  device           implements the device interface            --> ports, adb
  platform         implements OS interfaces and adb transport --> ports, adb
  adb              ADB protocol
  base             small utilities, usable by every module
```

Each module is its own CMake library, so the build helps enforce the dependency rules. Every library may also use `iv_base` and the standard library.

| Library | May depend on | Must not contain |
|---|---|---|
| `iv_base` | standard library only | feature-specific code |
| `iv_ports` | nothing else | implementations |
| `iv_logcat_core` | regex library | I/O, threads, UI |
| `iv_logcat_engine` | `iv_logcat_core`, `iv_ports` | UI, OS calls |
| `iv_logcat_app` | `iv_logcat_engine` public API | ImGui, OS calls |
| `iv_logcat_ui` | `iv_logcat_app`, `iv_ui_kit`, Dear ImGui | log processing |
| `iv_ui_kit` | Dear ImGui | anything logcat-specific |
| `iv_adb` | nothing else; defines the transport interface it needs | anything feature-specific, OS calls |
| `iv_device` | `iv_ports`, `iv_adb` | anything feature-specific, OS calls |
| `iv_platform` | `iv_ports`, `iv_adb`, OS | anything feature-specific, UI |

- Features depend on `ports`, never on `platform`. `platform` depends on no feature.
- `iv_adb` speaks the ADB protocol. `iv_platform` supplies its socket transport.
- `iv_device` provides device tracking and streams over `iv_adb`. Logcat uses it now; shell and scrcpy can later.
- A new UI toolkit can reuse everything from `iv_logcat_app` down, or only the engine if it does not want the Elm layer.
- The command-line tool uses the engine directly, which also proves the separation.

## 3. Engine

### 3.1 Public API

The engine takes commands and returns events. No call blocks the UI thread.

```cpp
namespace iv::logcat {
using Command = std::variant<OpenFiles, StartStream, StopStream, CloseSession,
                             CreateView, SetViewSpec, FetchRows, Search,
                             Export, CloseView>;

using Event = std::variant<DeviceList, StreamState, IndexProgress, ViewChanged,
                           RowsReady, SearchProgress, ExportDone, EngineError>;

class Engine {
 public:
  Engine(const Ports i_ports, std::function<void()> i_wake);  // wake: "events are waiting"
  void post(Command i_command);                               // thread-safe
  std::vector<Event> drain();                                 // called by the UI thread
  void shutdown();                                            // stops streams, joins threads
};
}  // namespace iv::logcat
```

- Events carry values (snapshots), never references into engine memory.
- A **view** is a filtered window onto a session, with its own filters. The full log screen and a compact panel can share one session with two views.
- Every request carries a generation number, so stale results are dropped after a filter change or a fast scroll.
- The UI asks only for the rows it shows (plus a margin) and receives them in `RowsReady`.

### 3.2 Storage and indexing

A session is an ordered list of **segments**. A file is one segment (a very large file is split into several). A live stream is written to disk in 100 MB spool segments. Files and streams then share one code path.

- **Raw bytes stay on disk**, memory-mapped on desktop.
- **No per-line objects.** The index stores the offset of every 64th line. Finding any line means jumping to the nearest offset and scanning forward at most 63 lines.
- **Fields are parsed on demand**, during scans and for visible rows.
- **`LineId`** is `(segment, line within segment)` in 64 bits. Segments can then be indexed in parallel, and ids never change as the stream grows.
- The global line number shown in the UI becomes available once all earlier segments are indexed.
- A configurable disk cap drops the oldest spool segments during long captures.

### 3.3 Parsing

- The format is detected per segment from its first lines.
- Parsers return views into the raw bytes, without allocating: time, PID, TID, level, tag, message.
- A line that does not parse is kept as a raw line: the whole text is the message and the other fields are empty.
- `threadtime` has no year, so the engine does not sort lines by time. It keeps segment order, then file order.

### 3.4 Filters

```cpp
enum FilterKind : uint8_t {
  FILTER_KIND_POSITIVE = 0,
  FILTER_KIND_NEGATIVE,
  FILTER_KIND_COLOR,
  FILTER_KIND_MAX,
};

struct Predicate {  // all conditions that are set must match
  LevelMask levels;
  std::optional<uint32_t> pid;
  std::optional<uint32_t> tid;
  std::optional<TextMatch> tag;      // substring or regex, case option
  std::optional<TextMatch> message;
};

struct Filter {
  FilterId id;
  FilterKind kind = FILTER_KIND_POSITIVE;
  bool enabled = true;
  Predicate when;
  std::optional<Style> style;  // positive (optional) and color filters
};
```

Evaluation, for enabled filters only:

1. A line matching any negative filter is removed.
2. If there are positive filters, the line must match one. They are tried in order and the first match supplies the color.
3. The first matching color filter overrides that color. Color filters never change visibility.
4. The column quick filters (PID, TID, tag, message) narrow the result further.

A condition on an empty field does not match.

**Visibility and color are computed separately.**

- Visibility is a set operation: `((P1 ∪ P2 ∪ …) − (N1 ∪ N2 ∪ …)) ∩ quick`, where the positive union means all lines if there are no positive filters.
- Each predicate's matches are cached as a bitmap, one bit per line, per segment.
- Color is computed only for the rows being displayed.

As a result:

| User action | Work needed |
|---|---|
| Enable or disable a filter already scanned | Combine bitmaps; no rescan |
| Reorder filters, or change a color | Redraw visible rows only |
| Add or edit a predicate | Scan for that predicate only |

A scan evaluates all uncached predicates in one pass, one task per segment. Matches appear progressively, starting with the segments nearest the current position. The bitmap cache has a size limit and evicts the least recently used entries.

**Search** reuses the same machinery: it is one more predicate, applied to the visible lines, with next and previous navigation.

### 3.5 Concurrency

| Thread | Role |
|---|---|
| UI | Runs the app loop. Only posts commands and drains events. |
| Engine coordinator | Sole owner of session and view state. Processes commands in order. |
| Worker pool | Indexes and scans segments. Returns results to the coordinator. |
| Ingest (per stream) | Reads ADB bytes, appends to the spool, reports new lines in batches. |

Workers read immutable data, so scanning needs no locks on log bytes. Scans are cancellable (`std::stop_token`). Threading sits behind an `Executor` interface, so tests can run everything on one thread.

### 3.6 Ports

The engine reaches the outside world only through interfaces in `ports`:

```cpp
struct Ports {
  ports::FileSystem& files;  // opens a ByteSource
  ports::SpoolStore& spool;
  ports::DeviceService& devices;
  ports::Executor& executor;
};
```

| Interface | Desktop | Web (later) |
|---|---|---|
| `FileSystem`, `ByteSource` | `platform`: memory-mapped files | browser file read in a worker |
| `SpoolStore` | `platform`: temporary files | bounded memory buffer |
| `DeviceService` | `device`: ADB server on `localhost:5037` | WebUSB or WebSocket bridge |
| `Executor` | `platform`: thread pool | pthreads (Web Workers) |

On desktop, I propose speaking the ADB server's socket protocol instead of parsing the output of an `adb` child process. It gives device tracking directly and can later serve the shell and scrcpy features. It still needs `adb` installed to start the server.

## 4. App layer (Elm Architecture)

```cpp
class Update {  // Update.h, in iv_logcat_app
 public:
  static std::pair<Model, std::vector<Cmd>> apply(Model i_model, const Msg& i_msg);
};

class LogView {  // LogView.h, in iv_logcat_ui
 public:
  static void draw(const Model& i_model, const Dispatch& i_dispatch);
};
```

- **The Model holds UI state only:** filters, selection, bookmarks, scroll anchor, the latest row snapshot, progress and device status. The log itself stays in the engine, so updating the Model stays cheap.
- **Cmd** describes an effect. A small runtime executes it, usually by posting an engine command.
- **Engine events become Msg values**, so `Update::apply` is the only place state changes and can be tested without a window or a device.
- Short-lived widget state (cursor position, column widths during a drag) may stay inside ImGui.
- The scroll position is anchored to a `LineId`, so the selected line stays put when filters change.
- Bookmarks live here and keep a copy of the line text, so they survive spool eviction.

Loop:

```
wait for input or engine wake
turn both into Msg values -> update -> run Cmds
draw the frame
```

The app redraws only when something happens, with a few extra frames for ImGui to settle. Streaming wake-ups are limited to about 30 per second.

## 5. UI layer notes (Dear ImGui)

- **Custom virtual scrolling is required.** ImGui scroll positions are `float`, which loses precision long before tens of millions of rows. The table draws only a window of rows and drives its own scrollbar with a 64-bit row index.
- Proposed backend: SDL3 with OpenGL 3 on desktop and WebGL 2 on web, sharing one renderer. OpenGL is deprecated on macOS, so a Metal backend may be needed later.
- The log panel is a self-contained component, ready for the integrated layout with shell and scrcpy.
- The virtual table and theme live in `ui-kit`, since they are not specific to logcat.
- The time column is wide enough to show the full timestamp.

## 6. Bootstrap and dependency wiring

Modules receive their dependencies through constructors. Each app has a set of factories that create the objects, and its `Main.cpp` owns them. There is no service locator and no DI framework.

### 6.1 Rules

1. `Provider<T>::create(...)` is a factory. It takes dependencies as parameters and returns a `std::unique_ptr<T>`.
2. Only code under `apps/` includes `Provider.h`.
3. Code under `modules/` never includes it. Modules take what they need as constructor parameters.
4. `tests/` and `bench/` construct modules directly, passing fakes or the objects being measured.
5. Services are never singletons. STYLE.md's singleton rule applies only where a global variable would otherwise be needed, and such cases are kept to a minimum.

A service locator inside modules was rejected: it hides what a module needs and makes the logic hard to trace.

### 6.2 Providers

```cpp
// apps/desktop/Provider.h: the dependency map
template <class T>
class Provider {
  static_assert(false, "no provider for this type");
};

template <>
class Provider<ports::FileSystem> {
 public:
  static std::unique_ptr<ports::FileSystem> create();
};

template <>
class Provider<ports::DeviceService> {
 public:
  static std::unique_ptr<ports::DeviceService> create(adb::Client& i_adb,
                                                      ports::Executor& i_executor);
};

template <>
class Provider<logcat::Engine> {
 public:
  static std::unique_ptr<logcat::Engine> create(const logcat::Ports i_ports,
                                                std::function<void()> i_wake);
};
// ...one specialization per service
```

`Provider.cpp` defines each `create`, so concrete types and OS headers stay out of the header.

| Mistake | Result |
|---|---|
| No provider for a type | compile error |
| Wrong or missing dependency | compile error |
| `create` declared but not defined | link error |

The `static_assert` has been checked with Apple Clang 17 and Emscripten 6.0.6, not yet with MSVC.

One set per target:

```
apps/desktop/  Main.cpp  Provider.h  Provider.cpp  ProviderMacos.cpp  ProviderWindows.cpp
apps/web/      Main.cpp  Provider.h  Provider.cpp
apps/cli/      Main.cpp  Provider.h  Provider.cpp
```

On desktop, `Provider.cpp` holds what macOS and Windows share, and the OS files hold what differs. CMake selects the file, so no `#ifdef` is needed.

### 6.3 Startup and shutdown

```cpp
// apps/desktop/Main.cpp (namespace qualifiers shortened)
int main(const int argc, const char* const argv[]) {
  // 1. Configuration
  const Config config = ConfigParser::parse(argc, argv);

  // 2. Platform services
  const auto files = Provider<ports::FileSystem>::create();
  const auto spool = Provider<ports::SpoolStore>::create(config);
  const auto executor = Provider<ports::Executor>::create();

  // 3. Window and renderer
  const auto window = Provider<Window>::create(config);

  // 4. Shared services
  const auto adb = Provider<adb::Client>::create();
  const auto devices = Provider<ports::DeviceService>::create(*adb, *executor);

  // 5. Features
  const auto engine = Provider<logcat::Engine>::create(
      logcat::Ports{*files, *spool, *devices, *executor}, window->waker());
  logcat::Runtime runtime(*engine);

  // 6. Run, then shut down
  while (window->frame(runtime)) {
  }
  engine->shutdown();
}  // objects are destroyed in reverse order
```

- Services are created through providers. Plain objects, such as `Config` and the Elm runtime, are constructed directly.
- Anything that owns threads has an explicit `shutdown()`, called in a visible order. Destructors are a backstop, not the shutdown mechanism.
- A missing `adb` does not stop startup. File viewing still works and the device list shows the error.
- Startup never blocks the UI on `adb`.
- **Web:** `main` returns while the loop continues through callbacks, so the objects live in a heap-allocated app struct, and nothing may rely on a destructor to save data. Struct members must be declared in dependency order, which the compiler does not fully check.

### 6.4 Ownership

| Meaning | Type |
|---|---|
| Creating and handing over ownership | `std::unique_ptr<T>` |
| Using something owned elsewhere | `T&` |
| Same, but it may be absent | `T*` |
| Lifetime really shared, such as data that workers still read | `std::shared_ptr<T>`, rarely |

### 6.5 Error handling

| Situation | Use | Examples |
|---|---|---|
| Failure that is expected and the caller should handle | `std::expected<T, base::Error>` | file not found, read error, invalid regex |
| Failure that cannot reasonably be recovered locally | let the exception propagate | out of memory |
| A bug in our code | `assert`, then fix it | index out of range |

- A log line that does not parse is not an error. It becomes a raw line (3.3).
- Check a `std::expected` before using `*` or `->`: on an error they are undefined behaviour. `.value()` throws instead.
- `std::expected` does not catch exceptions. Code that must turn one into an error value catches it explicitly.
- **No exception may leave `main` or a thread's function.** `main` catches everything. Once the engine has worker threads, each task catches its own exceptions and reports an `EngineError` event, because an exception that escapes a thread calls `std::terminate`.

## 7. Resource targets

These are estimates and targets. None has been measured. They assume about 75 million lines in 10 GB.

| Memory item | Estimate |
|---|---|
| Line offset index | about 5 MB |
| One cached predicate bitmap | about 9.4 MB |
| 20 cached predicates | about 190 MB |
| **Target: private memory** | **under 500 MB** |

Mapped file pages are reclaimable but can inflate the memory figure that system tools report. If that is a problem, `ByteSource` can switch to buffered reads.

| Operation (local SSD) | Target |
|---|---|
| First rows visible after opening | under 1 s |
| Full 10 GB indexed | under 15 s |
| New predicate scanned over 10 GB | under 10 s, with progressive results |
| Toggle an already scanned filter | under 100 ms |
| Sustained stream ingest | 100,000 lines/s without dropping |

## 8. Toolchain

- **C++23**, CMake.
- Checked by compiling on this Mac with Apple Clang 17 and Emscripten 6.0.6: `std::print`, `std::expected`, ranges and `std::jthread` compile. `<stacktrace>` is missing from both. Windows has not been checked.
- Stack traces: a library such as cpptrace, if wanted.
- Regex: PCRE2 behind a `TextMatch` interface (`std::regex` is too slow for this volume), with a match limit and a fast path for plain substrings. Its JIT is not available on WASM.
- Build: Ninja with CMake presets. Dependencies come through `FetchContent`, pinned by version and archive hash.
- Tests: Catch2 3.16.1. Benchmarks run against generated 10 GB data.
- Sanitizers: the macOS ASan/UBSan and TSan builds use Homebrew LLVM. With Apple Clang 17 on macOS 26.5, a trivial program hangs under ASan and crashes under TSan.
- Style: STYLE.md, formatted by `.clang-format` (Google base). `.clang-tidy` checks part of the naming rules; the rest is left to review.
- `int` appears only where the language or a library requires it, such as `main`, SDL and ImGui.
- `main` is declared `int main(const int argc, const char* const argv[])`. The array form is chosen for readability, so unlike other arguments `argv` itself is not `const`.
- Type aliases with `using` are allowed. `using namespace` and using-declarations are not.
- File offsets and line counts are `uint64_t`, because `size_t` is 32 bits on WASM.

## 9. Layout

```
IntegratedViewer/
├── CMakeLists.txt
├── CMakePresets.json
├── cmake/                  # dependencies, warnings, sanitizers, lint
├── modules/
│   ├── base/               # small shared utilities
│   ├── ports/              # interfaces to files, spool, executor, devices
│   ├── adb/                # ADB client
│   ├── device/             # device tracking and streams
│   ├── platform/           # files, memory mapping, sockets, threads
│   │   └── src/{common,macos,windows,web}/
│   ├── ui-kit/             # shared ImGui theme and widgets
│   └── logcat/
│       ├── core/           # parsing, filters, line sets
│       ├── engine/         # sessions, indexing, views
│       ├── app/            # Elm: Model, Msg, update
│       └── ui/             # ImGui views
├── apps/                   # executables: providers and main, kept thin
│   ├── cli/
│   ├── desktop/
│   └── web/
├── tests/                  # mirrors modules/, plus data/ with sample logs
├── bench/
├── tools/                  # e.g. generator for large test logs
├── assets/                 # fonts, icons
└── docs/
```

Each module has the same shape:

```
modules/logcat/engine/
├── CMakeLists.txt
├── include/iv/logcat/engine/    # public headers: Engine.h, Ports.h
└── src/                         # implementation and private headers
```

- Separate `include/` folders mean a module sees only the headers of libraries it links to.
- Headers and namespaces use `iv` (Integrated Viewer), such as `iv::logcat::Engine`.
- Later features become `modules/shell/` and `modules/scrcpy/` beside `logcat/`.
- Folders are created when there is code for them. The first milestones need `base`, `ports`, `platform`, `logcat/core`, `logcat/engine`, `apps/cli`, `tests` and `bench`.

## 10. Milestones

| # | Scope | Done when |
|---|---|---|
| M0 | Project skeleton: a thin slice through the layers, with tests | Builds and tests on macOS; Windows verified later |
| M1 | Open files, index, parse; CLI and benchmark | Memory and speed measured on 10 GB |
| M2 | Filters and search | Filter rules covered by tests |
| M3 | ImGui desktop viewer | Scrolls 10 GB smoothly |
| M4 | Device selection and streaming | Ingest rate measured on a real device |
| M5 | Bookmarks, save and export | Parity with the web log viewer |
| M6 | Web build | Opens local files in a browser |

M1 comes before any UI so the memory and speed assumptions are tested early.

## 11. Open questions

1. When positive filters are enabled, are lines matching none of them hidden? This draft assumes yes.
2. What do non-`threadtime` lines look like? If they have no level, level filters would hide all of them under the rule in 3.4.
3. How are the 100 MB files named and ordered? Can a line be split across two files? This draft assumes not.
4. Does **Pause** stop capture, or only freeze the view while capture continues? The latter is suggested.
