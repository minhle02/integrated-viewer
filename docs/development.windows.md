# Development on Windows

This guide tells you how to build and test the project on Windows. The general guide is [development.md](development.md). Read it first for the tools, the tests and the code checks.

## State

The `windows-debug` and `windows-release` presets build on Windows. The CI pipeline builds `windows-debug` and runs all its tests for each pull request. One test fails: `desktop_draws_a_search` does not end on Windows. See [Branches and CI](development.md#branches-and-ci).

## What builds for Windows

This section lists the Windows presets.

| Preset | Builds | Compiler |
|---|---|---|
| `windows-debug` | Everything, for Windows, with debug information | MSVC |
| `windows-release` | Everything, for Windows. Use it to judge speed and memory. | MSVC |
| `windows-profile` | `windows-release` with symbols and a `.pdb`, for a profiler | Clang, with its GNU-style driver |
| `windows-xwin` | A cross-build from macOS or Linux, with Clang and the MSVC files that `xwin` downloads | Clang. Not set up. |

## Tools

This section lists what you need on Windows.

| Tool | For |
|---|---|
| Visual Studio, or the Visual Studio Build Tools, with the C++ workload | MSVC and the Windows SDK |
| CMake 3.28 or later, and Ninja | every build |
| LLVM (Clang) | `windows-profile` only |
| Node.js and npm | the VSCode extension and the TypeScript SDK |

Run all commands from a **Visual Studio developer prompt**. The prompt sets the paths that MSVC and the linker need.

## Build and test

This section gives the usual cycle on Windows.

```sh
cmake --preset windows-release
cmake --build --preset windows-release
ctest --preset windows-release
build\windows-release\apps\integrated-desktop\iv_integrated_desktop.exe
```

These tests build only on macOS and Linux, because they use POSIX calls:

- `MappedFileTest`, `ProcessServerLauncherTest` and `StdioPipesTest` in the platform tests.
- `iv_engine_program_tests`, which runs `iv_logcat_host` as a process.

## Release files

This section lists what a Windows release contains.

- **Desktop:** `build\windows-release\apps\integrated-desktop\iv_integrated_desktop.exe`, and beside it the `assets\` and `plugins\` folders, `openh264-2.6.0-win64.dll` and `scrcpy-server-v4.1`. The build links the C runtime statically. So the app needs nothing from the machine except Windows itself, and you can give it as a plain, unsigned zip, with no installer.
- **VSCode:** the `win32-x64` package, with `build\windows-release\apps\logcat-engine\iv_logcat_host.exe` in its `bin\` folder. In VSCode, `.vscode/launch.json` finds the engine at that path on Windows.

```sh
cd apps\vscode
npm run package
```

Do not make the Linux packages of the extension on Windows. There, the engine loses its executable mode.

## Notes on the Windows build

This section lists the settings that the Windows build uses.

- The desktop apps use the Windows subsystem, so no console window opens behind the app. `cmake/WindowsGuiApp.cmake` sets this. It also sets the entry point back to `mainCRTStartup`, because the apps define `main`, not `WinMain`.
- When the app crashes, it writes `iv_integrated_desktop_crash.log` beside the program and shows a message box with the same text. The handlers cover a crash of the system (such as an access violation) and an exception that nobody catches (`CrashReport`).
- Abseil uses the static C runtime (`ABSL_MSVC_STATIC_RUNTIME`), to match the rest of the build.
- `windows-profile` adds CodeView debug information and a `.pdb`. Then samply, WPA or Visual Studio can show the names of functions.
- Windows does not delete a file that a program holds open. The explorer then shows an error from the system, not "in use".

## Not verified on Windows

This section lists what nobody checked on Windows yet.

- `scripts/evict_cache.py` works only on macOS. A load time "from the disk" needs another way to empty the file cache.
- The speed of the pipes between the VSCode extension and `iv_logcat_host`.
- Windows paths in the VSCode extension.
- The `windows-xwin` cross-build. Nobody ran it on Windows, and the macOS machine has no `xwin`.
