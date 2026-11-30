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

Needs CMake 3.28 or later, Ninja and a C++23 compiler. The first configure downloads dependencies.

```sh
cmake --preset macos-debug
cmake --build --preset macos-debug
ctest --preset macos-debug
```

Other presets: `macos-release`, `macos-asan`, `macos-tsan`. The `windows-*` presets are not yet verified.

The two sanitizer presets need Homebrew LLVM (`brew install llvm`): Apple Clang 17's sanitizer runtimes hang or crash on macOS 26.

Try the command-line tool, which loads log files, oldest first, and counts their lines and rows:

```sh
build/macos-debug/apps/cli/iv_cli tests/data/Sample.log
```

Code checks, using `clang-format` and `clang-tidy` (`brew install llvm`):

```sh
cmake --build --preset macos-debug --target format        # rewrite files
cmake --build --preset macos-debug --target format-check
cmake --build --preset macos-debug --target tidy
```

See [docs/INTENT.md](docs/INTENT.md) for the requirements, [docs/DESIGN.md](docs/DESIGN.md) for the design, [docs/ROADMAP.md](docs/ROADMAP.md) for the milestones and [STYLE.md](STYLE.md) for the code style.
