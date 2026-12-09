# Integrated Viewer

Support tool for android development, based on `Dear ImGUI` framework and `Elm Architecture`

Features:
- [ ] Logcat Viewer
  - [ ] Filter
  - [ ] Bookmark
  - [ ] Search
  - [ ] Device Selection
  - [ ] Streaming Log
  - [ ] Open Logcat files
- [ ] (Plan only) Integrated Shell
- [ ] (Plan only) Scrcpy viewer

Target platform:
- Desktop (Windows / MacOS)
- Web via WASM

## Build

Needs CMake 3.28 or later, Ninja and a C++23 compiler. The first configure downloads dependencies, including SDL3 and Dear ImGui for the interface.

```sh
cmake --preset macos-debug
cmake --build --preset macos-debug
ctest --preset macos-debug
```

Other presets: `macos-release`, `macos-asan`, `macos-tsan`. The `windows-*` presets are not yet verified.

The two sanitizer presets need Homebrew LLVM (`brew install llvm`): Apple Clang 17's sanitizer runtimes hang or crash on macOS 26.

Try the command-line tool. It loads log files, oldest first, counts their lines and rows, and can print some rows, each as written in its file. A row is a line that parses, and rows are numbered from 0:

```sh
build/macos-debug/apps/cli/iv_cli tests/data/Sample.log
build/macos-debug/apps/cli/iv_cli --rows 1 2 tests/data/Sample.log
build/macos-debug/apps/cli/iv_cli --negative --tag MNLD --positive --level IW --message-i sample \
    --rows 0 20 tests/data/Sample.log
build/macos-debug/apps/cli/iv_cli --search-i warning --rows 0 20 tests/data/Sample.log
```

`--positive`, `--negative`, `--color` and `--quick` start a filter, and the conditions after it belong to it: `--level`, `--pid`, `--tid`, `--tag`, `--message`. All but `--level` take a regular expression, found anywhere in the field; `--tag-i` and `--message-i` ignore case. A printed row ends with the numbers of the color and positive filters that match it, counting filters in the order given. `--search` takes a regular expression, matched against each line the filters show, as written (`--search-i` ignores case). It prints the number of hits, and `--rows` then prints hits instead of rows. Run `iv_cli` without arguments for the details.

Devices, over ADB (macOS for now). `devices` lists them, and `logcat` prints the log of one as it comes, from its newest line on. The ADB server is started if need be, with `adb` found through `--adb PATH`, `ANDROID_HOME`, the Android Studio SDK or `PATH`:

```sh
build/macos-debug/apps/cli/iv_cli devices
build/macos-debug/apps/cli/iv_cli logcat            # or: logcat SERIAL, if several are ready
```

The desktop viewer. Open files with its button, or name them on the command line. Use a release build for real logs:

```sh
build/macos-debug/apps/desktop/iv_desktop
cmake --preset macos-release && cmake --build --preset macos-release
build/macos-release/apps/desktop/iv_desktop path/to/*.log
```

To stream a device's log, pick it next to **Open files** and press **Start**. The ADB server is started if need be; `--adb PATH` names the `adb` to use. Each stream is also written to `temp-live-run/` beside the program, where files older than 3 days are deleted at start.

The top bar has the level buttons and two tabs. **Quick filter** narrows the log by PID, TID, tag and message, on Enter or once typing pauses. **Search** lists the lines matching a regular expression; click one to jump to it. Filters are on the left (**+** adds one, double-click edits it), with the bookmarks and the open files under them. ⌘C copies the selected lines. Right-click a line to copy or bookmark it. Filters and bookmarks are not kept between runs yet. `--screenshot FILE.png` draws one picture in a hidden window, as the tests do.

The web viewer, built with Emscripten (`EMSDK` set) and served by a small Vite project that is also its host site. The host gives the viewer its devices, through a backend at `http://127.0.0.1:7878`; without one, files still work:

```sh
cd apps/web/server
npm install
npm run build           # the viewer and host.js, into dist/web
npm run serve           # https://localhost:8443; serve:plain for http://localhost:8080
npm test                # the host's specs
```

The UI gallery, which will show every component of the interface. It has pages for the design tokens, the log table with 75 million made-up rows, and the other components, each in both themes. It reads the fonts from `assets/` beside the program, where the build copies them:

```sh
build/macos-debug/apps/ui-gallery/iv_ui_gallery
build/macos-debug/apps/ui-gallery/iv_ui_gallery --screenshot gallery.png light   # hidden window, one picture
```

Some tests draw the gallery and the viewer in a hidden window, so `ctest` needs a desktop session.

Test logs and the Python scripts, using [uv](https://docs.astral.sh/uv/):

```sh
uv run scripts/log_gen.py build/logs --size 10G --files 100   # a new or empty folder
uv run scripts/evict_cache.py build/logs                      # macOS: next read is from the disk
uv run pytest                                                 # tests of the scripts
```

Benchmark a load, in a release build. It checks the counts and every row it fetches:

```sh
cmake --preset macos-release && cmake --build --preset macos-release
uv run scripts/evict_cache.py build/logs                      # so the load reads the disk
/usr/bin/time -l build/macos-release/bench/iv_bench build/logs  # time -l reports peak memory
```

`--filters none|plain|mixed|sparse` loads through a fixed filter set ([bench/FilterSets.h](bench/FilterSets.h)), `--search RE` then times a search, and `--rows`, `--workers`, `--buffers` and `--block-size` change the sizes. The defaults are the settings the command-line tool uses. Run `iv_bench` without arguments for all options.

Code checks, using `clang-format` and `clang-tidy` (`brew install llvm`):

```sh
cmake --build --preset macos-debug --target format        # rewrite files
cmake --build --preset macos-debug --target format-check
cmake --build --preset macos-debug --target tidy
```

See [docs/INTENT.md](docs/INTENT.md) for the requirements, [docs/DESIGN.md](docs/DESIGN.md) for the design, [docs/ROADMAP.md](docs/ROADMAP.md) for the milestones and [STYLE.md](STYLE.md) for the code style.

## License

[MIT](LICENSE).
