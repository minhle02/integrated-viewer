# Phase 1: engine API and local bridge — design

**Status:** draft, awaiting review.

Step 1 of [../INTENT.md §9](../INTENT.md#9-order-of-work): shrink the engine's public interface (§3.2), and put a bridge between the app and the engine (§3.1). **Behaviour does not change.** The code below is pseudocode: it fixes names and shapes, not every detail.

## 1. Summary

### 1.1 Why

| | As-is | To-be |
|---|---|---|
| Engine public headers | 36 in `engine/include/`, most of them internal (`Looper`, `BlockProcessor`, `RunTasks`…) | 3: `ThreadedEngine.h`, `Ports.h`, `EngineSettings.h` |
| What the app sees | `iv_logcat_app` links the engine, and reaches `Session` and `InputManager` | `iv_logcat_app` links only `iv_logcat_api`, and sees the `Engine` interface |
| Requests, events, rows | Defined in the engine | Defined in a new module, `logcat/api`, shared by the engine, the app and later the RPC bridge |
| Starting an engine | Each of 6 places (desktop, web, CLI, bench, 2 tests) builds `Looper`, `Session`, `InputManager`, `LooperThread` in a fixed order | One call: `LocalBridge::connect` |
| Engine thread | The app calls `start()` and `shutdown()` | The engine's constructor starts it; its destructor stops it |
| Swapping the engine | Edit every app | Change one `Provider` to use another bridge |
| Engines per app | One in practice: the wiring assumes it | Any number, tested |

There is no mutable static state in the engine today; the one-engine limit was the wiring above. This phase keeps it that way and tests it.

### 1.2 Philosophy

- The app sees the `Engine` interface and the api types, nothing else.
- Only `apps/` choose a bridge and create an engine.
- Requests, events and rows are plain values that own their data.
- `include/` holds only what another module includes.
- Internal headers live in `src/`, beside their source.
- Front-door classes hide their members behind a pimpl.
- Data types stay plain structs, without pimpl.
- Creating an engine starts its thread; destroying it stops the thread.
- No mutable static state.
- The build rejects a module that includes another module's internals.
- Behaviour does not change: only include paths and wiring do.
- Tests use fakes, not mocks.

## 2. High-level design

### 2.1 Modules

```mermaid
flowchart LR
    APPS["apps/<br/>desktop, web, cli, bench"]
    UI["iv_logcat_ui"]
    APP["iv_logcat_app"]
    API["iv_logcat_api<br/>(new, header-only)"]
    LOCAL["iv_bridge_local<br/>(new)"]
    ENG["iv_logcat_engine"]
    CORE["iv_logcat_core"]

    APPS --> UI --> APP --> API
    APPS --> LOCAL --> ENG --> API
    LOCAL --> API
    API --> CORE
    ENG --> CORE
```

- `iv_logcat_app` no longer links `iv_logcat_engine`. Only `apps/` link `iv_bridge_local`, the one module that sees both sides.
- Phase 5 adds `iv_bridge_rpc` beside `iv_bridge_local`, with the same output: an `Engine`.

### 2.2 Starting, using and stopping an engine

```mermaid
sequenceDiagram
    participant Main as apps/ Main
    participant Bridge as LocalBridge
    participant Eng as ThreadedEngine
    participant In as InputManager
    participant LT as Looper thread
    participant Ses as Session
    participant App as Runtime<br/>(LogcatEffects, EngineSource)

    Main->>Bridge: connect(ports, settings, wake)
    Bridge->>Eng: new ThreadedEngine(...)
    Eng->>LT: start thread
    Bridge-->>Main: unique_ptr<Engine>
    Main->>App: LogcatEffects(engine), EngineSource(engine)

    Note over App,Ses: A request
    App->>Eng: post(request)
    Eng->>In: post(request)
    In->>In: check (filters compile)
    In->>LT: queue message
    In-->>App: ok, or RequestError
    LT->>Ses: handle(message)

    Note over App,Ses: Events
    Ses->>Main: wake()
    App->>Eng: drain()
    Eng->>Ses: drain()
    Ses-->>App: vector<Event>

    Note over Main,Ses: Stopping
    Main->>Eng: destroy
    Eng->>LT: quit, join
    Eng->>Ses: destroy
    Main->>Main: pool->shutdown()
```

The path inside the engine is the same as today. Only the objects around it change.

## 3. Low-level design

```mermaid
classDiagram
    namespace api {
        class Engine {
            <<interface>>
            +post(Request) expected~RequestError~
            +drain() vector~Event~
        }
    }
    namespace engine {
        class ThreadedEngine {
            -unique_ptr~Impl~ m_impl
            +ThreadedEngine(Ports, EngineSettings, function wake)
            +post(Request)
            +drain()
        }
        class Impl {
            shared_ptr~Looper~ looper
            Session session
            InputManager input
            LooperThread thread
        }
        class Ports
        class EngineSettings
    }
    namespace bridge {
        class LocalBridge {
            +connect(Ports, EngineSettings, function wake)$ unique_ptr~Engine~
        }
    }
    namespace app {
        class LogcatEffects {
            -Engine& m_engine
        }
        class EngineSource {
            -Engine& m_engine
        }
    }

    Engine <|.. ThreadedEngine
    ThreadedEngine *-- Impl
    LocalBridge ..> ThreadedEngine : creates
    LogcatEffects --> Engine : post
    EngineSource --> Engine : drain
```

Rules of the interface:

| Rule | Detail |
|---|---|
| `post` does not wait for the engine | It only checks the request in itself (a filter set compiles, enabled filters have a condition), then queues it. That check needs only `core`, so an RPC bridge can run it on the client before sending. |
| `drain` may be called from any thread | Returns the waiting events, oldest first. |
| `wake` | Given to the bridge's `connect`. Called from an engine thread when events are waiting. Must not throw. |
| Nothing returned points into the engine | `Row` owns its text; events are values. True today already. |
| Lifetime | What `Ports` refers to (files, pool, devices, captures) must outlive the engine **and** the pool's tasks. Destroy the engine first, then shut the pool down. |

What moves where:

| Header | From | To |
|---|---|---|
| `Request.h`, `Event.h`, `Row.h`, `RowText.h`, `LineId.h`, `RequestError.h` | `engine/include/iv/logcat/engine/` | `api/include/iv/logcat/api/` |
| `Engine.h` (new) | | `api/include/iv/logcat/api/` |
| `ThreadedEngine.h` (new), `Ports.h`, `EngineSettings.h` (was `SessionSettings.h`) | | stay public in `engine/include/iv/logcat/engine/` |
| The other 28 | `engine/include/iv/logcat/engine/` | `engine/src/` |

The namespace stays `iv::logcat` for every moved type, so only `#include` lines change.

## 4. Pseudocode

### 4.1 `logcat/api`: the interface

```cpp
// iv/logcat/api/Engine.h
namespace iv::logcat {

// The app's view of an engine, wherever it runs.
class Engine {
 public:
  virtual ~Engine() = default;

  // Queues a request, or says why it is wrong in itself. Does not wait for
  // the engine to handle it.
  virtual std::expected<void, RequestError> post(Request i_request) = 0;

  // Takes the waiting events, oldest first. Any thread may call it.
  virtual std::vector<Event> drain() = 0;
};

}  // namespace iv::logcat
```

### 4.2 `logcat/engine`: the front door

```cpp
// iv/logcat/engine/ThreadedEngine.h — includes only api/Engine.h, Ports.h,
// EngineSettings.h, <functional>, <memory>
class ThreadedEngine final : public Engine {
 public:
  // What i_ports refers to must outlive this object and the tasks it posts.
  ThreadedEngine(const Ports i_ports, const EngineSettings& i_settings,
                 std::function<void()> i_wake);
  ~ThreadedEngine() override;  // stops the thread, then the session
  std::expected<void, RequestError> post(Request i_request) override;
  std::vector<Event> drain() override;

 private:
  struct Impl;
  std::unique_ptr<Impl> m_impl;
};

// src/ThreadedEngine.cpp
struct ThreadedEngine::Impl {
  // Declared in this order: built top to bottom, destroyed bottom to top,
  // so the thread stops before the session it calls is destroyed.
  std::shared_ptr<Looper> looper = std::make_shared<Looper>();
  Session session;
  InputManager input{*looper};
  LooperThread thread{*looper, session};

  Impl(ports, settings, wake) : session(ports, looper, settings, move(wake)) {
    thread.start();
  }
  ~Impl() { thread.shutdown(); }  // explicit, before members are destroyed
};

ThreadedEngine::post(request)  -> m_impl->input.post(move(request))
ThreadedEngine::drain()        -> m_impl->session.drain()
```

### 4.3 `bridge/local`

```cpp
// iv/bridge/LocalBridge.h
namespace iv::bridge {

// Gives the app an engine in the same process.
class LocalBridge {
 public:
  static std::unique_ptr<logcat::Engine> connect(
      const logcat::Ports i_ports, const logcat::EngineSettings& i_settings,
      std::function<void()> i_wake) {
    return std::make_unique<logcat::ThreadedEngine>(i_ports, i_settings,
                                                    std::move(i_wake));
  }
};

}  // namespace iv::bridge
```

It is thin on purpose: it is the one place an app chooses where its engine runs. `RpcBridge::connect(address, wake)` will return the same type.

### 4.4 The app

```cpp
// EngineSource and LogcatEffects take the interface instead of Session and
// InputManager. Their bodies do not change.
explicit EngineSource(Engine& i_engine);       // poll: m_engine.drain()
LogcatEffects(Engine& i_engine, Host& i_host); // run:  m_engine.post(...)
```

### 4.5 An app (desktop; web, CLI and bench alike)

```cpp
// Provider.h: Provider<logcat::Session> and Provider<logcat::InputManager>
// are replaced by one.
template <>
class Provider<logcat::Engine> {
 public:
  static std::unique_ptr<logcat::Engine> create(const logcat::Ports i_ports,
                                                std::function<void()> i_wake);
};

// Provider.cpp
create(ports, wake):
  EngineSettings settings;
  settings.bufferCount = workerCount() + 1U;
  return bridge::LocalBridge::connect(ports, settings, move(wake));

// Main.cpp, before:  looper, session, input, LooperThread thread, thread.start()
auto engine = Provider<logcat::Engine>::create(
    logcat::Ports{*files, *pool, devices.get(), captures.get()}, screen.waker());
logcat::LogcatEffects effects(*engine, host);
logcat::EngineSource source(*engine);
...
// before: thread.shutdown(); pool->shutdown();
engine.reset();   // the runtime, effects and source are done with it by now
pool->shutdown();
```

The runtime, `effects` and `source` hold a reference to the engine. In `Main.cpp` they are not used after the frame loop. In `WebApp`, `m_engine` is declared after `m_pool` and before `m_effects`, so it is destroyed after them and before the pool.

## 5. Files to change

### 5.1 New

| File | Adds |
|---|---|
| `modules/logcat/api/CMakeLists.txt` | `iv_add_module(iv_logcat_api DEPS iv_logcat_core iv_base iv_ports)`, header-only |
| `modules/logcat/api/include/iv/logcat/api/Engine.h` | The `Engine` interface (§4.1) |
| `modules/logcat/engine/include/iv/logcat/engine/ThreadedEngine.h` | The front door (§4.2) |
| `modules/logcat/engine/src/ThreadedEngine.cpp` | `Impl`, `post`, `drain` (§4.2) |
| `modules/bridge/local/CMakeLists.txt` | `iv_add_module(iv_bridge_local SOURCES src/LocalBridge.cpp DEPS iv_logcat_api iv_logcat_engine)` |
| `modules/bridge/local/include/iv/bridge/LocalBridge.h`, `src/LocalBridge.cpp` | `LocalBridge::connect` (§4.3) |
| `tests/logcat/engine/ThreadedEngineTest.cpp` | §6.2 |
| `tests/logcat/engine/InlineExecutor.h` | A fake `ports::Executor` that runs each task as it is posted |
| `tests/boundaries/AppIncludesEngine.cpp` | Includes `iv/logcat/engine/ThreadedEngine.h`; must fail to build (§6.3) |

### 5.2 Moved

| File | Change |
|---|---|
| `Request.h`, `Event.h`, `Row.h`, `RowText.h`, `LineId.h`, `RequestError.h` | `git mv` to `modules/logcat/api/include/iv/logcat/api/`. Their own includes of each other change to `iv/logcat/api/…`. |
| `SessionSettings.h` | Renamed `EngineSettings.h`, struct `EngineSettings`. Stays public. |
| `BlockProcessor.h`, `BlockReader.h`, `BlockSource.h`, `CaptureExtent.h`, `CaptureReader.h`, `DeviceFeed.h`, `EventOutbox.h`, `EventSink.h`, `FileSetReader.h`, `FilteredBlock.h`, `Handler.h`, `IngestThread.h`, `InputManager.h`, `LiveInput.h`, `Looper.h`, `LooperThread.h`, `Message.h`, `NullEventSink.h`, `NullExecutor.h`, `ReadBuffer.h`, `RowMap.h`, `RowReader.h`, `RowView.h`, `Run.h`, `Search.h`, `SearchReader.h`, `Session.h`, `WorkerResult.h` | `git mv` to `modules/logcat/engine/src/`. Included as `"Session.h"`, as `EngineTask.h` already is. |

### 5.3 Modified

| File | Change |
|---|---|
| `CMakeLists.txt` (root) | `add_subdirectory(modules/logcat/api)` after core; `add_subdirectory(modules/bridge/local)` after the engine |
| `modules/logcat/engine/CMakeLists.txt` | Add `src/ThreadedEngine.cpp`; `DEPS iv_logcat_api iv_logcat_core iv_ports` |
| `modules/logcat/engine/src/*.cpp`, `src/*.h` | Include paths: `iv/logcat/engine/X.h` → `X.h` for internal headers, `iv/logcat/api/X.h` for api types; `SessionSettings` → `EngineSettings` |
| `modules/logcat/app/CMakeLists.txt` | `DEPS iv_logcat_core iv_logcat_api iv_mvu iv_ui_table`: the engine is gone |
| `modules/logcat/app/include/iv/logcat/app/EngineSource.h`, `src/EngineSource.cpp` | Take `Engine&` (§4.4) |
| `modules/logcat/app/include/iv/logcat/app/LogcatEffects.h`, `src/LogcatEffects.cpp` | Take `Engine&` (§4.4) |
| 23 other headers in `modules/logcat/app/include/` and `src/rows/SelectedLines.cpp` | Include paths `engine/` → `api/` |
| `modules/logcat/ui/include/…/RowMenu.h`, `Highlighter.h`, `RowTable.h`; `src/Highlighter.cpp`, `BookmarkPanel.cpp`, `DetailPanel.cpp`, `RowSource.cpp` | Include paths `engine/` → `api/` |
| `apps/desktop/Provider.h`, `Provider.cpp` | Replace `Provider<Session>` and `Provider<InputManager>` with `Provider<logcat::Engine>` (§4.5) |
| `apps/desktop/Main.cpp` | Wiring and shutdown (§4.5) |
| `apps/desktop/CMakeLists.txt`, `apps/web/CMakeLists.txt` | Link `iv_bridge_local` (they had the engine through `iv_logcat_app`) |
| `apps/web/Provider.h`, `Provider.cpp` | As desktop |
| `apps/web/WebApp.h`, `WebApp.cpp` | Members `m_looper`, `m_session`, `m_input`, `m_thread` → `std::unique_ptr<logcat::Engine> m_engine`, declared after `m_pool` |
| `apps/cli/Provider.h`, `Provider.cpp`, `Main.cpp` | As desktop |
| `apps/cli/Report.h`, `Report.cpp`, `Arguments.h` | `follow(Engine&, …)` and `send(Engine&, …)` instead of `Session&` and `InputManager&`; include paths |
| `apps/cli/CMakeLists.txt`, `bench/CMakeLists.txt` | `iv_logcat_engine` → `iv_bridge_local` |
| `bench/LoadBench.cpp`, `bench/RowChecker.h`, `RowChecker.cpp` | Wiring through `LocalBridge`; include paths |
| `tests/CMakeLists.txt` | `iv_logcat_engine_tests`: add `ThreadedEngineTest.cpp`, and `target_include_directories(… PRIVATE ${PROJECT_SOURCE_DIR}/modules/logcat/engine/src)`, the only target besides the engine allowed to see it. `iv_integration_tests`, `iv_desktop_ui_tests`: link `iv_bridge_local`. |
| `tests/logcat/engine/*` | Include paths: internal headers by bare name, api types from `iv/logcat/api/` |
| `tests/integration/AppEngineTest.cpp`, `SessionThreadsTest.cpp`, `StreamThreadsTest.cpp`, `DesktopUiTest.cpp`, `web/WebStreamTest.cpp` | Replace the four-object wiring with `LocalBridge::connect`. The checks do not change. |
| `tests/boundaries/CMakeLists.txt` | Add `app_cannot_include_engine` (§6.3). `core_cannot_include_engine` checks `ThreadedEngine.h`, as `Session.h` no longer exists at that path. `missing_provider_fails_build`: `DEPS iv_bridge_local iv_adb`. |
| `tests/boundaries/CoreIncludesEngine.cpp` | Include `iv/logcat/engine/ThreadedEngine.h` |
| `docs/DESIGN.md` | Module table (§4 there): add `iv_logcat_api` and `iv_bridge_local`; `iv_logcat_app` depends on the api, not the engine. `InputManager` and `LooperThread` are internal to the engine. |

## 6. Verification

### 6.1 Nothing changed in behaviour

- Every existing test passes, with only include paths and wiring changed. A changed check means behaviour changed, and is a bug in this phase.
- Build and test with `macos-debug`, `macos-asan`, `macos-tsan` and `web-release`; clang-tidy over the changed files.
- The CLI tests in `tests/CMakeLists.txt` run end to end through `LocalBridge`, unchanged.

### 6.2 New unit tests: `ThreadedEngineTest.cpp`

With the existing fakes `MemoryFileSystem` and `FakeDevices`, and a new `InlineExecutor`. Each test waits on `wake` with a timeout, never a sleep.

| Test | Checks |
|---|---|
| Opens files through the interface | `post(OpenFiles)` → over a small log in memory, events include `RowCountChanged` with its row count, then `LoadFinished`; `FetchRows` returns its rows |
| Refuses a bad request | `post(SetFilters)` with a blank enabled filter returns a `RequestError`; no event follows |
| Wakes when events wait | `wake` is called at least once after a post that makes events |
| Two engines are independent | Two engines over one executor, opening different files: each reports only its own rows |
| Destroying one leaves the other | Destroy one engine while it loads; the other still reaches `LoadFinished` |
| Destroying stops promptly | Destroying an engine mid-load returns, and later tasks post nowhere (no crash under ASan/TSan) |

If running tasks inline turns out to change the engine's order of work, these tests use `platform::ThreadPool` in `iv_integration_tests` instead.

### 6.3 The build enforces the boundary

- `app_cannot_include_engine`: a file in `iv_logcat_app`'s position (linking only `iv_logcat_app`) includes `iv/logcat/engine/ThreadedEngine.h`. The build must fail with "file not found".
- Engine internals have no public path at all, so nothing outside the engine and its tests can include them.

### 6.4 By hand (you)

No UI changes, so a short check of each app:
1. Desktop: open several files, apply a filter, search, jump to a result, copy, bookmark; stream from the emulator, stop, close the window.
2. Web: open a file, filter, search, and stream if the ADB host is available. Please run this one in your browser; I will not open one.
