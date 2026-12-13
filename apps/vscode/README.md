# Log Viewer for VSCode

Opens Android logcat files and device streams in editor tabs. Each tab runs its
own `iv_engine`, and draws the app (in WebAssembly) with the theme's colors.
Design: [docs/upgrade/06_modularity/08_vscode/DESIGN.md](../../docs/upgrade/06_modularity/08_vscode/DESIGN.md).

## Build and run

```sh
cmake --build --preset macos-release          # iv_engine
(cd sdk/typescript && npm install && npm run build)
cd apps/vscode
npm install
npm run build     # dist/
npm test          # takes the program of macos-release, or IV_ENGINE_PROGRAM
```

To package it for macOS on Apple silicon:

```sh
npm run package   # builds dist/, copies iv_engine into bin/, makes the .vsix
code --install-extension ivlogcat-vscode-darwin-arm64-0.1.0.vsix
```

The checks to do by hand are in
[docs/features/vscode/CHECKLIST.md](../../docs/features/vscode/CHECKLIST.md).

To try it, open the repository in VSCode and run **Log Viewer extension** from
Run and Debug (F5). It builds the extension, and starts a window with it, which
finds `iv_engine` through `IV_ENGINE_PROGRAM`.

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
