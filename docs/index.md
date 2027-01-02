# Integrated Viewer

Integrated Viewer is a support tool for Android development. Its first part is a logcat viewer. The viewer opens log files. It also opens live device streams. It filters and searches them.

The viewer replaces a web app. That web app is slow on large logs. It also uses too much memory. So the tool has two main goals:

- **Speed.** It opens 10 GB of logs. It shows the first rows in less than 1 second.
- **Low memory.** It uses much less memory than the web app that it replaces.

The integrated app also has the scrcpy viewer, which shows the screen of a device and controls it, and the terminal, which gives the shell of a device. The integrated view shows both, and a small logcat view, in one window.

To write a plugin for the integrated app, use the [plugin kit](../sdk/lua/README.md).

## Where it runs

This section lists each target and its state. The engine is the part that reads, filters and searches the logs. The engine has no dependency on a UI. Different front ends can therefore use the same engine.

| Target | What you get | State |
|---|---|---|
| Desktop | `iv_integrated_desktop`, a window app. It has the scrcpy viewer, the terminal and the full logcat viewer. It builds only where CMake has an OpenH264 library: macOS with Apple silicon, and Windows. | Runs on macOS. Builds on Windows, where some tests fail. |
| Desktop, logcat only | `iv_logcat_desktop`, the logcat viewer with its settings page and plugins. macOS and Windows. | Runs on macOS. |
| Web | A static WebAssembly build with two pages: `integrated-web/index.html`, the integrated app, and `logcat-web/index.html`, the logcat app alone. A website serves them. The website can give the pages devices and a remote engine. | Runs in the browser. |
| VSCode | An extension that opens logs and device streams in editor tabs. Each tab has its own engine. | Only the `darwin-arm64` package was made and tried. |
| Engine program and SDKs | `iv_logcat_host`, a program that holds one engine. The Python SDK `ivlogcat` and the TypeScript SDK `ivlogcat` control it. | It builds on macOS, and for Linux in a container. |
| Command line | `iv_cli`. It loads, filters and searches logs. It streams devices. | Runs on macOS. |

## Terms

This section defines the words that all documents use. Each word has one meaning in every document.

| Term | Meaning |
|---|---|
| app | The code that holds the state of the screens and sends requests to the engine. It follows the Elm Architecture. |
| viewer | The app as the user sees it: the desktop window, the web page or a VSCode tab. |
| engine | The part that reads, filters and searches the logs. The app talks to it only through the `Engine` interface. |
| `iv_logcat_host` | A program that holds one engine, for a host or the VSCode extension. |
| host | The program of an integrator that serves the viewer, such as a web server or the VSCode extension. |
| line | One line of a log file, as written in the file. |
| section | A named group of settings, such as `logcat.filters`. See [key-value storage](features/kvstorage/INTENT.md). |
| row | A line that passes the filters of its panel. Row numbers start at 0. |
| layer | One stage of filtering. The filter list, the quick filter and the search are layers. |
| panel | The list of lines that pass one layer. The log is one panel, and the search results are another. |
| block | A part of one file, of whole lines, that the engine reads and checks as one unit. A block holds about 1 MB. |
| cache | The compressed blocks of one log file, in an `.iv_cache` folder. Filters and searches on a file with a cache read less from the disk. |
| run | One load of a set of files. Each `OpenFiles` and each `CloseSession` starts a new run. |
| stream | The live log of one device, which the app gets over ADB. |
| capture | The file that the app writes for one stream. |
| volume | A place that files come from: the user's files, the captures, or the files of a host. |
| `FileRef` | The name of one file: its volume, and the name that the volume gives the file. |
| pool | The set of worker threads that the engine uses. |
| wire | The format of the messages between an app and an engine in another process. |
| frame | One message on the wire: a length, a kind and a payload. |
| ticket | A set of logs that a host serves together. In the example host, a ticket is one zip of logs. In the app code, the `ticket` field is different. It is a number that names one request, such as one start of a stream or one request for rows. |
| state part | One part of the state that the app sends to a TypeScript UI, such as the files or the log. Its type in `view.fbs` is `Section`. |
| setting | One value that the viewer keeps between runs, such as the width of a column. The [key-value storage](features/kvstorage/INTENT.md) keeps it. |
| theme | A named set of colors and corner sizes, in a dark or a light form, such as Graphite Dark. See [themes](features/themes/INTENT.md). |
| user color | One of 40 fixed colors, 8 hues in 5 shades, that the user gives to a filter or a group of quick commands. It is not part of a theme. See [user colors](features/user-colors/INTENT.md). |

## Features

This section lists the features and the pages that describe them. Each feature has two documents. `INTENT.md` says what the user gets, and why. `DESIGN.md` says how the design does it.

