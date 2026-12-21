# Log Viewer for VSCode

Opens Android logcat files and device streams in editor tabs. Each tab runs its
own `iv_logcat_host`, and draws the app (in WebAssembly) with the theme's colors.
Design: [docs/features/vscode/DESIGN.md](../../docs/features/vscode/DESIGN.md).

## Build and run

The engine comes from the release preset of the machine: `macos-release`,
`linux-musl-release` (static, so one binary runs on every distribution), or
`windows-release`.

```sh
cmake --preset macos-release && cmake --build --preset macos-release --target iv_logcat_host
(cd sdk/typescript && npm install && npm run build)
cd apps/vscode
npm install
npm run build     # dist/
npm test          # takes the program of the preset, or IV_ENGINE_PROGRAM
```

## Packages

One `.vsix` for each platform, with that platform's `iv_logcat_host` in `bin/`:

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

The script checks that the engine is a program for the target (from its
header). A target other than the machine's needs `--engine`: for example the
musl build of `scripts/linux_build.sh musl arm64`, which stays in the Docker
volume `iv-linux-musl-arm64`:

```sh
docker run --rm -v iv-linux-musl-arm64:/build alpine \
  cat /build/apps/logcat-engine/iv_logcat_host > iv_logcat_host
```

Package for Linux on Linux or macOS: on Windows the engine loses its
executable mode. Only `darwin-arm64` has been packaged and tried so far.

The checks to do by hand are in
[docs/development.md](../../docs/development.md).

To try it, open the repository in VSCode and run **Log Viewer extension** from
Run and Debug (F5). It builds the extension, and starts a window with it, which
finds `iv_logcat_host` through `IV_ENGINE_PROGRAM`, set in `.vscode/launch.json`
for each OS to the preset's build.

## Ways in

- The **Log Viewer** icon in the Activity Bar: its tree lists the viewer tabs of
  the window and their files, and offers **Open Files…** and **Open Folder…**.
- **Open in Log Viewer** in the Explorer's menu, on files or folders: those
  selected open together, in one tab.
- **Open With… → Log Viewer** on a `.log` or `.logcat` file.

A tab of files comes back after **Developer: Reload Window**, with its files.

## Streams

**Stream from Device…** opens a tab that asks for a device in a quick pick,
and streams from it through `adb`: the one of the machine the extension runs
on, so in a remote window that of the remote machine. While a tab records,
the status bar says so. Captures are kept in the extension's global storage;
**Save Capture As…** copies one out. The engine's logs are in the output
channel **Log Viewer**.

**Log Viewer: Show Scroll Timings** writes, to the output channel
**Log Viewer**, how long the active tab takes from a wheel event to the end of
drawing it. A tab of files writes there, too, how long it took to its first
rows and to the end of loading.
