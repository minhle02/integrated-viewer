# Development

This guide tells you how to build, test and package each target. The [index.md](index.md) file describes the tool. The [STYLE.md](../STYLE.md) file gives the code style.

This guide uses macOS. For the other platforms, also read:

- [development.linux.md](development.linux.md): the Linux presets, the container builds and the Linux packages.
- [development.windows.md](development.windows.md): the Windows presets, MSVC and the Windows release files.

## Tools

This section lists the software that each kind of build needs. The **host** is the website that runs the web viewer. The **SDK** is the code that a host uses to run the engine.

| Tool | For |
|---|---|
| CMake 3.28 or later, Ninja, a C++23 compiler | every C++ build |
| Homebrew LLVM (`brew install llvm`) | the sanitizer presets, `clang-format` and `clang-tidy` |
| Emscripten, with `EMSDK` set | the `web-release` and `webview-release` presets |
| Node.js and npm | the web host, the VSCode extension and the TypeScript SDK |
| Docker | the Linux builds |
| [uv](https://docs.astral.sh/uv/) | the scripts in `scripts/`, and their tests |
| Python 3.9 or later | the Python SDK and its tests |

The first configure step downloads the dependencies. These include SDL3 and Dear ImGui.

## Presets

A **preset** is a named set of build settings. Each preset builds into `build/<preset>/`.

The **engine** is the part that reads, filters and searches the logs. `iv_logcat_host` is a program that holds one engine. The [Engine program and SDKs](#engine-program-and-sdks) section describes it.

| Preset | Builds | State |
|---|---|---|
| `macos-debug` | everything, for macOS | used every day |
| `macos-release` | everything, for macOS. Use it to judge speed and memory. | used every day |
| `macos-asan` | `macos-debug` with AddressSanitizer and UBSan | used |
| `macos-tsan` | `macos-debug` with ThreadSanitizer | used |
| `web-release` | the web viewer, in WebAssembly with threads | used |
| `webview-release` | the app in WebAssembly, with no threads and no window, for the TypeScript SDK and VSCode | used |
| `linux-musl-release` | the engine for Linux, with no window, static against musl | used, through `scripts/linux_build.sh` |
| `linux-glibc-release` | the same, against glibc. The musl build is compared with this build for speed. | used, through `scripts/linux_build.sh` |
| `linux-x64-debug`, `linux-x64-release` | everything, for Linux, but not the desktop app | not verified |
| `windows-debug`, `windows-release` | everything, for Windows, with MSVC | `windows-debug` passes all tests in CI. `windows-release` builds. |
| `windows-profile` | `windows-release` with symbols, with Clang | not verified |
| `windows-xwin` | a Windows cross-build from macOS or Linux, with Clang and xwin | not set up |

The two sanitizer presets need Homebrew LLVM. The sanitizers of Apple Clang 17 hang or crash on macOS 26. If configure fails because `clang-scan-deps` cannot load `libz3`, add `-DCMAKE_CXX_SCAN_FOR_MODULES=OFF` to the configure command.

This is the usual cycle for any preset:

```sh
cmake --preset macos-debug
cmake --build --preset macos-debug
ctest --preset macos-debug
```

## Desktop

This section shows how to start the desktop app, `iv_integrated_desktop`, and its options. The app has the scrcpy mirror, the terminal and the logcat viewer in one window. The Logcat page is the full logcat viewer. The app builds only where CMake has an OpenH264 library: on macOS with Apple silicon, and on Windows.

```sh
cmake --preset macos-release && cmake --build --preset macos-release
build/macos-release/apps/integrated-desktop/iv_integrated_desktop                  # the Integrated page. Open files with the button of the Logcat page
build/macos-release/apps/integrated-desktop/iv_integrated_desktop path/to/*.log    # or name them
```

| Option | Does |
|---|---|
| `FILE...` | opens these logs on the Logcat page. The app starts no other feature by itself. |
| `--adb PATH` | uses this `adb`. Without it, the app finds `adb` through `ANDROID_HOME`, the Android Studio SDK or `PATH`. It starts the ADB server if necessary. |
| `--title TEXT` | shows the text at the left end of the menu bar, and in the name of the window. |
| `--fork TICKET` | joins the log of another window. **New window** gives this option to the new process. |
| `--screenshot FILE.png` | draws one picture in a hidden window, then stops. The tests also use it. |
| `--page integrated\|logcat\|settings\|plugin:NAME/ID` | with `--screenshot`: the page that the picture shows. `plugin:app-manager/apps` is the page `apps` of the plugin `app-manager`. |
| `--plugins FOLDER` | a folder of plugins, after the others: `sdk/lua/examples` and `docs/features/plugin-platform/examples` give examples. |
| `--layout KEY` | with `--screenshot`: the layout that the picture shows. The usage text lists the keys. |

The [Integrated view](#integrated-view) section lists the words that set up a picture of the Logcat page.

**The logcat app:** `iv_logcat_desktop` is the logcat viewer alone. Its rail has **Logcat** and **Settings**. It builds on macOS and Windows, and needs no OpenH264. It takes the same options, without `--layout` and `--page integrated`.

```sh
build/macos-release/apps/logcat-desktop/iv_logcat_desktop path/to/*.log
```

It loads the plugins of your plugins folder, and those of `--plugins`. The PID finder ships with it. The other plugins of the integrated app do not, because they work on its mirrors. Its release files are the program, and the folders `assets/` and `plugins/`.

A **stream** is the live log of one device, which the app gets over ADB. The app also writes each stream to `temp-live-run/`, beside the program. When the app starts, it deletes the files in that folder that are older than 3 days.

**Bundled plugins:** the integrated app, desktop and web, ships with all the plugins of `assets/plugins/`. Of these, the logcat apps ship only the plugins that need no mirror, which are in the list `IV_LOGCAT_APP_PLUGINS` of `cmake/BundledPlugins.cmake`. Two CMake settings change that:

| Setting | Meaning |
|---|---|
| `IV_BUNDLED_PLUGINS` | The plugins of `assets/plugins/` that ship: `all` (the default), a list of folder names with `;`, or empty for none. A plugin that is not in the list does not ship with the logcat apps either. |
| `IV_EXTRA_PLUGINS` | A list of plugin folders from other places that also ship with each app, the logcat apps too. A relative path starts at the root of the repository. On the web, each user of the page downloads the whole folder, so use a folder without desktop programs. |

```sh
cmake --preset macos-release "-DIV_BUNDLED_PLUGINS=navigation;pointer" -DIV_EXTRA_PLUGINS=$HOME/plugins/my-plugin
```

The configure step stops if a folder has no `plugin.toml`, or if two folders have the same name. The build directory keeps the two settings. To go back to the default, set `-DIV_BUNDLED_PLUGINS=all -DIV_EXTRA_PLUGINS=`. The build makes the `plugins/` folder beside the program again, so do not put files into it by hand.

**Release files:** `build/macos-release/apps/integrated-desktop/iv_integrated_desktop`, and these beside it:

- the `assets/` folder. The build copies the fonts into `assets/`. The app reads the fonts from there.
- the `plugins/` folder, with the Lua plugins of the scrcpy mirror.
- the OpenH264 library, `libopenh264-2.6.0-mac-arm64.dylib` (`openh264-2.6.0-win64.dll` on Windows). The app decodes the video of the mirror with it.
- the scrcpy server file, `scrcpy-server-v4.1`. The app sends it to the device.

## Command line

This section shows how to use the command-line tool, `iv_cli`.

`iv_cli` loads log files, oldest first. It counts their lines and rows. A **row** is a line that passes the filters of its panel. Row numbers start at 0. The tool can also print rows, as written in their file.

```sh
build/macos-debug/apps/cli/iv_cli tests/data/Sample.log
build/macos-debug/apps/cli/iv_cli --rows 1 2 tests/data/Sample.log
build/macos-debug/apps/cli/iv_cli --negative --tag MNLD --positive --level IW --message-i sample \
    --rows 0 20 tests/data/Sample.log
build/macos-debug/apps/cli/iv_cli --search-i warning --rows 0 20 tests/data/Sample.log
```

- A **filter** is a set of conditions on rows. Each of `--positive`, `--negative`, `--color` and `--quick` starts a filter. The conditions after it belong to that filter:
  - `--level`, `--pid`, `--tid`, `--tag` and `--message`
- All conditions except `--level` take a regular expression. The expression can match anywhere in the field. `--tag-i` and `--message-i` ignore case.
- A printed row ends with the numbers of the color and positive filters that match the row. The numbers count the filters in the order given.
- `--search` takes a regular expression. It matches each line that the filters show, as written. `--search-i` ignores case. The tool prints the number of hits. Then `--rows` prints the hits, not the rows.

The tool can also read devices over ADB. This works on macOS only, for now. `devices` lists the devices. `logcat` prints the log of one device as new lines arrive, starting at its newest line. The tool finds `adb` as the desktop app does:

```sh
build/macos-debug/apps/cli/iv_cli devices
build/macos-debug/apps/cli/iv_cli logcat            # or: logcat SERIAL, if several devices are ready
```

Run `iv_cli` with no arguments to see all options.

## Web

This section shows how to build, test and run the web viewer. The web viewer is a WebAssembly build. A small Vite project in `apps/web-common/server` serves it. The same project is its host. The host sends the viewer its devices. The devices come from a backend at `http://127.0.0.1:7878`. Without the backend, files still work.

```sh
cd apps/web-common/server
npm install
npm run build           # the viewer and host.js, into dist/web/<app>
npm run serve           # https://localhost:8443/logcat-web/. Use serve:plain for http://localhost:8080
npm test                # the host's tests, and those of the Worker of remote-logs (Vitest)
npm run typecheck
```

`npm run build` configures and builds the `web-release` preset. It installs the `web` component into `dist/web`, with one folder for each app. Then it builds `host.js` into both folders.

**Release files:** two folders in `dist/web/`. A site can serve one folder without the other.

| Folder | Its own files | The server's address |
|---|---|---|
| `logcat-web/` | `iv_logcat_web-<hash>.js`, `.wasm.xz` and `.data.xz` | `https://localhost:8443/logcat-web/` |
| `integrated-web/` | `iv_integrated_web-<hash>.js`, `.wasm.xz` and `.data.xz` | `https://localhost:8443/integrated-web/` |

Each folder also has `index.html`, `host.js`, `CoiServiceWorker.js`, `licenses/`, and `NavButtons-<hash>.js`, `UserPlugins-<hash>.js`, `CanvasScaleFix-<hash>.js` and `XzDecoder-<hash>.js`. Type the `/` at the end of the address.

The build packs each `.wasm` and `.data` into an `.xz` file. The `.xz` file is about a third of the size. Each page fetches the `.xz` files and unpacks them with `XzDecoder.js`. The shared page files are in `apps/web-common`. `<hash>` is 6 hex digits of the SHA-256 of the file, so a browser never mixes the files of two builds. The build writes each page from its template, such as `index.html.in`, with the hashed names. The install removes the hashed files of earlier builds and the same names without a hash. It removes no other file, such as `host.js`. See [web file names](features/web-file-names/DESIGN.md).

Any static web server can serve these files. To give the viewer devices on your own website, read [guides/how-to-integrate-web.md](guides/how-to-integrate-web.md).

**Logcat page:** `logcat-web/index.html` is the logcat app, with a rail that has **Logcat** and **Settings**. A site gives it plugins (`window.ivPlugins`) and rail buttons (`window.ivNav`) as it does for the integrated page.

**Integrated page:** the same build makes the integrated page, with the scrcpy mirror, the terminal and the logcat widget. After `npm run build` and `npm run serve`, open `https://localhost:8443/integrated-web/`. It has a copy of the same `host.js` as the logcat viewer, so it needs the same backend and a device with USB debugging enabled. The browser needs `VideoDecoder`, which Chrome and Edge have on `localhost` and on HTTPS pages. The browser decodes the video, so there is no OpenH264 file. The terminal keeps the quick commands in the `localStorage` of the page.

**Tests:** `ctest --preset web-release` runs the C++ tests under Node. Run them through `ctest`. Do not run them as one Node run, because the tests share one fake OPFS in each process.

The web compiler is stricter than Apple Clang. So build `web-release` after each change to shared code.

## VSCode

This section shows how to build and package the VSCode extension.

The extension takes `iv_logcat_host` from the release preset of the machine. Those presets are `macos-release`, `linux-musl-release` and `windows-release`. The musl build is static. So one binary runs on every Linux distribution.

```sh
cmake --preset macos-release && cmake --build --preset macos-release --target iv_logcat_host
(cd sdk/typescript && npm install && npm run build)
cd apps/vscode
npm install
npm run build     # into dist/
npm test          # uses the program of the preset, or IV_ENGINE_PROGRAM
npm run typecheck
```

To try the extension while you change it, open the repository in VSCode. Then run **Log Viewer extension** from Run and Debug (F5). This builds the extension and starts a window with it. The window finds `iv_logcat_host` through `IV_ENGINE_PROGRAM`. The file `.vscode/launch.json` sets this variable for each OS.

**Release files:** one `.vsix` file for each platform. Each file holds that platform's `iv_logcat_host` in `bin/`.

| Target | Engine |
|---|---|
| `darwin-arm64` | `build/macos-release/apps/logcat-engine/iv_logcat_host` |
| `linux-x64`, `linux-arm64` | `build/linux-musl-release/apps/logcat-engine/iv_logcat_host` |
| `win32-x64` | `build/windows-release/apps/logcat-engine/iv_logcat_host.exe` |

```sh
npm run package                     # for this machine
node scripts/package.mjs --target linux-arm64 --engine <path to iv_logcat_host>
code --install-extension ivlogcat-vscode-<target>-0.1.0.vsix
```

- The script reads the header of the engine. It checks that the engine is a program for the target.
- A target that is not the machine's needs `--engine`. For example, `scripts/linux_build.sh musl arm64` makes a musl build. It keeps the build in the Docker volume `iv-linux-musl-arm64`. To copy the engine out of the volume, run:

  ```sh
  docker run --rm -v iv-linux-musl-arm64:/build alpine \
    cat /build/apps/logcat-engine/iv_logcat_host > iv_logcat_host
  ```

- Make the Linux packages on Linux or macOS. On Windows, the engine loses its executable mode.
- Only the `darwin-arm64` package was made and tried.

## Engine program and SDKs

This section describes the engine program and the SDKs that use it.

`iv_logcat_host` is a program. It holds one engine. The program talks in **frames** over its stdin and stdout. A **frame** is one message on that pipe. The VSCode extension, the Python SDK and a remote host use `iv_logcat_host`.

### Linux builds

This section shows how to build the engine for Linux.

`scripts/linux_build.sh` builds and tests the engine for Linux, in a container. It does not write to the source tree. It keeps the build in a Docker volume. So the next build is quick.

```sh
scripts/linux_build.sh musl arm64      # <musl|glibc> <x64|arm64>
JOBS=8 scripts/linux_build.sh glibc x64
```

`JOBS` sets how many files compile at the same time. The default is 4, because one compiler can use 1 GB of memory.

### Python SDK

This section shows how to install and test the Python SDK. `ivlogcat`, in `sdk/python`, is for the server of a host. It holds the program `iv_logcat_host`. It starts that program. The CMake build of the whole repository builds the program.

```sh
pip install ./sdk/python
```

`ctest` runs the tests of the SDK against the real program. If Python has the package `websockets`, they also run the helper of the example plugin `remote-logs` against the example host. One of them is named "Python: the SDK over the program iv_logcat_host". `sdk/python/examples/host.py` is an example host. It serves the logs of a local zip to viewers over WebSocket:

```sh
pip install websockets
python sdk/python/examples/host.py /path/to/android-logs.zip --port 8765
```

**Release files:** the wheel that `pip wheel ./sdk/python` makes. The wheel is for one platform and for any Python 3.

To write a host with the SDK, read [guides/how-to-use-remote-engine-python-sdk.md](guides/how-to-use-remote-engine-python-sdk.md).

### TypeScript SDK

This section shows how to build and test the TypeScript SDK. `ivlogcat`, in `sdk/typescript`, has two parts:

- `node`: `Program` starts `iv_logcat_host` and talks to it in frames.
- `web`: `Viewer` runs the app in WebAssembly, from the `webview-release` build.

```sh
cd sdk/typescript
npm install
npm run build       # builds webview-release, then the package, into dist/
npm test
npm run typecheck
```

To use the SDK in your own UI, read [guides/how-to-use-remote-engine-typescript-sdk.md](guides/how-to-use-remote-engine-typescript-sdk.md).

## UI gallery

The **gallery** shows the components of the interface. It shows each component in both themes. It has these pages:

- the design tokens
- the log table, with 75 million made-up rows
- the other components

```sh
build/macos-debug/apps/ui-gallery/iv_ui_gallery
build/macos-debug/apps/ui-gallery/iv_ui_gallery --screenshot gallery.png light   # hidden window, one picture
```

## Tests

This section describes the test levels and the rules for writing tests.

| Level | What it covers | How it runs |
|---|---|---|
| Unit | one class, with fakes for the ports | `ctest`, Catch2, one executable for each module |
| Integration | several layers together, on files or fake devices | `ctest` |
| Boundary | a forbidden dependency fails to compile | `ctest` |
| Memory and thread safety | the same tests under ASan with UBSan, and under TSan | the sanitizer presets |
| Performance | the targets, on large generated logs | `bench/`, release build, by hand |
| By hand | what only a person can judge | the [by-hand checks](#by-hand-checks) |

- Some tests draw the gallery and the viewer in a hidden window. So `ctest` needs a desktop session.
- Use fakes, not mocks, in unit tests.
- Use Catch2 assertions only on the test thread. A helper that runs on another thread returns a value. The test then asserts on that value.
- While you build a **feature**, check each step with `macos-debug`, `macos-release` and `web-release`. A feature is one piece of new work, with its own folder in `docs/features/`. Run `macos-asan` and `macos-tsan` when the feature is complete.

## Test logs and benchmarks

This section shows how to make test logs and benchmark the loads.

Make test logs, and run the tests of the scripts:

```sh
uv run scripts/log_gen.py build/logs --size 10G --files 100   # into a new or empty folder
uv run scripts/evict_cache.py build/logs                      # macOS: the next read comes from the disk
uv run pytest                                                 # the tests of the scripts
```

Benchmark a load in a release build. The benchmark checks the counts and each row that it fetches:

```sh
cmake --preset macos-release && cmake --build --preset macos-release
uv run scripts/evict_cache.py build/logs
/usr/bin/time -l build/macos-release/bench/iv_bench build/logs
```

- `--filters none|plain|mixed|sparse` loads the logs through a fixed set of filters. The filters come from [bench/FilterSets.h](../bench/FilterSets.h).
- `--search RE` then times a search.
- `--rows`, `--workers`, `--buffers` and `--block-size` change the sizes. The defaults are the settings of the command-line tool.
- `--scans N` counts the lines of each tag and PID, counts them with TIDs, and finds the `Start proc` lines, N times each, after the load.
- Run `iv_bench` with no arguments to see all options.

`build/macos-release/bench/iv_table_bench` measures the time to draw a table of messages, with a max of 1, 4 and 10 text lines. It needs no logs.

Use these rules to measure:

- Use a release build, with logs from `scripts/log_gen.py`.
- Memory is the peak memory footprint that `/usr/bin/time -l` reports. This figure does not include the file cache of the system.
- Time each load twice. First time it with the files already in the file cache. Then time it after `scripts/evict_cache.py` deletes the files from the cache. The targets apply to the second time.

## Code checks

This section lists the commands that check the code.

```sh
cmake --build --preset macos-debug --target format         # rewrites the files
cmake --build --preset macos-debug --target format-check
cmake --build --preset macos-debug --target tidy
```

`.clang-format` uses the Google style as its base. `.clang-tidy` checks some of the naming rules. Review checks the other rules in [STYLE.md](../STYLE.md).

## Toolchain notes

This section lists facts about the compilers, the libraries and the build settings.

- `FetchContent` downloads each dependency. Each one is pinned by version and archive hash.
- Apple Clang 17, Homebrew Clang 23 and Emscripten 6.0.6 do not have `std::move_only_function`. So the code posts work as `Task` objects.
- Apple Clang 17 and Emscripten 6.0.6 compile `std::print`, `std::expected`, ranges and `std::jthread`. Neither has `<stacktrace>`. Nobody checked Windows yet.
- The build pins RE2 to 2025-11-05 and Abseil to 20250814.2. Abseil stays on the long-term release of that time, because newer releases deprecate functions that RE2 calls. `TextMatcher` holds RE2. Patterns match as UTF-8. Bytes that are not UTF-8 do not stop a match.
- SIMD: the code is plain C++ first. Add a version for one CPU (NEON, SSE2 or WASM SIMD128). Add it only where a benchmark shows the need. Put each version behind the same interface. Use one source file for each instruction set. CMake selects the version. Tests compare each version with the plain one. The tests also run under AddressSanitizer.
- The settings use toml++ 3.4.0. It is headers only, and only `modules/kvstorage/src/TomlCodec.cpp` includes it. The build sets `TOML_EXCEPTIONS=0`, so a parse gives a result and not an exception.
- The versions are SDL3 3.4.22 and Dear ImGui 1.93.1. SDL is a static library. It has no audio, camera, haptics or sensors. Dear ImGui has no build files. So `cmake/Dependencies.cmake` makes its library.
- The sanitizer builds use Homebrew LLVM, and so does SDL in them. The Objective-C code of SDL needs `-fno-objc-msgsend-class-selector-stubs` to link with the Xcode linker.
- File offsets and line counts are `uint64_t`, because `size_t` has 32 bits in WebAssembly.

## Definition of done

This section lists the conditions that make a change done.

A change is done when all of these are true:

- All tests pass with `macos-debug`, `macos-release`, `macos-asan` and `macos-tsan`.
- The build has no warnings, and `format-check` and `tidy` are clean.
- Nobody suppressed a lint rule or a warning without the approval of the project owner.
- The code follows [STYLE.md](../STYLE.md).
- The feature's `DESIGN.md` agrees with the code.
- Where the feature has performance targets, its `DESIGN.md` gives the results.
- The CI pipeline passes on its pull request.
- The project owner reviewed and merged it.

## Branches and CI

This section tells you how a change gets to `main`.

1. Make each change on a feature branch, such as `ci/linux-windows` or `feature/plugin-api-3`. Do not commit to `main`.
2. Run the checks of the Mac on the branch: `macos-debug`, `macos-release` and `web-release`, and `macos-asan` and `macos-tsan` when the feature is done.
3. Push the branch, and open a pull request to `main`.
4. The CI pipeline, `.github/workflows/ci.yml`, builds and tests the targets that the Mac does not check. A failed job stops the merge.
5. Merge the pull request when all jobs pass.

| Job | Runner | What it does |
|---|---|---|
| Linux glibc | Ubuntu 24.04 | `scripts/linux_build.sh glibc x64`: the engine side, against glibc, in the container of [development.linux.md](development.linux.md) |
| Linux musl | Ubuntu 24.04 | `scripts/linux_build.sh musl x64`: the static engine that the VSCode extension ships |
| Windows debug | Windows Server 2025 | `windows-debug` with MSVC: everything, with the desktop app, and all tests. A debug build logs each step of the desktop app to `iv.log`, and its stacks have names. |

The pipeline runs for each pull request to `main`, for each push to `main`, and on demand from the **Actions** tab. A new push to a pull request stops the run before it. When the Windows tests fail, the job runs the picture of a search (`desktop_draws_a_search`) once more, alone. If the picture still runs after 60 s, `cdb` prints the stacks of its threads. If it crashed, `cdb` prints the line of the crash and the stacks in the dump that Windows kept. The job keeps `LastTest.log`, `iv.log`, these outputs and the dumps as the artifact `windows-test-log`.

For a picture (`--screenshot`), the desktop app shows no box when it crashes, because no one can close the box in CI. It writes `iv_integrated_desktop_crash.log`, and Windows can keep a dump.

The pipeline does not build for macOS or the web. The Mac checks them before each push, and macOS runners on GitHub are few.

## Writing docs

This section describes the docs of each feature.

- Each feature has a folder `docs/features/<feature>/`, with two files:
  - `INTENT.md`: what the user receives, the rules, and the targets.
  - `DESIGN.md`: how the design meets the intent.
- A feature can also have an `asset/` folder.
- Write about the feature as it is. Do not write a history of the work: no status lines, steps, lists of files to change, or dates.
- A new `DESIGN.md` has these parts:
  1. A summary. It states the reason for the change as an as-is and to-be table. It also states the philosophy as short bullet points. The philosophy says which practices to follow. It does not say how or why. The later sections follow these points.
  2. A high-level design: a sequence or flow diagram of the data between the main classes, files or groups. Show an internal class only when the diagram needs it.
  3. A low-level design: a class diagram.
  4. Pseudocode, only for the main interfaces.
- A change to the UI starts with a **mockup**, which is an HTML page that shows one screen. Put the mockup in `docs/ui-mockup/<screen>/index.html`. Each mockup is complete in its own folder. It keeps its CSS and JavaScript in `asset/` if necessary. A mockup can load a font or icons from the web.
- Write the docs in plain English, in the style of ASD-STE100: short sentences, active voice, one meaning for each word.
- The project owner checks the web app in a browser. Do not open a browser for them.

## By-hand checks

This section lists the checks that need a person. They need a real window or browser, and real logs. The automatic tests cover the rest. A **capture** is the file that the app writes for one stream.

### Desktop

The automatic tests drive the views with mouse and key events, over the real engine. The app also draws each of its states in a hidden window. These checks cover what those tests cannot. They are for the Logcat page of `iv_integrated_desktop`. Use a release build, because you judge speed on it:

```sh
cmake --preset macos-release && cmake --build --preset macos-release
build/macos-release/apps/integrated-desktop/iv_integrated_desktop
```

The app opens on the Integrated page. Press **Logcat** in the rail (⌘2, Ctrl+2 on Windows) to show the Logcat page. When one device is ready, the app starts the mirror and the shell by itself. To keep them off, start the app with a log file, which opens on the Logcat page and starts no other feature, or use no device.

| # | Do | Expect | OK |
|---|---|---|---|
| 1 | Start the app, then press **Logcat** in the rail | The window appears at once, in the system's theme. The Logcat page shows the menu bar, the top bar and the log area | |
| 2 | Press **Open files**, choose several logs | The system's chooser accepts several files. A dialog lists them, sorted by name | |
| 3 | Move one file, leave one out, then press **Open** | They load in that order. Rows appear before the load ends | |
| 4 | Close the chooser without a choice | Nothing changes | |
| 5 | Open a file with a Korean name, and one with Korean lines | Both files are read, and the text is readable | |
| 6 | Scroll with the trackpad and a mouse wheel, fling | Smooth, with no jumps | |
| 7 | Drag the scrollbar to both ends | The first and last line are reached | |
| 8 | Scroll to the bottom during a load | The view follows the new rows, until you scroll up or click | |
| 9 | Drag a column's edge | The column resizes | |
| 10 | Click, Shift-click and drag to select, ⌘C, paste elsewhere | The pasted lines match the files | |
| 11 | Scroll into the middle of a large log, then press a level button | The old rows disappear at once. The log narrows, and the same place stays at the top | |
| 12 | Type in a quick filter field and stop | The filter applies after half a second, with the match highlighted | |
| 13 | Add, edit, reorder, untick and remove filters | **Apply** lights up only when the files must be read again | |
| 14 | Apply a filter during a load | The load starts again | |
| 15 | Enter a filter that is not a valid pattern | It names the filter, and the log is unchanged | |
| 16 | Search, then click results | The log jumps to each line and selects it | |
| 17 | Switch the theme in the menu bar. Change the system theme while **System** is selected | The window follows | |
| 18 | Resize the window and drag the three dividers | Nothing is cut off or overlaps | |
| 19 | Start the app with a log file and no device. Leave it idle, then check Activity Monitor | No processor use | |
| 20 | Right-click a line with the trackpad, a mouse and Ctrl-click | A menu opens at the pointer. It has **Copy 1 line** and **Bookmark line** | |
| 21 | Select several lines, right-click inside them | The menu shows only **Copy N lines**. It copies the lines | |
| 22 | Bookmark lines in the log and in the search results. Then click each bookmark | The log jumps to the line and selects it | |
| 23 | Use a filter that hides some bookmarked lines. Then clear the filter | Their bookmarks turn grey and do nothing. Then the bookmarks return. **×** removes one | |
| 24 | Run `adb kill-server`, then start the app | The window appears at once. The device appears soon after | |
| 25 | Start the app with `--adb /nowhere`, while no server runs | The status line shows **adb not reachable** and the reason. **Retry** tries again | |
| 26 | Connect a second device, and a device that has not allowed this computer | The list shows all devices. It says why one cannot be picked | |
| 27 | Press **Start** | New lines appear, and the view follows them. A `logcat-<number>.log` file grows in `temp-live-run`, beside the program | |
| 28 | Scroll up, or press pause. Then press it again | The view freezes while the line count grows. Then it follows again | |
| 29 | Filter, search, bookmark and copy while streaming | They work as they do with files. New filters read the stream again from its start | |
| 30 | Press **Stop**, then **Start** | The lines stay after **Stop**. **Start** makes an empty log and a new file | |
| 31 | Disconnect the device while streaming | **Stream stopped** appears, with the reason. The lines that arrived stay | |
| 32 | Open files after, or while, streaming | The files replace the stream. The stream's file stays in `temp-live-run` | |
| 33 | Change a capture's date to 4 days earlier with `touch -t`. Then restart the app | The capture is deleted. Newer captures and other files stay | |
| 34 | Stream a busy device for 10 minutes | No lines are lost compared with `adb logcat`. Memory stays under 500 MB in Activity Monitor | |
| 35 | Press ⌘F (Ctrl+F on Windows), then type | The search field in the second row takes the keyboard. Typing goes into it. Press ⌘F again to select the text | |
| 36 | Search `a.b` or `(` with **Re** off, then with **Re** on | Off: the dimmed text says fuzzy word search. `a.b` finds the words `a` and `b` with any spaces or separators between them, such as `a.b` and `a b`. `(` is not an error. On: the dimmed text says regex. `.` matches any character. `(` is refused as a wrong pattern | |
| 37 | Check the top of the Logcat page | The menu bar is at the top: the device chooser at the left, the theme drop-down at the right. Under it, the top bar has two rows in three groups, with lines between them: Open files. Stream (Start and pause, then **New window** under them). Quick filter with the levels, then search. The rail is at the left | |
| 38 | Narrow the window to about 1200 px | The quick filter boxes shrink, tag first. Nothing overlaps | |
| 39 | While streaming, press **Save** (under Open files). Name the file | The system's save dialog starts with `logcat-….log`. The file has the whole stream so far. The status bar says "Saved … to …" | |
| 40 | Press **Save** with no stream running | The button is off. Its tooltip says why | |
| 41 | Tick three captures of past-streaming-data. Press the Explorer's **Save** icon. Name the file | One file holds all three, in the order of their names | |
| 41a | Tick a file of another folder, alone or with captures | The **Save** icon is off. It says that only past streaming data can be saved | |
| 42 | Save the file with the name of a ticked file | The app refuses. The file stays as it was | |
| 43 | Check the Explorer header | It shows Folder, **Open** and the save icon on the left. **Delete** is alone at the right edge | |
| 44 | Stream, then press **Stop**. Open the Explorer. Check the newest capture of past-streaming-data | The capture is no longer "in use". It has a checkbox | |
| 45 | Tick that capture, and press **Save**. Then tick it again, and press **Delete** | The save writes the file. The popup for **Delete** says that the log on screen is closed. After that, the log is empty, and the capture is gone | |
| 46 | Connect two devices. Stream one, then pick the other in the menu bar | A dialog asks "Changing device will stop the scrcpy, shell, and logcat. Are you sure?", with a dim line "From X to Y." | |
| 47 | Press **No** in that dialog | Nothing changes. The stream goes on, and the bar shows the first device | |
| 48 | Pick the other device again, and press **Yes** | The stream stops, and its lines stay. The bar shows the new device. Nothing starts by itself. **Start** streams the new device | |
| 49 | While the log streams, type a tag in the quick filter, then press **New window** | A second app window opens, with the same device and quick filter. Its status line says **Joining the log of the other window**, then it streams. Its log starts with the lines of the first window, with no line twice | |
| 50 | Press **Stop**, then **New window** | The new window opens the capture as a file. Its status line says that the other window had stopped its stream | |
| 51 | Open files, then check **New window** | It is off, and its tooltip says why | |
| 52 | Open files, with no search | There are no search results. The log goes down to the status line. The selected line is at the bottom of the side panel | |
| 53 | Search, then press the **×** of the search results | The search results open under the log, with all the width. **×** closes them, and the log takes all the height again. The text stays in the search field | |
| 54 | Turn on **Re**, search `(` | The search results open and say why the search was refused. Change the text: they close | |
| 55 | Click a line, then change the tab of the side panel. Drag the divider above the selected line | The selected line stays under both tabs. The divider changes its height, and the tab keeps room for its content | |
| 56 | In **Settings**, set **Max lines per message** to 4. Open a log with long messages | Long messages go on more lines under the message column, in the log and in the search results. A message that needs more than 4 lines ends with "…". The logcat widget does not change | |
| 57 | Set **Max lines per message in the widget** to 3 | Only the logcat widget changes | |
| 58 | Type 0, then 11, in one of the two settings | The page refuses each value and shows the reason | |
| 59 | With 10 lines, scroll with the wheel, the keys and the scrollbar, then press End | The scroll is smooth. At the end, the last row is at the bottom edge | |
| 60 | With 10 lines, click a search result far away in a large log | The log jumps to the line. The line stays in view when the rows above it arrive | |
| 61 | With 4 lines, click the second line of a message, then drag the edge of the tag column | The full row is selected. The messages wrap again at the new width, and the top row stays | |
| 62 | With 4 lines, stream from a device | The view follows the last line | |
| 63 | Turn **Table borders** on in **Settings**. Look at the Logcat page, with a search, and at the logcat widget, in a dark and a light theme | Thin lines separate the rows and the columns in all three tables. No text moves. A message of several lines has a line only under its last one | |
| 64 | With **Table borders** on, scroll, drag a column edge, select lines and give a filter a **Highlight** color | The lines stay in place under the header edges. The text stays easy to read | |
| 65 | Close the app and start it again | The two numbers and **Table borders** are the same | |
| 66 | On the Logcat page, drag one log from Finder (Explorer on Windows) over the window, then drop it on the log | **Drop to open logs** shows over the log. Its border gets stronger over the log. After the drop, the **Open files** dialog lists the file. The log on the screen stays until **Open** | |
| 67 | Drop several logs, one with a Korean name, then press **Open** | The dialog lists them by name. They open in that order | |
| 68 | Drop a folder on the log. Drop it again | The **Files** tab shows, with the folder as a root, one time. The log stays | |
| 69 | Drag a log over the window while a stream runs, while a large log loads, and with a dialog open. Drop it on the log | The sign does not show, and the drop does nothing | |
| 70 | Drop a log on the side panel, on the search results and on the Integrated page. Drag a log over the window, then leave the window | Nothing opens. The sign goes away | |

Items 24 to 34 and 46 to 50 need a device with USB debugging enabled.

### Scrcpy viewer

The automatic tests cover the protocol, the app's rules for touch and keys, the decoder, and the view in each state. They do not cover a real device. These checks need a device with USB debugging on, and the integrated desktop app. The mirror is the widget in the upper half of its window. The app starts the mirror by itself when one device is ready, so press **Stop** and **Start** to start it by hand. Use a release build:

```sh
cmake --preset macos-release && cmake --build --preset macos-release
build/macos-release/apps/integrated-desktop/iv_integrated_desktop
```

| # | Do | Expect | OK |
|---|---|---|---|
| 1 | Start the app with one device connected | The window appears at once. The menu bar lists the device and chooses it. The mirror starts by itself | |
| 2 | Press **Stop**, then **Start** | The area shows the three steps. Then the device screen appears in less than 3 seconds, with its own shape and bars at the sides | |
| 3 | Move the window edges | The picture keeps its shape, and is as large as the area allows | |
| 4 | Click an icon on the device, drag a list, and hold on an item | The device taps, scrolls, and shows the long-press menu | |
| 5 | Press on the picture and drag out of the window, past each edge, then release | The touch goes on at the edge, and ends on release. The device does not stay pressed | |
| 6 | Press on a bar at the side of the picture, then drag onto the picture | Nothing happens on the device | |
| 7 | Scroll the wheel and the trackpad over the picture | The device scrolls in the same direction | |
| 8 | Click the picture, then type text, Backspace, Enter and the arrow keys into a field on the device | The field receives them. A focus ring shows around the picture | |
| 9 | Type Korean text with an input method | The device receives the characters | |
| 10 | Press **Plugins**, then **Back**, **Home** and **Recents** in the **Navigation** card. Hold **Back** | The device does each. The toolbar has no buttons for these keys. A held **Back** stays held on the device until the release | |
| 11 | Turn the keyboard button off, click the picture, type | Nothing goes to the device. The ring and the words **Keys go to the device** go away | |
| 12 | Press **Stop** | The mirror ends. The picture goes, and the area shows **No mirror** | |
| 13 | Press **Start** again, then **Stop** and **Start** quickly, 5 times | Each start works. No stale picture or error shows | |
| 14 | Start a mirror, press on the picture and hold, then press **Stop** | The device shows no stuck touch | |
| 15 | Rotate the device during a mirror, from portrait to landscape and back. Or run `adb shell cmd window user-rotation lock 1`, then `adb shell cmd window user-rotation free` | The picture changes shape at once and fills the area with its own bars. No black bar shows inside the picture. The touch lands on the right place | |
| 16 | Rotate the device while you drag | The touch ends. No stuck touch remains | |
| 17 | Pull the cable during a mirror | The picture goes. The area shows **The mirror stopped.** with the reason | |
| 18 | Run `adb kill-server`, then start the app. Then start it with `--adb /nowhere` | The first starts a server. The second shows **adb not reachable** and **Retry** | |
| 19 | Connect a device that has not allowed this computer | The device list of the menu bar shows it in grey, with **not allowed on this computer** | |
| 20 | Open the list of displays | It shows the screens only, as `Display 0 (1920x1200)`. The built-in screen is first, with a chip that stands out. A display with another device name has a dimmed chip. A display with no device name has no chip and is last. The closed list shows the same text, with no chip. A virtual display, such as the one of another mirror, is not in the list | |
| 21 | If the device has a second physical screen, choose it | The mirror restarts with that display | |
| 22 | Start and stop 20 times, then check the device with `adb shell ls /data/local/tmp` and `ps` | No `scrcpy` server stays on the device | |
| 23 | Leave a mirror idle on a still screen, then check Activity Monitor | Processor use is low, and memory stays under 300 MB | |
| 24 | Delete `libopenh264-*` beside the program, then start a mirror | The mirror ends at once with **the video decoder is missing** | |
| 25 | Run `adb shell settings put system pointer_location 1`. Start a mirror. Press the hand button in the middle of the toolbar, then drag down on the picture | The button shows on, and the mouse is a hand over the picture. The device draws three lines side by side, in a row. After the release the button is off, and the next drag draws one line | |
| 26 | The same with a drag to the left, then one on a slant | Three lines one above the other, in a column. Then three lines on the slant, with the fingers across it | |
| 27 | Press the hand button, then drag from near the left edge of the picture | Three lines, all on the picture | |
| 28 | Press the hand button, then click the picture once without a drag | The device shows a tap of three fingers in a row | |
| 29 | Press the hand button twice, then drag | One line: the second press cancelled the swipe | |
| 30 | Press the hand button, then **Stop**. Start again and drag | One line. Then run `adb shell settings put system pointer_location 0` | |

### Web

This section lists the checks for the web viewer. Under Node, a fake `ivAdbHost` and a fake OPFS stand in for the browser. These checks need a real browser. You need the backend on `http://127.0.0.1:7878`. You also need a device with USB debugging enabled. The device is attached to the machine of the backend.

```sh
cd apps/web-common/server
npm run build
npm run serve          # https://localhost:8443/logcat-web/
```

Keep the browser console open. If a check fails, send what the console shows.

| # | Do | Expect | OK |
|---|---|---|---|
| 1 | Open the page | It loads as before. The rail at the left has **Logcat** and **Settings**. The menu bar is at the top, with your device selected and the theme drop-down at the right. Under it, the top bar has two rows, with **Start** and pause, then **New window** under them | |
| 1a | In the developer tools, set the network to **Slow 4G**, turn off the cache, and reload `logcat-web/index.html`. Then open `integrated-web/index.html` | Each page says `Loading… x / y MB` while it downloads. y is about 2.6 MB for `logcat-web/index.html`. Then the page starts. The **Network** tab shows only `.xz` files for the app, no `.wasm` or `.data` | |
| 2 | Open `/api/v3/transport/sessions` in another tab | One session. Its `transport` says `webrtc` or `websocket` | |
| 3 | Press **Start** | New lines appear, and the view follows them. The side panel names a `logcat-<number>.log` file | |
| 4 | Scroll up, or press pause. Then press it again | The view freezes while the line count grows. Then it follows again | |
| 5 | Filter, search, bookmark and copy while streaming | They work as they do with files. New filters read the stream again from its start | |
| 5a | Press Ctrl+F (⌘F on a Mac) with the page in focus | The search field in the second row of the top bar takes the keyboard. The browser's own find bar does **not** open | |
| 5b | Search `a.b` with **Re** off, then with **Re** on | Off: the words `a` and `b`, with any spaces or separators between them. On: `.` matches any character | |
| 5c | Stream, then press **Save** under Open files | The browser downloads a file `logcat-….log`, with every line so far. The status bar says "Saved … as …" | |
| 5d | Tick two captures of past-streaming-data. Press the Explorer's **Save** icon | The browser downloads one file, `combined.log`. It holds the two captures in the order of their names | |
| 5e | Open the page with no devices. Press **Save** with no stream running | The button is off. Its tooltip says why | |
| 5f | Save in Chrome, Firefox and Safari. Reload the page a day later | Each browser downloads the file. Safari is the browser that may refuse a download that comes late. The files made for it (`temp-save`) are gone after a day | |
| 6 | Press **Stop**, then **Start** | The lines stay after **Stop**. **Start** makes an empty log and a new file | |
| 7 | Start and Stop 15 times in a row | It keeps working | |
| 8 | Disconnect the device while streaming | **Stream stopped** appears, with the reason. The lines that arrived stay | |
| 9 | Stop the backend while streaming. Start it again. Press **Retry** if it is shown | The app shows a reason that makes sense. Then the devices return | |
| 10 | Add `?tunnel=websocket` to the address, and stream | The result is the same. The session says `websocket` | |
| 11 | Reload the page while streaming | The page comes back and can stream. The old session is gone from the list | |
| 12 | Hide the tab for 5 minutes while streaming | The stream goes on, with no gap | |
| 13 | Run the snippet below | There is one file for each stream that gave lines, with its size | |
| 14 | Stream a busy device for 10 minutes. Then change a filter | No lines are lost compared with `adb logcat`. Note how long the new filter takes, and the tab's memory | |
| 15 | Open files, with and without a stream before | Files load as before | |
| 16 | Rename `dist/web/logcat-web/host.js`, then reload the page | Files work. There are no device controls | |
| 17 | After 3 days, reload the page and run the snippet | The old captures are gone | |
| 18 | Stream, then pick another device in the menu bar. Press **No**, then do it again and press **Yes** | The dialog asks first. **No** changes nothing. **Yes** stops the stream and shows the new device | |
| 19 | While the log streams, press **New window** | A new tab opens `logcat-web/#fork=…`. It joins the log of the first tab, then streams. The `#fork=` part leaves the address | |
| 20 | Press **Stop**, then **New window** | The new tab opens the capture as a file | |
| 21 | Turn on the pop-up blocker, then press **New window** | The status line says that a new window could not open | |
| 22 | Open the page with no `host.js` | The menu bar shows the theme drop-down only. There is no device chooser, no **Start** and no **New window** | |
| 23 | Search, then press the **×** of the search results. Click a line, then change the tab | The search results show only while there is a search. The selected line stays at the bottom of the side panel, under both tabs | |
| 24 | Press **Settings** in the rail, then **Logcat** | The settings page shows **Appearance** and **Extensions**. The log is as you left it | |
| 25 | Set `window.ivPlugins` in `host.js` to the folder of `sdk/lua/examples/search-groups`, reload, then search with groups | The plugin is in **Extensions**, and it colors the groups | |
| 26 | Drag one log, then several, from Finder (Explorer on Windows) and from the download list of the browser. Drop them on the log | **Drop to open logs** shows over the log. The **Open files** dialog lists the files. **Open** loads them | |
| 27 | Drop a log of several GB. Watch the memory of the tab in the browser's task manager | The dialog shows at once. The memory does not grow by the size of the file | |
| 28 | Drop a folder on the log | The **Files** tab says that folders cannot be opened here. The log stays | |
| 29 | Drop a log on the side panel, and on another page of the app | Nothing opens. The browser does not leave the page | |

To list the captures, run this in the console:

```js
const folder = await (await navigator.storage.getDirectory()).getDirectoryHandle('temp-live-run');
for await (const [name, file] of folder.entries()) console.log(name, (await file.getFile()).size);
```

### Scrcpy web viewer

This section lists the checks for the scrcpy mirror in a browser. Under Node, a fake `VideoDecoder` and a fake `document` test `BrowserVideo`. These checks need a real browser. Use Chrome or Edge. Set up the backend, a device and the server as for the [web viewer](#web), then open `https://localhost:8443/integrated-web/`. The mirror is the widget in the upper half of the page. The page starts the mirror by itself when one device is ready, so press **Stop** and **Start** to start it by hand. Keep the browser console open. If a check fails, send what the console shows.

| # | Do | Expect | OK |
|---|---|---|---|
| 1 | Open the page with one device connected | It loads at once. The menu bar lists the device and chooses it. The mirror starts by itself | |
| 2 | Press **Stop**, then **Start** | The three steps show. Then the device screen appears, with its own shape | |
| 3 | Resize the browser window, and zoom the page to 125% and 80% | The picture keeps its shape, stays inside the area, and follows the area. It does not lag behind or leave a gap | |
| 4 | Click an icon on the device, drag a list, and hold on an item | The device taps, scrolls, and shows the long-press menu | |
| 5 | Press on the picture and drag out of it, past each edge, then release | The touch goes on at the edge, and ends on release. The device does not stay pressed | |
| 6 | Scroll the wheel and the trackpad over the picture | The device scrolls in the same direction | |
| 7 | Click the picture, then type text, Backspace, Enter and the arrow keys into a field on the device | The field receives them. A focus ring shows around the picture | |
| 8 | Type Korean text with an input method | The device receives the characters | |
| 9 | Press Cmd+W (Ctrl+W) and Cmd+R (Ctrl+R) with the picture in focus | The browser keeps these keys. The device does not receive them | |
| 10 | Rotate the device from portrait to landscape, then back | The picture changes shape at once and fills the area. No black bar shows inside the picture. The touch lands on the right place | |
| 11 | Open the display list in the top bar, with a mirror running | The list shows over the picture, and is not hidden by it. The picture still shows around the list: it is cut where the list is, and does not go. When the list closes, the whole picture shows at once | |
| 12 | Open and close the device list of the menu bar while a mirror runs | The same as 11 | |
| 13 | Press **Stop** | The mirror ends. The picture goes, and the area shows **No mirror** | |
| 14 | Press **Start** again, then **Stop** and **Start** quickly, 5 times | Each start works. No stale picture or error shows | |
| 15 | Pull the cable during a mirror | The picture goes. The area shows **The mirror stopped.** with the reason | |
| 16 | Open the page with `host.js` removed from `dist/web/integrated-web`, or with the backend off | The page loads. The menu bar says that adb is not reachable, and that the page has no devices. The console says that `host.js` did not load | |
| 17 | Open the page in a browser with no `VideoDecoder`, and start a mirror | The mirror ends at once with **the video decoder is missing** | |
| 18 | With a mirror running, open the console and run `document.getElementById('iv-video-1').style.display` | `block` while the picture shows, and `none` after **Stop**. While a list is open, it stays `block`, and `document.getElementById('iv-video-1').style.clipPath` starts with `path(` | |
| 19 | A decoder error. In the console, before **Start**, run `VideoDecoder.prototype.decode = function () { throw new Error('test') }`. Then press **Start** | The mirror ends at once. The area shows **test** under the message. Reload the page to undo it | |
| 20 | Leave a mirror running 10 minutes on a screen that changes | The picture stays smooth. The tab's memory, in the browser's task manager, does not grow | |
| 21 | Do rows 25 and 26 of the [desktop checks](#scrcpy-viewer) | The same results. The mouse is a hand over the picture while the button is on | |

### Terminal

The automatic tests cover the shell protocol, the emulator, the app's rules, the quick commands and the view in each state. They do not cover a real device. These checks need a device with USB debugging on, and the integrated desktop app. The terminal is the widget at the lower left of its window. The app starts the shell by itself when one device is ready, so press **Stop** and **Start** to start it by hand. Use a release build. Do not run Root or Unroot on a device that you cannot restart.

```sh
cmake --preset macos-release && cmake --build --preset macos-release
build/macos-release/apps/integrated-desktop/iv_integrated_desktop
```

| # | Do | Expect | OK |
|---|---|---|---|
| 1 | Start the app with one device connected | The window appears at once. The menu bar lists the device and chooses it. The shell starts by itself. With no saved quick commands, the quick bar says that there are none | |
| 2 | Press **Stop**, then **Start** | The prompt of the device shows in less than 2 seconds. The toolbar shows **as shell** | |
| 3 | Type `ls -l /` and press Enter | The listing shows, with colors where the device gives them | |
| 4 | Type `top`, watch it, then press `q` | The screen shows the full-screen program, and the prompt comes back after `q`. The old text is still in the scrollback | |
| 5 | Type `vi /sdcard/a.txt` if the device has `vi`. Type some text, then `:q!` | The editor works with the arrow keys and Escape. The prompt comes back | |
| 6 | Run `logcat -d` and wait | The text scrolls. The window stays responsive: you can still move it and press **Stop** | |
| 7 | Scroll the wheel up while text is on the screen, then type a letter | The view goes up in the scrollback. The typed letter takes it back to the bottom | |
| 8 | Drag over some text, then press Cmd+C (Ctrl+Shift+C). Paste into another app | The text pastes without the spaces at the end of each line | |
| 9 | Double-click a word, then triple-click a line | The word, then the line, is selected | |
| 10 | Copy a line from another app, click the screen, and press Cmd+V (Ctrl+V or Ctrl+Shift+V) | The text goes to the shell. A multi-line text runs line by line | |
| 11 | Run `sleep 100`, then press Ctrl+C | The command stops. On macOS, the Control key and C, not Cmd+C, stops it. Ctrl+C with a selection, off macOS, copies | |
| 12 | Right-click the screen | The menu shows **Copy**, **Paste**, **Select all** and **Clear scrollback** | |
| 13 | Resize the window, then run `stty size` | The answer is the rows and columns that fit the screen area. A full-screen program, such as `top`, fills the area, with no cut line | |
| 14 | Type Korean text with an input method | The shell receives the characters | |
| 15 | Press the pencil. Add a group **Test** with a color. Add a command with the label `ls` and the command `ls /system`. Press **Done** | The tab shows in the quick bar with its color | |
| 16 | Press the tab, then the command `ls` | The tab opens with the command. A click types `ls /system` and Enter. The screen has the focus and shows the bottom | |
| 17 | Add a command of three lines, then press it | Each line runs, in order | |
| 18 | Quit the app and start it again | The groups, the commands and the open tabs are there | |
| 19 | Press **Stop** | The shell ends. The text stays. **Start** shows again | |
| 20 | Type `exit` in a shell | The screen says **The shell ended (exit code 0)**. The text stays. **Start** works again | |
| 21 | Pull the cable during a shell | The screen says that the connection ended. The text stays | |
| 22 | Press **Root** on the car emulator or a `userdebug` device | The screen says **Restarting adbd as root** and the device's answer. After a few seconds a new shell starts below the old text, and the toolbar shows **as root** | |
| 23 | Press **Unroot** | The same, and the toolbar shows **as shell** | |
| 24 | Press **Root** on a device that cannot become root | The screen shows the device's answer as a note. The shell goes on | |
| 25 | Run `adb kill-server`, then start the app. Then start it with `--adb /nowhere` | The first starts a server. The second shows **adb not reachable** and **Retry** | |
| 26 | Run `cat` of a file of 50 MB or more on the device, and watch memory in Activity Monitor | The screen stays responsive. Memory stays under 300 MB | |
| 27 | Start and stop 20 times | No shell of the app stays on the device: check with `adb shell ps` | |

### Terminal web

This section lists the checks for the terminal in a browser. Set up the backend, a device and the server as for the [web viewer](#web), then open `https://localhost:8443/integrated-web/`. The terminal is the widget at the lower left of the page. The page starts the shell by itself when one device is ready, so press **Stop** and **Start** to start it by hand. Keep the browser console open. If a check fails, send what the console shows.

| # | Do | Expect | OK |
|---|---|---|---|
| 1 | Open the page with one device connected | It loads at once. The menu bar lists the device and chooses it. The shell starts by itself | |
| 2 | Press **Stop**, then **Start** | The prompt shows. The toolbar shows **as shell** | |
| 3 | Do checks 3 to 7, 9, 11, 13 and 14 of the desktop list | The same results. Use Ctrl and not Cmd | |
| 4 | Press Cmd+W (Ctrl+W) and Cmd+R (Ctrl+R) with the screen in focus | The browser keeps these keys. The shell does not receive them | |
| 5 | Select text, and press Ctrl+Shift+C | The text is on the clipboard | |
| 6 | Press Ctrl+V with text on the clipboard | The text goes to the shell | |
| 7 | Right-click the screen | The menu has **Copy**, **Select all** and **Clear scrollback**, and no **Paste** | |
| 8 | Add a group and a command, then reload the page | They are there. They are in the `localStorage` of the page, under the key `iv:default:terminal.quick` | |
| 9 | Press **Root**, then **Unroot** on the car emulator | As checks 22 and 23 of the desktop list | |
| 10 | Open the page with `host.js` removed from `dist/web/integrated-web`, or with the backend off | The page loads. The menu bar says that adb is not reachable, and that the page has no devices | |
| 11 | Close the tab during a shell, then check `adb shell ps` | No shell of the page stays on the device | |

### Plugins on the desktop

The automatic tests cover the Lua sandbox, the layout, the panel in a hidden window, the messages to the device, and the AAOS plugin's parts. They do not cover a real device or a real mouse. These checks need the integrated desktop app and a device with USB debugging on. A tablet is enough for the first three groups. The checks of the car service, rows 13 and 14, need an AAOS emulator or head unit. Use a release build, as for the [scrcpy viewer](#scrcpy-viewer).

| # | Do | Expect | OK |
|---|---|---|---|
| 1 | Start the app with no device, or press **Stop** in the mirror | The toolbar of the mirror has a **Plugins** button (panel-left) after the keyboard button. The panel is closed | |
| 2 | Start a mirror, then press **Plugins** | A window opens at the top left of the picture area, 300 wide. Its title bar has a grip, **Plugins**, the **Grid** and **Single** buttons, and **Reload**. **Grid** is selected at the first start. It shows the card **AAOS controls** with **CCP KNOB** (a knob, and the keys **Apps**, **Search**, **Back**) and **SWHL** (eight keys), the card **Navigation** (**Back**, **Home**, **Recents** in one row), and the card **Pointer** | |
| 3 | Press **Plugins** again | The window closes, and the picture is not changed. Open it again | |
| 4 | Drag the title bar over the picture, then past each edge of the area | The window follows the mouse, and stays inside the area. No touch goes to the device | |
| 5 | Drag the bottom right corner to make it small, then large | It is not smaller than 240 x 160, and not larger than the area. The cards scroll when they do not fit | |
| 6 | Make the app window smaller while the panel is at the right edge | The panel moves back inside the area | |
| 7 | Click an empty place in the panel, between two cards | Nothing goes to the device. The picture does not get a touch | |
| 8 | Click **Back** of the AAOS card on a tablet | The device goes back, as **Back** of the Navigation card does | |
| 9 | Click **Search** and **Vol+** on a tablet | The device opens its search, and the volume goes up. Hold **Vol+**: the volume goes up each repeat, and the key goes up when the mouse does | |
| 10 | Press the mouse on **Vol+**, move away from the button, and release | The key goes up at the release. The volume does not go on | |
| 11 | Press the mouse on **Vol+**, then press **Stop** | The key goes up. The device does not get a stuck key | |
| 12 | Press the mouse on **Vol+**, then switch to another window with the keyboard | The key goes up when the app loses the focus | |
| 13 | On an AAOS emulator: click the middle of the knob, the ring on each half, and each nudge | The center sends DPAD_CENTER. The ring turns the rotary one step, right for clockwise. A nudge moves the focus in its direction. `adb logcat` shows the `cmd car_service` calls | |
| 14 | On an AAOS emulator: click **Call**, **Mute** and **Voice** | The car service gets each key. `adb logcat` shows no error from the shell | |
| 15 | Click the picture, then type text | The text goes to the device, and the panel does not take the keyboard focus after a click on a part | |
| 16 | Press **Reload** in the title bar | The cards load again. No key stays held | |
| 17 | Put a folder `plugins/broken` beside the program, with `plugin.toml` (`id = "broken"`, `name = "Broken"`, `api = 1`) and a `panel.lua` with the text `panel.add(`. Start the app, and open the panel | The card **Broken** shows the error, with the file and the line. The AAOS card still works | |
| 18 | Fix `panel.lua` to `panel.add(ui.IconButton{ icon = "mic", text = "Mic" })`, then press **Reload** | The card **Broken** now shows a button. The app was not restarted | |
| 19 | Put a plugin with `while true do end` in `panel.lua` | The card shows an error about the instruction limit. The app stays alive | |
| 20 | Make `plugins/aaos` in the settings folder (macOS: `~/Library/Application Support/IntegratedViewer/IntegratedViewer/plugins/aaos`), with the id `aaos` and another name | After **Reload**, the card has the other name: a plugin of the settings folder replaces the one beside the program | |
| 21 | Stop the mirror with the panel open | The cards turn grey and take no input | |
| 22 | In Grid, drag the right side of the panel until it is about 600 wide, then 900 | At 600 there are two columns, at 900 three (when there are at least three cards). No card is wider than about 570. The buttons keep their shape | |
| 23 | Press **Single** | A drop-down shows under the title bar, with the first plugin. Only its card shows, at most 420 wide, in the middle | |
| 24 | Open the drop-down and choose **Pointer** | Only the Pointer card shows. The list shows the id of each plugin as a chip | |
| 25 | Close the app and start it again, then open the panel | Single is still selected, with **Pointer**. `plugins.panel.toml` in the settings folder has `mode = 'single'` and `chosen = 'pointer'` | |
| 26 | In Single, choose the plugin `broken` of row 17 | The drop-down has a red border and text, and the card shows the error | |
| 27 | Press **Grid** | A drop-down under the title bar reads **Shown: all N**, where N is the number of plugins. The cards start under it, at the same height as in Single | |
| 28 | Open it, uncheck **Pointer**, then **AAOS controls** | Each row has a check box. The list stays open after each click, and the cards of the two plugins go at once. The button reads **Shown: K of N**. The unchecked names are dim | |
| 29 | Click outside the list. Then press **Single** and open its drop-down | The list closes. Single still lists **Pointer** and **AAOS controls**, and shows either one when chosen | |
| 30 | Back in Grid, uncheck every plugin | The body says **No plugin is shown.** and **Check plugins in the list above.** A plugin with an overlay (Pointer) still draws on the picture | |
| 31 | Check **Navigation** again, leave the panel open, and close the app. Start it again | The panel is open at start, in Grid, with only the Navigation card. `plugins.panel.toml` has `hidden = [...]` with the unchecked ids, and `open = true` | |
| 32 | Close the panel, close the app, and start it again | The panel is closed at start. `plugins.panel.toml` has `open = false` | |
| 33 | Put the `touch-lab` example of API 2 in the plugins folder of the settings folder, and press **Reload** | Its card shows in Grid at once: a new plugin is checked. The unchecked plugins stay hidden | |

### Plugins on the web

These checks use the mirror of the integrated page in a browser, as the [scrcpy mirror checks on the web](#scrcpy-web-viewer). Put a folder of plugins in `dist/web/integrated-web/plugins`, and list it in `host.js` as `window.ivPlugins = ['plugins/my-plugin']`. The folder has a `plugin.toml` with `files = ["panel.lua"]`.

| # | Do | Expect | OK |
|---|---|---|---|
| 1 | Start a mirror, then press **Plugins** | The window opens over the picture, with the cards **AAOS controls**, **Navigation** and **Pointer**. The picture is visible around the window, and the window is not hidden by it | |
| 2 | Drag the window over the picture | The picture is cut where the window is, with no gap between them, and it follows the window with no lag | |
| 3 | Open the display list in the toolbar while the panel is open and over it | Both windows show over the picture. The picture does not show through either of them | |
| 4 | Close the panel | The whole picture shows at once | |
| 5 | In the console run `document.getElementById('iv-video-1').style.clipPath` with the panel open | It starts with `path(`. After the panel closes, it is empty | |
| 6 | Click **Back**, **Home** and **Recents** of the Navigation card, and **Vol+**, on a tablet | The same as on the desktop | |
| 7 | Press the mouse on **Vol+**, then leave the tab with Ctrl+Tab | The key goes up when the tab loses the focus | |
| 8 | Open the page with `window.ivPlugins` set to the folder of a plugin, with one card | The panel has the card of the aaos plugin and the card of that plugin | |
| 9 | Set `window.ivPlugins` to a URL that gives 404 | The page loads. The console says that the folder was skipped. The AAOS card shows | |
| 10 | Press **Reload** in the title bar | The cards load again from the page's data. A plugin that was changed on the server is not fetched again until the page is loaded again | |
| 11 | Press **Single**, open the drop-down over the picture, and choose **Pointer** | The list shows over the picture, not under it. Only the Pointer card shows | |
| 12 | Load the page again | Single is still selected, with **Pointer**. In the console, `localStorage.getItem('iv:default:plugins.panel')` has `mode = 'single'` | |
| 13 | Press **Grid**, open its drop-down over the picture, and uncheck **Pointer** | The list shows over the picture and stays open. The Pointer card goes | |
| 14 | Leave the panel open and load the page again | The panel is open at start, and Pointer is still hidden. `localStorage.getItem('iv:default:plugins.panel')` has `open = true` and `hidden = [ 'pointer' ]` | |

### Plugin platform

These checks use the two examples in `docs/features/plugin-platform/examples`: `touch-lab` (the overlay and fingers) and `device-lab` (streams and assets). On the desktop, copy both folders into the plugins folder of the settings folder. On the web, serve them with the host, and list them in `host.js` as `window.ivPlugins = ['plugins/touch-lab', 'plugins/device-lab']`. Do each check on the desktop and on the web, unless the row says one. Use a device with USB debugging on, and turn on **Pointer location** in its developer options.

| # | Do | Expect | OK |
|---|---|---|---|
| 1 | Start a mirror, and open the panel | The cards **POINTER** (it ships with the app), **TOUCH LAB** and **DEVICE LAB** show. The toolbar has the overlay button (`layers`) | |
| 1a | Move the mouse over the picture, then press on it | **Mouse** follows the mouse, in display pixels: near 0, 0 at the top left and near the size of **Display** at the bottom right. **Press** gives the point of the press, and the device's **Pointer location** shows the same point | |
| 1b | Press **Point** in the Pointer card, then click the picture at two places | **Point** stays lit. A ring and its position stay at each point. The card gives **Point:** with the last position. No touch goes to the device | |
| 1c | Press **Point** again | **Point** goes dark. A click on the picture goes to the device again | |
| 1d | Press **Region**, drag two rectangles on the picture, then press Esc | **Region** stays lit until Esc. Each rectangle stays, yellow, with its size under it. The card gives **Region:** with the corner and size of the last one, then `Region: cancelled` after Esc. Press **Clear**: the shapes go | |
| 1e | In touch-lab, press **Hold 3 s**, click a point, and press **Hold 3 s** again within the 3 s | The button is lit during the hold. The second press ends it: the finger goes up at once, and the ring goes | |
| 2 | Move the mouse over the picture | The touch-lab card shows the mouse position in display pixels. At the bottom right corner it is near the display size | |
| 3 | Press **Hold 3 s**, then click a point | A note at the bottom of the mirror names Touch lab and Esc. A ring shows at the point, and the device shows a finger there for 3 s. The ring then goes | |
| 4 | Press **Hold 3 s**, click a point, and in the 3 s drag on the picture with the mouse | The device shows two fingers: the held one, and the mouse's | |
| 5 | Press **Region**, and drag a rectangle | The rectangle and its size show while you drag, with the app's cross and no mouse pointer. After the release, a yellow rectangle stays, with its size under it | |
| 6 | Press **Region**, then Esc | The selection ends. No touch goes to the device | |
| 7 | Press the overlay button, then press it again | The shapes hide, then show | |
| 8 | Turn the device | The overlay clears. The shapes of a new region are on the right place | |
| 9 | Web: open the display list over a shape of the overlay | The list is over the shape: the shape does not show through it | |
| 10 | Press **Touches**, then touch the device's screen three times | The card shows `Touches: 3` | |
| 11 | Press **Touches** again | The card shows `Touches: stopped`. `adb shell ps -A \| grep getevent` shows no getevent of the app | |
| 12 | Press **Push** | The card shows `Push: Hello from the device lab plugin.` `adb shell ls -l /data/local/tmp/iv-hello.txt` shows `-rw-r--r--` | |
| 13 | Press **Read** | The card shows `Read: Hello from the device lab plugin.` | |
| 14 | Web: press **Read** with the network panel of the browser open | The first press fetches `/device-lab/data/hello.txt`. **Push** after it fetches it again or takes it from the cache | |
| 15 | Press **Touches**, then stop the mirror | Each card shows its title and `Starts with the mirror`. `adb shell ps -A \| grep getevent` shows no getevent of the app. The app does not freeze | |
| 16 | Start the mirror again | The cards come back as at the first start. The card shows `-` | |
| 17 | Press **Touches**, then pick another device in the device bar | The card shows `Touches: getevent ended`. The old device has no getevent of the app | |
| 18 | Start the second mirror, and open its panel | Each plugin has a card there too, and the Pointer card has its tools. A key of the Navigation card goes to the display of the second mirror | |
| 19 | Stop the second mirror | Its cards show `Starts with the mirror`. The cards of the first mirror do not change | |
| 20 | In the AAOS card, press a nudge of the rotary control | The device gets the nudge (a shell command over ADB) | |

The settings page uses the example `options-lab` too: copy it, or list it in `host.js`, as the others.

| # | Do | Expect | OK |
|---|---|---|---|
| 21 | Press the gear at the bottom of the rail, then Ctrl+1, then Ctrl+, (⌘, on macOS) | The settings page shows, with the gear marked, then the Integrated page, then the settings page again. The View menu is off on it | |
| 22 | Pick another theme in **Appearance: Theme** | The window takes the theme at once. The Theme drop-down of the menu bar shows the same one. The option has a mark at its left | |
| 23 | Pick a theme in the menu bar | **Appearance: Theme** shows it | |
| 24 | Move the mouse over **Theme**, and press **Reset to System** | The theme follows the system again, and the mark goes | |
| 25 | In **Options lab**, type 99 in **Video bit rate**, and press Enter | The field stays red, with `Must be from 1 to 40` under it. Type 12 and press Enter: the red goes, the mark shows, and the log of options-lab gets `hello: bitrate is 12` | |
| 26 | Tick **Verbose**, pick **Whole output** in **Output**, type 1.5 in **Scale** | Each change gives a log line, and with Verbose on, a line for each option | |
| 27 | Close the app and start it again | The options keep their values. Settings, Extensions, Log of options-lab: a new `started` line | |
| 28 | Type `pre` in the search | Only options with `pre` in the title, the description or the key show. The tree shows the count of each part, and hides a part with none. The plugin list and Reload are hidden | |
| 29 | Click **Options lab** in the tree | The list scrolls to its part, and the tree marks it | |
| 30 | In Extensions, turn **Pointer** off with its switch | Its dot goes grey, its card leaves the panels, and its tasks stop. The other plugins go on. After a restart it stays off | |
| 31 | Turn it on again | It loads again, with its card on each mirror that runs | |
| 32 | Put `error('broke')` as the first line of `options-lab/main.lua`, and press **Reload** | The row of options-lab has a red dot and `main.lua:1: broke`. Its options leave the tree. Its log has the error. Take the line out, and press **Reload**: it is back | |

The rail pages use two examples: `docs/features/plugin-platform/examples/components-lab` and `sdk/lua/examples/app-manager`. On the desktop, copy both folders into the plugins folder of the settings folder. On the web, list them in `host.js`, as the others. The option `--page plugin:components-lab/lab` opens the page at start.

| # | Do | Expect | OK |
|---|---|---|---|
| 33 | Look at the rail | **Components** (shapes) and **Apps** (package) show after **Logcat**, before the gear | |
| 34 | Click **Components** | The rail marks it. The page shows its title, then three sections with each kind of component. The View menu is off on it | |
| 35 | Click each control in **Components** | The log of components-lab (Settings, Extensions, Log) gets one line for each change: the new value, or `pressed` and `released` for **Normal**. Disabled controls are grey and do nothing | |
| 36 | Type in the text field, then click out of it | The log gets an `edit:` line at each key, and one `text:` line when you leave or press Enter | |
| 37 | Click **Apps**, then **Refresh** | The list shows the packages of the device. Type a part of a name in the filter: only matching rows stay | |
| 38 | Press **Start** on a row, then **Stop** | The app starts on the device, then stops | |
| 39 | Make the window short, so that the pages do not fit | **More** (`…`) shows. A click opens a menu with the other pages, and a pick opens the page | |
| 40 | Turn **components-lab** off in Extensions while its page shows | Its rail item goes, and the Integrated page shows | |

The overlay of the second mirror uses `touch-lab` and Pointer, with a layout that has two mirrors.

| # | Do | Expect | OK |
|---|---|---|---|
| 41 | Start both mirrors. In the Pointer card of the second mirror, press **Point**, and click the second picture | The ring and its position show on the second picture only. The card of the second mirror gives **Point:**; the card of the first mirror does not change | |
| 42 | In touch-lab on the second mirror, press **Hold 3 s**, and click a point | The second mirror's device display shows a finger there for 3 s. The note at the bottom names Touch lab on the second mirror only | |
| 43 | Draw a region on each mirror, then stop the second mirror and start it again | The region of the second mirror goes. The region of the first mirror stays | |
| 44 | Press the overlay button of the second mirror | The shapes of the second mirror hide. Those of the first mirror stay | |

The helpers use the example `helper-lab` on desktop, with `python3` on `PATH`. Its page is **Helpers** (terminal) on the rail. The log is in Settings, Extensions, Log of helper-lab.

| # | Do | Expect | OK |
|---|---|---|---|
| 45 | Press **Ping** | The page shows `ping: kind 2, HELLO HELPER`, then `ping: exit 0`. The log has `helper: echo.py: ready` and `helper: echo.py: 1 frames` | |
| 46 | Press **Speed** | The page shows `speed: 8 MB in … ms` with 20 Mbit/s or more | |
| 47 | Press **Script** | The page shows `script: hello from` the folder of helper-lab, `script: LAB_NAME is helper-lab`, then `script: exit 3`. The log has `helper: a line of the error output` | |
| 48 | Press **Missing** | The page shows `missing: not found:` and how many folders of `PATH` the app looked in | |
| 49 | Press **Speed**, and turn helper-lab off in Extensions before it ends | `ps -A \| grep echo.py` (Windows: Task Manager) shows no `echo.py` | |
| 50 | Windows: press **Ping** and **Script** | As on macOS. **Script** needs `sh` on `PATH`, such as the one of Git for Windows. With none, it gives `script: not found no interpreter of hello.sh on PATH` | |
| 51 | Web: list helper-lab in `host.js`, open **Helpers**, and press **Ping** | The page shows `ping: kind 2, HELLO HELPER`, then `ping: exit 0`. The log has `helper: echo-worker.js: ready, args lab` and `helper: echo-worker.js: 1 frames`. Only **Ping**, **Speed** and **Clear** show | |
| 52 | Web: press **Speed** | The page shows `speed: 8 MB in … ms` | |
| 53 | Web: press **Speed**, and turn helper-lab off in Extensions before it ends | The Workers of the page (the browser's tools, Sources or Threads) show no `echo-worker` | |

The packs use a pack of `helper-lab`. Make it from the source folder, so that `plugin.toml` is at its top: `cd docs/features/plugin-platform/examples/helper-lab && zip -r ~/helper-lab.ivplugin .`. On the desktop, do not load the examples with `--plugins` for these checks.

| # | Do | Expect | OK |
|---|---|---|---|
| 54 | Put `helper-lab.ivplugin` in the plugins folder of the settings folder, and press **Reload** in Extensions | **Helpers** shows on the rail. **Ping** and **Script** give the same lines as in checks 45 and 47. **Script** shows a folder in `plugin-cache` of the settings folder, such as `helper-lab-0f3a…` | |
| 55 | Press **Reload** again | The time of the folder in `plugin-cache` does not change: the pack is not unpacked again | |
| 56 | Make the pack again with another `title` in `plugin.toml`, put it in place of the old one, and press **Reload** | Extensions shows the new title | |
| 57 | Put a text file named `bad.ivplugin` in the plugins folder, and press **Reload** | Extensions lists `bad` as broken, with `the pack is not a zip file:` and the reason. The other plugins load | |
| 58 | Web: serve `helper-lab.ivplugin` with the host, list it in `host.js` as `window.ivPlugins = ['plugins/helper-lab.ivplugin']`, open **Helpers**, and press **Ping** | As check 51 | |

### Integrated view

This section lists the checks for the integrated view: one window with a menu bar, the scrcpy mirror, the shell terminal and the logcat. The automatic tests cover the rules of the menu bar, the hand-over of the device, and each widget in a hidden window. They do not cover a real device. These checks need a device with USB debugging on. Use a release build:

```sh
build/macos-release/apps/integrated-desktop/iv_integrated_desktop
build/macos-release/apps/integrated-desktop/iv_integrated_desktop --screenshot out.png   # draws the idle window, saves it, stops
build/macos-release/apps/integrated-desktop/iv_integrated_desktop --screenshot out.png --page logcat   # the Logcat page
build/macos-release/apps/integrated-desktop/iv_integrated_desktop path/to/*.log   # opens the files on the Logcat page
build/macos-release/apps/integrated-desktop/iv_integrated_desktop --screenshot out.png dark select --search sample path/to/a.log   # the Logcat page, set up
```

Words that do not start with `--` are files. The app opens them on the Logcat page, and starts no other feature by itself. After `--screenshot`, these words set up the Logcat page before the picture: a theme (`dark`, `light` or a theme name), `select`, `bookmark`, `filter`, `order`, `stream`, `pause`, `--quick TEXT`, `--search TEXT`, `--color-tag TEXT`, `--hide-tag TEXT`, `--from TIME` and `--to TIME` (the time filter) and `--lines N` (the max lines per message, 1 to 10). Files in a picture also show the Logcat page. A picture leaves no cache beside the files.

For the web page, set up the backend as for the [web viewer](#web), then open `https://localhost:8443/integrated-web/`. Use Chrome or Edge.

| # | Do | Expect | OK |
|---|---|---|---|
| 1 | Start the app with no device | The bar says **No device**. Each widget says to choose a device in the bar | |
| 2 | Connect a device | The bar lists it and chooses it. No widget starts | |
| 3 | Press **Start** in each of the three widgets | The mirror shows the screen. The shell shows a prompt. The log streams. All three use the same device | |
| 4 | Type in the shell, then click the mirror and type | Each widget gets the keys only while it has the focus | |
| 5 | In the logcat widget, type a word in **Message**, then stop typing | After a short pause the rows are filtered. The case button changes the match | |
| 6 | Right-click a log row | The menu has **Copy** only. It has no bookmark item. Ctrl+C or Cmd+C copies the rows | |
| 7 | With the widgets running, choose another device in the bar | A dialog says: Changing device will stop the scrcpy, shell, and logcat. Are you sure? | |
| 8 | Press **No**, press Escape, or click outside the dialog | The dialog closes. The device and the three widgets stay as they were | |
| 9 | Press **Yes** | The three widgets stop. The new device is chosen. A stopped widget stays stopped | |
| 10 | With nothing running, choose another device in the bar | No dialog shows. The device changes | |
| 11 | Stop only the shell, then choose another device, and press **Yes** | The dialog shows, with the old and the new device. **Yes** stops the mirror and the log. All three widgets then have the new device, and nothing starts | |
| 12 | Press **Root** in the shell toolbar | The toolbar shows **as root**. After **Unroot** it shows **as shell** | |
| 13 | Unplug the device | The bar says so. The widgets show their own error and offer **Retry** | |
| 14 | Drag the two splitters to each end | Each widget keeps its minimum size. No widget disappears | |
| 15 | Close and open the app | The quick commands of the shell, the recent values of the quick filter, and the filter list of the logcat are still there | |
| 16 | Web page: do rows 3 to 9 | The same as the desktop app | |
| 17 | Web page: resize the window and zoom the page to 125% and 80% | The picture stays inside the mirror area. It does not lag behind or leave a gap | |
| 18 | Connect one device, then start the app | Within a few seconds the mirror shows the screen and the shell shows a prompt. The log does not start | |
| 19 | Start the app with no device, then connect one within 30 seconds | The two widgets start by themselves when the device is ready | |
| 20 | Start the app with no device, wait 35 seconds, then connect one | Nothing starts. **Start** works | |
| 21 | With both running, unplug the device, then plug it in within 30 seconds | Both show their error. After the device is back, both start by themselves | |
| 22 | With both running, unplug the device and plug it in after 35 seconds | Nothing starts | |
| 23 | Press **Stop** in the mirror and in the shell, then unplug and plug in the device | Neither starts again | |
| 24 | In the shell, type `exit`, then unplug and plug in the device | The shell does not start again. The mirror does if it ran | |
| 25 | Press **Root** in the shell | The shell starts again by itself, as before. The mirror starts again by itself when the device is back | |
| 26 | Start the app with two devices ready | No device is chosen, and nothing starts. After a pick in the first 30 seconds, both start | |

#### Menu bar

These checks are for the title and the groups of the menu bar. Start the app with `--title "AAOS-48213"`. For the web page, set `window.ivTitle = "AAOS-48213"` in `host.js`.

| # | Do | Expect | OK |
|---|---|---|---|
| 1 | Look at the menu bar and at the name of the window or the tab | The title is at the left end, bold, in blue. **Device:**, a divider, **View** and **Theme:** are at the right end, with no icons. The window is named **AAOS-48213 — Integrated Viewer** | |
| 2 | Drag across a part of the title, then press ⌘C (Ctrl+C on Windows). Right-click it and choose **Copy** | Each copies what is selected. Typing does not change the title | |
| 3 | Start the app with a title of 100 letters | The title stops at 360 points. A drag past its end scrolls it. The tooltip shows all of it. The groups at the right end do not move | |
| 4 | Stream on the Logcat page, then press **New window** | The new window shows the same title | |
| 5 | On the Logcat page, rest the mouse on **View** | **View** is off. Its tooltip says **The Logcat page has no view settings** | |
| 6 | Stop the adb server, and keep it from starting | **Device:** says **adb is not reachable** in red, then **Retry** and the reason. A reason that does not fit ends with dots, and its tooltip shows all of it | |
| 7 | Web page: set `window.ivRemote = {}` in `host.js` | The console says that it does nothing now, and names the example plugin | |

#### Mirror display

These checks are for the display that a mirror keeps. Use a device with a second display, for example an AAOS device with a cluster display.

| # | Do | Expect | OK |
|---|---|---|---|
| 1 | On the Integrated page, choose the second display and press **Start**. Then disconnect the device and connect it again | The mirror starts again on the second display, not on the built-in display | |
| 2 | Do as in row 1, but connect the device with its second display off. Then, in less than 30 s, turn the display on | The mirror waits. The display button says **Display N, not on the device**, and the tooltip of **Start** gives the reason. About 2 s after the display comes on, the mirror starts | |
| 3 | Choose another device in **Device:** | The mirror goes to the built-in display of that device | |

#### Layouts

These checks are for the View panel of the Integrated page and the second mirror. Use a device with a second display. Do them on the desktop app, then on the web page.

| # | Do | Expect | OK |
|---|---|---|---|
| 1 | On the Integrated page, press **View** | The panel shows **Integrated layout** and the pictures of four layouts, two in a row: **Mirror, terminal, logcat** and **Two mirrors, terminal**, then **Two mirrors** and **Two mirrors, logcat**. A check and a blue frame mark **Mirror, terminal, logcat** | |
| 2 | Start the logcat stream. Then pick **Two mirrors, terminal** | The panel closes, with no question. A second mirror takes the place of the logcat widget. It takes the second display, and starts by itself. The stream goes on in the Logcat page | |
| 3 | While both mirrors run, pick **Mirror, terminal, logcat** | A dialog asks: **Changing the layout will stop Mirror 2 on …**, with the name of the second display. **No**, Esc and a click outside change nothing. **Yes** stops the second mirror and changes the layout | |
| 4 | Pick **Two mirrors, terminal**, then close the app and open it again | The app opens with two mirrors | |
| 5 | With **Two mirrors, terminal**, use a device with one display | The second mirror says **Choose a display**, and **Start** is off, with the reason. Choose **Display 0**: both mirrors can show it | |
| 6 | Web page: run both mirrors, open the plugin panel of each, then go to the Logcat page and back | Each picture is in its own place. The shapes of the plugins of each mirror are over that mirror only. Both pictures and their shapes go on the Logcat page, and come back | |
| 7 | Web page: with the second mirror stopped, pick **Mirror, terminal, logcat** | The picture of the second mirror goes with it | |
| 8 | Run `iv_integrated_desktop --screenshot out.png dark --layout two-mirrors-terminal` | The picture shows the second mirror at the lower right | |
| 9 | With **Two mirrors, terminal**, open the plugin panel of each mirror. Press a key button in the panel of the second mirror | Both panels show all the plugins. The key goes to the display of the second mirror only | |
| 10 | Set the first panel to **Single** and the second to **Grid**, and uncheck **Pointer** in the second. Leave the first panel open and close the second. Close the app and open it again | Each panel opens with its own choice. The first panel is open at start and the second is closed. Only the second hides Pointer | |
| 11 | Move the side splitter to the left. With the terminal stopped, pick **Two mirrors** | The second mirror has all the width under the first mirror. There is no side splitter. The top splitter stays where it was | |
| 12 | Start the terminal, then pick **Two mirrors, logcat** from **Mirror, terminal, logcat** | A dialog asks: **Changing the layout will stop the terminal.** **Yes** stops it. The second mirror is at the lower left, and the logcat widget at the lower right. The side splitter is where step 11 left it | |
| 13 | Run `iv_integrated_desktop --screenshot out.png dark --layout two-mirrors`, then with `--layout two-mirrors-logcat` | Each picture shows its layout | |

#### Mirror alignment

These checks are for the section **Picture alignment** of the View panel. Use a device with a portrait display, or a second display that is narrower than its area. Do them on the desktop app, then on the web page.

| # | Do | Expect | OK |
|---|---|---|---|
| 1 | On the Integrated page, open **View** | Under the layouts are a line and **Picture alignment**, with one row, **Mirror 1**. **Center** is marked | |
| 2 | Start the mirror. Click **Left**, then **Right**, then **Center** | The picture goes to the left edge, the right edge, then the middle, at once. The panel stays open. Up and down, the picture stays in the middle | |
| 3 | With the picture at the right, touch the picture, drag on it, and use the wheel on it. Click the bar at the left | The device gets each touch at the point under the mouse. A click on the bar does nothing on the device | |
| 4 | Open the plugin panel and show a plugin's shapes, with the picture at the left | The shapes are over the picture. The plugin panel stays at the top left of the area | |
| 5 | Pick **Two mirrors, terminal**, then open **View** | The picture of **Two mirrors, terminal** says **Mirror 1** and **Mirror 2**. The section has two rows: **Mirror 1** and **Mirror 2**. Their buttons line up. A click in one row moves only that mirror's picture | |
| 6 | Set the first mirror to **Left** and the second to **Right**. Pick **Mirror, terminal, logcat**, then **Two mirrors, terminal** again | The section has one row while the layout has one mirror. The second mirror comes back with **Right** | |
| 7 | Close the app and open it again | Each mirror has the alignment that it had | |
| 8 | Show a wide display, such as a cluster display, that fills the width of its area. Click each alignment | The picture does not move | |

#### Logcat page and fork

These checks are for the rail, the Logcat page and **New window**. Do them on the desktop app, then on the web page.

| # | Do | Expect | OK |
|---|---|---|---|
| 1 | Start a stream in the logcat widget. Type a tag in the quick filter. Press **Full view**, then the **Integrated** item of the rail, then press ⌘2 and ⌘1 (Ctrl+2 and Ctrl+1 on Windows) | The Logcat page and the widget show the same lines and the same quick filter. No line is lost, and nothing is read again. The mirror and the shell go on | |
| 2 | On the Logcat page, add a filter to the list and apply it. Go back to the Integrated page | The widget shows only the lines that pass, and a chip **1 filter**. A click on the chip opens the Logcat page with the filter list | |
| 3 | On the Logcat page, open files | Both pages show the files. **New window** is off, and its tooltip says why | |
| 4 | While the log streams, press **New window** | A new window opens on the Logcat page, with the same device and quick filter. Its status line says **Joining the log of the other window**, then it streams. Its log starts with the lines of the first window, with no line twice and none missing at the join | |
| 5 | Press **Stop** in the first window, then **New window** | The new window opens the capture as a file. Its status line says that the other window had stopped its stream | |
| 6 | Press **New window**, then close the first window at once | The new window has the whole capture of the first window, then its own stream | |
| 7 | Press **New window** twice | Two windows open. Each joins the log | |
| 8 | Web page: turn on the pop-up blocker of the browser, then press **New window** | The status line says that a new window could not open | |
| 9 | Web page: reload a fork tab | It starts as a plain page: the fork is not done again | |
| 10 | Web page: show the Logcat page while the mirror runs | The picture of the mirror does not show over the Logcat page. It comes back on the Integrated page | |
| 11 | Web page: stream, then press **Save** on the Logcat page | The browser downloads the log. The status line says it was saved | |

#### Suggestions and the Plugins tab

These checks are for the PID finder and the **Plugins** tab. Open a log of an Android boot, which has `Start proc` lines. Do them on the desktop apps, then on the web pages. On the web, use Safari and Chrome, because the keyboard after a click depends on the browser.

| # | Do | Expect | OK |
|---|---|---|---|
| 1 | On the Logcat page, click the **PID** field. Type a part of a tag, such as `activity` | The rows under **Tags** have the number of PIDs and of lines. The log does not change while you type and wait | |
| 2 | Click a row | The word becomes `^<PID>$`, joined by `\|` for more than one. The log shows only the lines of these PIDs. The field keeps the keyboard, with the cursor at the end | |
| 3 | Type `\|` and a part of a package. Select a row with Down, and press Enter | The rows under **Packages** say that they are a guess. Only the last word changes | |
| 4 | Type the full name of a tag with more than one PID | Each PID has a row under the name. A click takes that one only | |
| 5 | Type a tag with one wrong character | The row has the chip **Did you mean** | |
| 6 | Type a word in the **TID** field | Only tags show, with TIDs | |
| 7 | Add a filter, and type a tag in its **PID** field. Click a row. Then select a row with the keys and press Enter | The rows show in front of the dialog. The dialog stays open | |
| 8 | In the integrated app, do rows 1 and 2 in the logcat widget | The same | |
| 9 | Stream from a device. Type a tag again and again for 20 seconds, and scroll | New tags show after some seconds. The scroll stays smooth | |
| 10 | Turn off **Recent values** on the Settings page. Use the quick filter and the search | No recent values show. The suggestions show. After you turn it on, the values from before are there | |
| 11 | Click **PID**, then **TID**, then **Tag** in the top bar, also with the Tab key. Then click a case button at the right of the wide field | Each field gets wider while you are in it, and the message gets narrower. A long text shows from its start when it fits. The case button takes the click | |
| 12 | Open the **Plugins** tab of the side panel | The section **PID finder** is open. It lists 20 processes, under the header **PID**, **Package, or top tag**, **Lines**. A single click on one does nothing. A double click adds its PID to the quick filter. Type a part of a package in its search field: the list narrows at each key, and the field keeps the keyboard | |
| 13 | Add a second plugin with a logcat panel, such as `sdk/lua/examples/tag-suggestions` | Both sections are closed, if you did not open one before. **Shown** hides a section. A restart keeps the open and the hidden sections | |
| 14 | Turn off the PID finder on the Settings page | The **Plugins** tab goes, if no other plugin has a panel. The PID field applies after a pause again | |
| 15 | Use an input method, such as Vietnamese or Japanese, in the **Message** field | The text is correct, as before | |

#### Buttons that a site adds (web)

These checks are for the integrated web page. Open the browser console on the page.

| # | Do | Expect | OK |
|---|---|---|---|
| 1 | Run `ivNav.addButton({icon: 'house', title: 'Home'}, () => console.log('home'))` | A button with a house icon and **Home** shows under the **Logcat** item, a little apart from it. It is not marked | |
| 2 | Click it | The console says `home`. The page does not change. Hover shows a tooltip, **Home** | |
| 3 | Run `const off = ivNav.addButton({icon: 'volume-2', title: 'Sound'}, () => {})`, then `off()` | The second button shows, and then goes. The first stays | |
| 4 | Add a button with the icon `no-such-icon` | The button shows a question mark. Nothing else changes | |
| 5 | Add a button with a long title, such as `A very long title` | The title ends with dots. The tooltip has all of it | |
| 6 | Add a button whose function throws, and click it | The console shows the error. The page goes on, and other buttons still work | |
| 7 | Run `ivNav.addButton({icon: 'house'}, () => {})` | It throws a `TypeError`. No button shows | |
| 8 | In `host.js`, add a button, then load the page | The button shows as soon as the viewer starts | |
| 9 | Click a button while the Logcat page is shown | The function runs. The Logcat page stays | |

### Logs of a server

These checks use the example plugin [remote-logs](../sdk/lua/examples/remote-logs/README.md) and the example host. Its README tells how to start the host and add the plugin. Do each check on the desktop and on the web, unless the row says one. On the web, do the checks of **Save** in Chrome, Firefox and Safari.

| # | Do this | The result | OK |
|---|---|---|---|
| 1 | Open **Tickets**, type the ticket, and press **Download** | The bar fills. Then the Logcat page shows the log, and the status line has the name of the ticket | |
| 2 | Filter, search and scroll, then press **Save** | Desktop: the save dialog opens, and the file is the log. Web: the browser downloads `android-logs.log`. The status line says "Saved" | |
| 3 | Desktop: press **Save**, then close the dialog | No message shows. **Save** is on again | |
| 4 | Press **Read on server** | The log shows. Filters, search and bookmarks work as with a file | |
| 5 | Press **Save** | The browser opens the link of the server in a new tab, and downloads `android-logs.log`. If it blocks the tab, the status line says "Not saved: blocked" | |
| 6 | Copy more than 100,000 rows of the log of the server | The copy is complete | |
| 7 | Open a file of your own, then press **Read on server** again | Each log shows, with the same filters | |
| 8 | Stop the host while the log of the server shows | The app says that the connection is lost. Your own files still open | |
| 9 | Type a ticket that the server does not have | The page says "Not opened: no ticket …" | |
| 10 | Web: in the developer tools, compare the memory of a log of the server with that of the same log downloaded | Note both numbers | |
| 11 | Open the ticket with both buttons. Look at the **Files** tab | There are two roots `android-logs`, each with its logs. The downloaded one has **trash**, and the other has **x** | |
| 12 | Open a file of your own. Then tick `log01` of the root with **x**, and press **Save** in the **Files** tab | Only `log01.log` downloads. Your file stays on screen | |
| 13 | Press the **open** button of a root, double-click one log, then tick two logs and press **Open** | All logs, one log and two logs show, with no dialog | |
| 14 | Tick a log of a root and a past stream | **Open**, **Save** and **Delete** are off, and the tooltip tells why | |
| 15 | Close the app, or reload the page | The downloaded root comes back and opens, with no new download. The other root does not | |
| 16 | Press **trash**, then **Delete** | The root goes away, and its log closes. After a restart, it does not come back. On Windows, no error shows | |
| 17 | Web: add the `host.js` lines of the section "A link to a ticket" of the README, and open the page with `?ticket=android-logs` | The log of the server shows with no press. **Tickets** has the ticket in its field. A reload opens it again | |
| 18 | Web: open the page with `?ticket=none` | The page **Tickets** shows, with "Not opened: no ticket …" | |
| 19 | Web, with a device: on that page, start a stream, then press **New window** | The new tab continues the stream. The ticket does not open there | |

### VSCode

This section lists the checks for the VSCode extension. `npm test` in `apps/vscode` covers the relay of the tab, the app in WebAssembly, and the engine. It does not cover the drawing of the page, or the VSCode API. Try the package as a user receives it:

```sh
cmake --build --preset macos-release   # or linux-musl-release, windows-release
(cd sdk/typescript && npm run build)
(cd apps/vscode && npm run package)
code --install-extension apps/vscode/ivlogcat-vscode-<target>-0.1.0.vsix
```

You can also run **Log Viewer extension** from Run and Debug (F5) while you change the code.

| # | Do | Expect | OK |
|---|---|---|---|
| 1 | Click the **Log Viewer** icon in the Activity Bar | The **Viewers** view shows **Open Files…**, **Open Folder…** and **Stream from Device…**. No tab opens | |
| 2 | Press **Open Files…**. Choose three logs | One tab opens. The tree shows it with its three files | |
| 3 | Select files in the Explorer. Then choose **Open in Log Viewer** | One tab opens with those files. For a folder, the tab shows the files in it | |
| 4 | Choose **Open With… → Log Viewer** on a `.log` file | The file opens in a tab | |
| 5 | Scroll with the trackpad and a wheel. Drag the scrollbar to both ends | Scrolling is smooth. The first and last line are reached | |
| 6 | Click, Shift-click, press ⌘C, and paste elsewhere | The pasted lines match the files | |
| 7 | Right-click a row. Then right-click a selection of rows | The page's menu uses VSCode's colors. It shows **Copy 1 line** and **Bookmark line**. For a selection, it shows only **Copy N lines**. Both items work. Escape, or a click elsewhere, closes the menu | |
| 8 | Press ⌘F in the tab | The search field takes the focus. VSCode's find does not open | |
| 9 | Add, edit, untick and remove filters. Use a quick filter | As in the desktop app | |
| 10 | Switch to a source file, then switch back | The tree keeps the tab, and selects it again | |
| 11 | Hide a tab, then show it again | The rows and the selection stay the same | |
| 12 | Use a light theme, then a high-contrast theme | The tab follows the theme | |
| 13 | Run **Developer: Reload Window** | The tab of files comes back, with its files | |
| 14 | Kill `iv_logcat_host` from a terminal | The tab says so. It offers Reopen | |
| 15 | Choose **Stream from Device…** with a device or an emulator | A quick pick shows the devices. Rows stream in | |
| 16 | With no device, press **Look again** in the pick. Then connect a device | The pick comes back with the device | |
| 17 | Hide the streaming tab | The status bar shows the recording. Clicking it shows the tab | |
| 18 | Use Pause, Resume, Stop and **Save Capture As…** | As in the desktop app. The saved file opens | |
| 19 | In a Remote-SSH window, stream from the remote machine's emulator | As in row 15 | |

Measure these, and write the results in the VSCode `DESIGN.md`:

| What | How | Result |
|---|---|---|
| Scroll, from wheel to drawn | Scroll a large log. Then run **Log Viewer: Show Scroll Timings**. The output channel **Log Viewer** shows the median, p95 and worst. | |
| Opening | Open a large log. The output channel shows `opened: first rows after … ms` and `… lines loaded after … ms`. The times count from when the tab was made. | |
| Memory of one tab | Measure in Activity Monitor, before and after opening: **Code Helper (Renderer)** of the webview, `iv_logcat_host`, and **Code Helper (Plugin)**, the extension host | |
| Memory of three tabs, shown and hidden | As above | |
| Idle | Leave the window open with tabs in it. Then check Activity Monitor | No processor use |
