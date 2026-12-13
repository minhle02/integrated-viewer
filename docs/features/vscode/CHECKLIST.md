# VSCode extension: manual checklist

Step 8 of phase 6 ([design](../../upgrade/06_modularity/08_vscode/DESIGN.md)).
These checks need a person, a real VSCode window and real logs. `npm test` in
`apps/vscode` covers the rest: the tab's relay, the app in WebAssembly and the
engine, but not the page's drawing or VSCode's own API.

Try the package, as a user gets it:

```sh
cmake --build --preset macos-release   # or linux-musl-release, windows-release
(cd sdk/typescript && npm run build)
(cd apps/vscode && npm run package)
code --install-extension apps/vscode/ivlogcat-vscode-<target>-0.1.0.vsix
```

Or, while changing the code, run **Log Viewer extension** from Run and Debug
(F5). It takes `iv_engine` from the build of the machine's release preset
through `IV_ENGINE_PROGRAM`.

| # | Do | Expect | OK |
|---|---|---|---|
| 1 | Click the **Log Viewer** icon in the Activity Bar | the **Viewers** view, with **Open Files…**, **Open Folder…** and **Stream from Device…**; no tab opens | |
| 2 | **Open Files…**, choose three logs | one tab; the tree shows it with its three files | |
| 3 | Select files in the Explorer, **Open in Log Viewer** | one tab of those files; on a folder, its files | |
| 4 | **Open With… → Log Viewer** on a `.log` | the file in a tab | |
| 5 | Scroll with the trackpad and a wheel, drag the scrollbar to both ends | smooth; the first and last line are reached | |
| 6 | Click, Shift-click, ⌘C, paste elsewhere | the lines, as in the files | |
| 7 | Right-click a row, then a selection of rows | the page's menu, in VSCode's colors: **Copy 1 line** and **Bookmark line**, then **Copy N lines** only; both work, and Escape or a click elsewhere closes it | |
| 8 | ⌘F in the tab | the search field takes the focus, not VSCode's find | |
| 9 | Filters: add, edit, untick, remove; a quick filter | as in the desktop app | |
| 10 | Switch to a source file and back | the tree keeps the tab, and selects it again | |
| 11 | Hide a tab and show it | the same rows and selection | |
| 12 | A light theme, then a high-contrast one | the tab follows | |
| 13 | **Developer: Reload Window** | the tab of files comes back, with its files | |
| 14 | Kill `iv_engine` from a terminal | the tab says so, and offers Reopen | |
| 15 | **Stream from Device…** with a device or an emulator | a quick pick of devices; rows stream in | |
| 16 | **Look again** in the pick, with no device, then plug one in | the pick comes back with it | |
| 17 | Hide the streaming tab | the status bar shows the recording; clicking it shows the tab | |
| 18 | Pause, Resume, Stop, **Save Capture As…** | as in the desktop app; the saved file opens | |
| 19 | In a Remote-SSH window, stream from the remote machine's emulator | as in 15 | |

## Measures

Write the figures here, and in §12 of the design.

| What | How | Figure |
|---|---|---|
| Scroll, wheel to drawn | Scroll a large log, then **Log Viewer: Show Scroll Timings**; the output channel **Log Viewer** has the median, p95 and worst | |
| Opening | Open a large log; the output channel has `opened: first rows after … ms` and `… lines loaded after … ms`, from the making of the tab | |
| Memory of one tab | Activity Monitor: **Code Helper (Renderer)** of the webview, `iv_engine`, and **Code Helper (Plugin)**, the extension host, before and after opening | |
| Memory of three tabs, shown and hidden | as above | |
| Idle | Leave the window with tabs open; Activity Monitor | no processor use | |
