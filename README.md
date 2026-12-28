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
- [ ] Integrated Shell: the shell of a device, in the integrated app
- [ ] Scrcpy viewer: the screen of a device, with touch and keys, in the integrated app

Apps:
- `iv_integrated_desktop` (Windows / MacOS): the scrcpy viewer, the shell and the full logcat viewer in one window
- `iv_logcat_desktop` (Windows / MacOS): the logcat viewer alone, with its settings page and plugins
- `integrated-web/index.html` and `logcat-web/index.html` (web via WASM): the same two apps

## Build

Needs CMake 3.28 or later, Ninja and a C++23 compiler. The desktop app builds only on macOS with Apple silicon, and on Windows.

```sh
cmake --preset macos-debug
cmake --build --preset macos-debug
ctest --preset macos-debug
build/macos-debug/apps/integrated-desktop/iv_integrated_desktop
```

[docs/development.md](docs/development.md) tells you how to build, test and package each target: desktop, web, VSCode, the engine program and the SDKs.

See [docs/index.md](docs/index.md) for what the tool does and its features, [docs/development.md](docs/development.md) for building and testing, and [STYLE.md](STYLE.md) for the code style.

## License

[MIT](LICENSE).