| Feature | What it covers |
|---|---|
| [Architecture](features/architecture/INTENT.md) | The layers, the modules and their ports, the bridge between the app and the engine, volumes and `FileRef`, startup and shutdown, ownership and errors |
| [I/O loop](features/io-loop/INTENT.md) | One loop that does the waits for devices, sockets, pipes and timers, with a state machine for each connection, in place of one thread for each wait. At most 4 threads outside logcat on the web |
| [Engine](features/engine/INTENT.md) | How the engine works as a whole: its public API, requests and events, runs, threads and cancellation |
| [Engine loading](features/engine-loading/INTENT.md) | Opening files, parsing, lines that do not parse, reading rows, loading speed |
| [Engine cache](features/engine-cache/INTENT.md) | The compressed cache beside each log |
| [Engine filters](features/engine-filters/INTENT.md) | Filter layers, panels, colors, the quick filter, and how filters skip blocks |
| [Engine search](features/engine-search/INTENT.md) | Search, copied text, and the speed of the message filter and of search |
| [ADB streaming](features/adb-streaming/INTENT.md) | Live logs from devices over ADB |
| [Save](features/save/INTENT.md) | Saving streams and logs to a file |
| [Explorer](features/explorer/INTENT.md) | The file explorer, the side panel, past streams, and the files of a host |
| [Drag and drop](features/drag-and-drop/INTENT.md) | A drop of log files on the Log panel, which opens them as **Open files** does. On desktop, also a drop of a folder, which goes to the Files tab |
| [App and UI](features/app-ui/INTENT.md) | The app layer (Elm Architecture), the UI kit, the top bar, the theme, scrolling, the log table and bookmarks |
| [Themes](features/themes/INTENT.md) | The five themes, each dark and light, the theme drop-down of the integrated and logcat apps, and the saved pick |
| [User colors](features/user-colors/INTENT.md) | The 40 colors of filters and quick command groups, the same in every theme: the picker with **More colors**, and the **Color** and **Highlight** styles of a filter |
| [Remote engine](features/remote-engine/INTENT.md) | An engine on another machine: the host program, the wire format, the static Linux build and the SDKs |
| [Key-value storage](features/kvstorage/INTENT.md) | The settings that the viewer keeps between runs: sections, the TOML files, and the backend of each target |
| [Logcat settings](features/logcat-settings/INTENT.md) | The filter list and the recent values of the quick filter and the search, which the viewer keeps between runs |
| [Configuration and filter sets](features/configuration/INTENT.md) | Named filter sets with a switch each, export and import of the configuration as one TOML file, and plugin calls to read and change it, for defaults, storage elsewhere and migration |
| [Web](features/web/INTENT.md) | The browser build |
| [Web file names](features/web-file-names/INTENT.md) | A hash of the content in the name of each file that a web page loads, so that a browser never mixes two releases |
| [VSCode](features/vscode/INTENT.md) | The VSCode extension |
| [Scrcpy viewer](features/scrcpy/INTENT.md) | The screen of a device in the integrated app, with control of the device: the scrcpy server, H.264 with OpenH264 or WebCodecs, touch and keys |
| [Plugin platform](features/plugin-platform/INTENT.md) | Lua as the extension layer of the integrated app: one API, the manifest and packs, the settings page with options of the plugins, plugin pages on the rail, components, and helper programs that talk in FlatBuffers frames. Replaces the two API versions |
| [Logcat painter](features/logcat-painter/INTENT.md) | A plugin colors ranges of rows in the log and in the search results, and the groups of the search query. Built |
| [Logcat plugins](features/logcat-plugins/INTENT.md) | A plugin suggests values in the quick filter and changes the typed text, and it has a section in the **Plugins** tab of the side panel. The PID finder plugin finds the PIDs of a tag or a package. Built |
| [Remote ADB](features/remote-adb/INTENT.md) | A plugin gives the desktop app a remote source of ADB, which the user picks on the Settings page: a helper on stdin and stdout, four requests, and no port |
| [Log source](features/log-source/INTENT.md) | A plugin shows logs from any place: temporary files, log sources, a change between the local and a remote engine with no reload, and its own **Save**. Built |
| [Terminal](features/terminal/INTENT.md) | The shell of a device in the integrated app, on a pty, with libvterm: colors, full-screen programs, scrollback, copy and paste, Root and Unroot, and a bar of quick commands in groups |
| [Shared mirror](features/shared-mirror/INTENT.md) | Partly built: the web viewer only. A backend runs one scrcpy for each display and shares it with all viewers: video on a WebRTC media track, input and ADB on data channels, from `host.js` on the web and the helper of a plugin on desktop |
| [Integrated view](features/integrated-view/INTENT.md) | One window with three widgets of one device: the scrcpy picture, the terminal, and a small logcat view with the quick filter only. One menu bar picks the device for all three |
| [Logcat fork](features/logcat-fork/INTENT.md) | A rail in the integrated window switches between the three widgets and the full logcat viewer, on one log. **New window** forks the log into a new window, which copies the capture of the first window and then streams by itself |
| [Logcat in one view](features/logcat-one-view/INTENT.md) | The logcat apps and the Logcat page of the integrated app show the same window: one menu bar above one logcat view. The logcat apps have a rail with the Logcat and Settings pages, and plugins |
| [Logcat layout](features/logcat-layout/INTENT.md) | The one layout of the Logcat page: the selected line at the bottom of the side panel, under both tabs, and the search results only while there is a search |
| [Logcat wrap](features/logcat-wrap/INTENT.md) | A long message takes several lines in the log, up to a number from 1 to 10 that the user sets for the Logcat page and for the widget. A setting turns on lines between rows and columns |
| [Time filter](features/logcat-time-filter/INTENT.md) | The Logcat page shows only the lines between two times |
| [Menu bar](features/menu-bar/INTENT.md) | The device bar becomes the menu bar: a title from the integrator at the left, **Device:** and **Theme:** inside their drop-downs, and a **View** panel that the page draws, with a picture of each Integrated layout (one or two mirrors) |
| [Mirror alignment](features/mirror-alignment/INTENT.md) | In the View panel of the Integrated page, each mirror puts its picture at the left, in the middle or at the right of its area, and keeps the choice between runs |

