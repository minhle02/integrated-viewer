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

Needs CMake 3.28 or later, Ninja and a C++23 compiler.

```sh
cmake --preset macos-debug
cmake --build --preset macos-debug
ctest --preset macos-debug
build/macos-debug/apps/logcat-desktop/iv_logcat_desktop
```

[docs/development.md](docs/development.md) tells you how to build, test and package each target: desktop, web, VSCode, the engine program and the SDKs.

See [docs/index.md](docs/index.md) for what the tool does and its features, [docs/development.md](docs/development.md) for building and testing, and [STYLE.md](STYLE.md) for the code style.

## License

[MIT](LICENSE).