### Features on each target

This section shows which features each target has. A cell says `yes` or `no`, and it adds a note when the feature works in a different way.

| Feature | Desktop | Web | VSCode |
|---|---|---|---|
| Open log files | yes | yes | yes |
| Filters, quick filter, search | yes | yes | yes |
| Bookmarks, copy | yes | yes | yes |
| Stream from a device | yes | yes, through the website's host | yes, with the `adb` of the machine that runs the extension |
| Save | yes | yes, as a download | yes, **Save Capture As…** |
| File explorer | yes | yes | no: the extension uses the VSCode Explorer |
| Remote engine | no | yes | no |

## Performance targets

This section lists the performance targets. These targets are proposals. Nobody has approved them yet.

| Item | Target |
|---|---|
| First rows visible after opening | less than 1 s |
| 10 GB loaded and filtered, from a local SSD | 15 s at most |
| Scrolled rows on screen | in one or two frames |
| Stream ingest, sustained | 100,000 lines/s, with no lost lines |
| Private memory | less than 500 MB |

Each feature's `DESIGN.md` gives the measured results for its part.

## Tech stack

This section lists the languages, tools and libraries that the project uses.

| Part | What it uses |
|---|---|
| Language | C++23. TypeScript for the web host, the VSCode extension and the TypeScript SDK. Python for the Python SDK and the scripts. |
| Build | CMake with Ninja presets. `FetchContent` gets the dependencies. The project pins each dependency by version and archive hash. |
| UI | SDL3 with its 2D renderer, and Dear ImGui. The UI uses the Elm Architecture. |
| Regular expressions | RE2, with Abseil |
| Cache | zstd |
| Memory allocator | mimalloc, in the static Linux build only |
| Wire format | FlatBuffers |
| Settings | TOML, with toml++ |
| Web | Emscripten, Vite |
| Tests | Catch2, Node's test runner, Vitest, Python `unittest` and pytest |

The code style is in [STYLE.md](../STYLE.md). To build, test and package each target, read [development.md](development.md). For Linux and Windows, also read [development.linux.md](development.linux.md) and [development.windows.md](development.windows.md). To put the web viewer on your website, read [guides/how-to-integrate-web.md](guides/how-to-integrate-web.md). To serve logs from a Python server, read [guides/how-to-use-remote-engine-python-sdk.md](guides/how-to-use-remote-engine-python-sdk.md). To put the viewer into a TypeScript UI, read [guides/how-to-use-remote-engine-typescript-sdk.md](guides/how-to-use-remote-engine-typescript-sdk.md).

## Mockups

This section links to the mockups of these screens.

| Screen | Mockup |
|---|---|
| The log table, with lines that do not parse | [ui-mockup/log-table](ui-mockup/log-table/index.html) |
| Opening files, and checking their cache | [ui-mockup/open-files](ui-mockup/open-files/index.html) |
| The log viewer in a VSCode tab | [ui-mockup/vscode-tab](ui-mockup/vscode-tab/index.html) |
| The right-click menu of rows: copies of fields, and filters | [ui-mockup/row-menu](ui-mockup/row-menu/index.html) |
| The terminal, its quick bar, and the dialog of quick commands | [ui-mockup/terminal](ui-mockup/terminal/index.html) |
| The search results and the query with the colors of a painter plugin | [ui-mockup/logcat-painter](ui-mockup/logcat-painter/index.html) |
| Suggestions of a plugin in the PID field, and the Plugins tab | [ui-mockup/logcat-plugins](ui-mockup/logcat-plugins/index.html) |
| Long messages on more lines, and its settings | [ui-mockup/logcat-wrap](ui-mockup/logcat-wrap/index.html) |
| The rail, the Logcat page of the integrated app, and a fork window | [ui-mockup/logcat-fork](ui-mockup/logcat-fork/index.html) |
| Filter sets, and the export and import of the configuration | [ui-mockup/filter-sets](ui-mockup/filter-sets/index.html) |
| The time filter and the joined level buttons | [ui-mockup/logcat-time-filter](ui-mockup/logcat-time-filter/index.html) |
