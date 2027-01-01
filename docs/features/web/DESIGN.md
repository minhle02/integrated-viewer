# Web: design

This design runs the app in a browser. The browser version uses the same engine, app layer and views as the desktop. The intent is in [INTENT.md](INTENT.md).

## 1. Summary

This section tells you how the web app works and what it costs.

The web app is an app under `apps/logcat-web`. It has its own providers. Emscripten compiles it to WebAssembly. The engine runs on pthreads, which are Web Workers. The desktop version also runs the engine on pthreads.

The **pool** is the set of worker threads that the engine uses. When a pool thread reads a file, it asks the main thread of the browser. Then it sleeps. It wakes when the bytes are in memory. So `ports::ByteSource`, the engine, the app and the views stay the same.

This design has a cost. Threads need `SharedArrayBuffer`. The browser gives `SharedArrayBuffer` only over HTTPS or on `localhost`. It also needs two headers: `Cross-Origin-Opener-Policy` and `Cross-Origin-Embedder-Policy`. If the server cannot send them, `CoiServiceWorker.js` adds them. On the first visit, `CoiServiceWorker.js` reloads the page one time.

| Other way | Why not |
|---|---|
| No threads | `ByteSource` and the engine must become asynchronous. A load gets only part of each frame. |
| `WORKERFS`, or `FileReaderSync` in each worker | A pool thread that sleeps cannot receive the file |
| Copy the files into memory | It cannot hold 10 GB |

### 1.1 Philosophy

This section lists the rules that the web design follows.

- Browser code sits behind the existing interfaces: `FileSystem`, `ByteSource`, `CacheStore`, `TempFileStore`, `ports::Reactor`, `Host`.
- CMake picks the source files for each platform. Shared code has no `#ifdef`.
- A **picked file** is a file that the user chooses in the browser. The engine knows a picked file by a made-up path.
- Only the main thread of the browser uses browser objects.
- The main thread never waits for the work of another thread.
- The app reads files where they are, one block at a time.
- The app never uses the network. The page gives the app links.

## 2. High-level design

This section shows the main parts and how they work together.

### 2.1 Two wirings

This section explains how the app picks its wiring. A **wiring** is the group of parts that the app uses for the engine, the files and the devices.

When it starts, `WebApp` picks one wiring. Before the app starts, `logcat-web/index.html` loads the site's `host.js`, if there is one.

```mermaid
flowchart TB
    Start["WebApp"] -->|"window.ivRemote is set"| Remote["RemoteWiring"]
    Start -->|"else"| Local["LocalWiring"]
    Local --> LE["engine in the page<br/>LocalBridge, ThreadPool, OpfsCacheStore"]
    Local --> LF["picked files<br/>BrowserFilePicker, BrowserFileSystem"]
    Local -->|"window.ivAdbHost is set"| LD["devices<br/>BrowserReactor, AdbDeviceService,<br/>OpfsTempFileStore, CaptureService"]
    Remote --> RE["engine on the server<br/>RpcBridge over BrowserRemote"]
    Remote --> RF["the host's files<br/>RemoteFilePicker, RemoteHostFiles"]
```

| | `LocalWiring` | `RemoteWiring` |
|---|---|---|
| Engine | `LocalBridge` in the page, on the pool | `RpcBridge` over `BrowserRemote` |
| Files chosen | The user picks them, volume `FILES` | The host gives the names, volume `HOST` |
| Streams | Only if `window.ivAdbHost` is set. Then either all the device parts exist, or none do. | None |
| Explorer | Captures of earlier streams, saved as downloads | The host's files, if the host offers `list` |

The declarations are in [Wiring.h](../../../apps/logcat-web/Wiring.h), [LocalWiring.h](../../../apps/logcat-web/LocalWiring.h) and [RemoteWiring.h](../../../apps/logcat-web/RemoteWiring.h).

### 2.2 Open the page

This section lists the steps from the first request to the running main loop.

```mermaid
sequenceDiagram
    participant B as Browser
    participant S as Server
    participant M as main()
    B->>S: logcat-web/index.html, XzDecoder-<hash>.js
    opt not cross-origin isolated
        B->>B: register CoiServiceWorker.js, reload one time
    end
    par
        B->>S: host.js, if the site has one
    and
        B->>S: iv_logcat_web-<hash>.wasm.xz, .data.xz
        B->>B: unpack both, compile the .wasm
    end
    B->>S: iv_logcat_web-<hash>.js
    B->>B: start the 12 workers of the pool
    B->>M: run
    M->>M: WebApp::create: fonts, window, caches, pool, wiring, effects, runtime
    M->>M: dispatch AppStarted, then remove the caches of runs that ended
    M->>B: set the main loop, one call for each animation frame
```

`main` gives the `WebApp` to the main loop. Then `main` returns. The app runs as long as the page is open. No code shuts anything down. When the tab closes, everything ends. `tick` catches every exception. So no exception reaches the main loop of the browser.

### 2.3 Choose files

This section shows how the user picks files, and what happens next.

```mermaid
sequenceDiagram
    actor U as User
    participant V as View
    participant H as WebHost
    participant C as BrowserFilePicker
    participant J as BrowserFiles.js
    participant P as PickedFiles
    U->>V: press Open
    V->>H: chooseFiles(done)
    H->>C: choose(done)
    C->>J: pick files
    J->>U: the file chooser of the browser
    alt files picked
        U->>J: pick files
        J->>C: the id, name, size and time of each
        C->>P: add each
        C->>H: paths
    else the user cancels
        J->>C: nothing
    end
    H->>V: done(refs of FILES), then wake
```

After that, the order dialog, the load, the filters and the search work as on the desktop.

### 2.4 Read a block

This section shows how the app reads one block of a file.

```mermaid
sequenceDiagram
    participant W as Pool thread
    participant M as Main thread
    participant F as File object
    W->>M: proxy read(id, offset, length)
    Note over W: sleeps
    M->>F: slice(offset, end).arrayBuffer()
    F-->>M: bytes
    M->>M: copy into the memory of WebAssembly
    M-->>W: finish with the count, or an error
```

The load, the filters, the search and the scroll all read this way. Many reads can run at the same time. If a file changes after the pick, its read fails. The read then shows as a read error.

### 2.5 Copy and paste

This section shows how copy and paste work in the browser.

```mermaid
sequenceDiagram
    actor U as User
    participant B as Browser
    participant W as Window
    participant I as Dear ImGui
    U->>I: Copy
    I->>W: setClipboard(text)
    W->>B: write to the clipboard
    U->>B: Ctrl+V or Cmd+V in a text field
    B->>W: a paste event with the text
    W->>I: set as its clipboard text
    I->>I: the next frame pastes it
```

The browser gives the clipboard text only in a paste event. The paste event comes before the frame that sees the keys. So Dear ImGui finds the text where it looks.

## 3. Low-level design

This section gives the classes, files and settings of each part.

### 3.1 Picked files

This section describes how a picked file gets a path and gets read.

```mermaid
classDiagram
    class FileSystem {
        <<interface>>
        +open(ref) ByteSource
        +identity(ref) string
    }
    class ByteSource {
        <<interface>>
        +size()
        +read(offset, buffer)
    }
    class Host {
        <<interface>>
        +chooseFiles(done)
        +setClipboard(text)
    }
    class PickedFiles {
        +add(PickedFile, name) path
        +find(path) PickedFile
    }
    class BrowserFilePicker { +choose(done) }
    FileSystem <|.. BrowserFileSystem
    ByteSource <|.. BrowserByteSource
    Host <|.. WebHost
    BrowserFileSystem ..> BrowserByteSource : creates
    BrowserFileSystem --> PickedFiles : looks up
    WebHost --> BrowserFilePicker : through the wiring
    BrowserFilePicker --> PickedFiles : adds to
```

| Part | Language | Does |
|---|---|---|
| `BrowserFiles.js` | JavaScript | Opens the chooser, keeps the `File` objects, and reads a slice |
| `BrowserFilePicker` | C++, main thread | Asks for files and makes paths from the answer |
| `PickedFiles` | C++, any thread, with a lock | Maps each path to a `PickedFile { browserId, size, modifiedMs }` |
| `BrowserFileSystem`, `BrowserByteSource` | C++, pool threads | `open` finds the path. `read` asks the main thread. |

- A path is `/picked/<browser id>/<name>`. The file list shows and sorts files by name, as on the desktop.
- The identity of a picked file has four parts: its size, its `lastModified`, its first 1,000 bytes, and its last 1,000 bytes. `StdFileSystem` makes the identity the same way.
- The browser's file chooser is the permission. The app can read only the files that the user picks there. It cannot write them. It loses them when the tab closes.
- `BrowserFiles.js` uses `window.showOpenFilePicker` if the browser has it (Chrome, Edge, Opera). Otherwise it uses `<input type="file" multiple>` (Firefox, Safari). The input resolves on `change` or `cancel`. Both give `File` objects. So everything after the chooser is the same. Neither limits the file types, because log names vary.

The headers are in [modules/platform/include/iv/platform](../../../modules/platform/include/iv/platform).

### 3.2 The other browser parts

This section lists the other browser parts and what each one does.

| Part | Implements | Does |
|---|---|---|
| `OpfsCacheStore` | `CacheStore` | Stores caches in the private file system of the origin (OPFS), under `iv_cache/`. It makes one folder for each identity. A lock file lets only one tab write a cache. One thread of the store does all the work. At the start, `removeAll` removes every cache whose lock is free. |
| `OpfsTempFileStore` | `TempFileStore` | Stores the captures in `temp-live-run`. Stores the files made for downloads in `temp-save`. |
| `OpfsFolderStore` | `FolderStore` | Opens the files that the Workers of plugins write in `temp-plugin`, and makes and removes their folders. It uses the thread of the store of `temp-save`. |
| `BrowserReactor` | `ports::Reactor` | Gives the device loop its channels to adb through `window.ivAdbHost`. `BrowserReactor::isOffered()` tells whether the page has an adb host. |
| `BrowserDownload` | | Starts a download of a file in OPFS |
| `BrowserRemote` | `ByteLink` | Provides a link over `window.ivRemote`. It runs on the main thread. |
| `RemoteFilePicker` | | Turns the names from `ivRemote.chooseFiles()` into the chosen files |
| `RemoteHostFiles` | | Lists and saves the host's files. It uses `ivRemote.list` and `ivRemote.save`. |
| `WebHost` | `Host` | Chooses files with the function that the wiring provides |

- When it starts, the app removes captures older than 3 days. It also removes download files older than 24 hours. The app cannot remove a download file when the browser takes it, because the app does not know when the browser is done.
- To save captures, the app joins them into one file in `temp-save` on the pool. Then it starts the download on the main thread.
- A site implements the interface for `window.ivRemote`. The interface is in [IvRemote.ts](../../../apps/web-common/server/src/IvRemote.ts). The interface for `window.ivAdbHost` is in [IvAdbHost.ts](../../../apps/web-common/server/src/IvAdbHost.ts).

### 3.3 The window

This section describes the window in the browser.

[WindowWeb.cpp](../../../modules/ui-window/src/web/WindowWeb.cpp) has the parts of `Window` for a browser. In a browser, nothing can sleep.

- The main loop calls `tick` once for each animation frame. If there is nothing to draw, the frame does nothing. The canvas then keeps the last picture.
- The window sets `ConfigMacOSXBehaviors` of Dear ImGui at run time, from the platform that the browser reports. On the desktop, Dear ImGui decides it at compile time. A browser runs anywhere, so the value comes from the run time.
- `setClipboard` writes the browser clipboard. It also keeps the text in SDL, for a paste within the app.

## 4. Build

This section lists the build flags and the presets.

[cmake/Web.cmake](../../../cmake/Web.cmake) sets the flags that every target needs. This includes the third-party targets. [apps/logcat-web/CMakeLists.txt](../../../apps/logcat-web/CMakeLists.txt) adds the flags for the app.

| Subject | Setting |
|---|---|
| Exceptions | `-fwasm-exceptions` on all code |
| Memory | The memory can grow, up to 4 GB |
| Stack | 1 MB for the main thread, and 1 MB for each pthread |
| Threads | `IV_WEB_THREADS` is on (`-pthread`). The preset `webview-release` sets `IV_WEB_THREADS` to off. That preset is for the app client of [the remote engine](../remote-engine/DESIGN.md). |
| Pool of workers | `-sPTHREAD_POOL_SIZE=12` starts the workers before `main` runs. The log uses 10: the 6 workers of the engine's pool, the session thread, the thread of the cache store, and the threads of the 2 stores of temporary files. The other 2 are spare. The device loop runs on the main thread. |
| Workers of the engine | The number of hardware threads, from 2 to 6 |
| Environment | `-sENVIRONMENT=web,worker` |
| Fonts | Preloaded into `iv_logcat_web.data` at `/assets/fonts`. So `BundledFonts` does not change. The Hangul font (1.6 MB) has only Hangul characters, because a browser has no system font for Hangul. |

The preset `web-release` builds the app. The command `cmake --install build/web-release --component web --prefix dist/web` makes the folders `logcat-web` and `integrated-web`.

### 4.1 Packed files

This section explains how the page gets its large files over a slow network.

The `.wasm` and the `.data` are about 8 MB. A server can compress them, but only if somebody configures it. The folder must work on any static server. So the build packs the files, and the page unpacks them.

- After each link, [XzPack.cmake](../../../cmake/XzPack.cmake) packs the `.wasm` and the `.data` into `.xz` files, with the highest level of xz. CMake contains xz, so the build needs no other program. The install copies only the `.xz` files.
- Browsers cannot unpack xz. So [XzDecoder.js](../../../apps/web-common/XzDecoder.js.in) contains a decoder: [XZ Embedded](https://github.com/tukaani-project/xz-embedded), built to WebAssembly (11 KB) without the flags of the app. The build writes the module into the script as base64.
- The page fetches the two `.xz` files at the same time as `host.js`. It shows the progress in MB. The decoder unpacks each file in one call, into a buffer of the exact size. The size comes from the index of the file. So the decoder needs no dictionary (64 MB at the highest level). Each file gets a new instance of the decoder, so its memory is freed after use.
- The page gives the bytes to Emscripten through `Module.instantiateWasm` and `Module.getPreloadedPackage`. The `.wasm` compiles while the `.data` downloads.

| Format, logcat page | `.wasm` + `.data` | Why not |
|---|---|---|
| None | 7.9 MB | |
| gzip | 3.6 MB | The browser unpacks it, but the files are 40% larger |
| Brotli, zstd | 2.7 MB, 2.9 MB | Not every browser unpacks them in a page. As `Content-Encoding`, the server must be configured |
| **xz** | **2.6 MB** | Chosen. Unpacking takes about 0.15 s |

The files have a hash of their content in their names. See [web file names](../web-file-names/DESIGN.md).

A disadvantage: Chrome keeps no compiled code for a module that the page compiles from bytes. Each visit compiles the `.wasm` again. For the commands and the checks by hand, see [the development guide](../../development.md).

## 5. Open points

This section lists the known problems and the open questions.

- **Typing with an input method**, such as for Korean or Chinese, probably does not work. SDL reports no composition in a browser. Pasting works.
- **A recent click.** Some browsers want a recent click before they open the file chooser or write the clipboard. The app handles a click one frame later. The text of a copy comes from the engine some time after the click. If a browser refuses, an HTML button over the app's button is the fix.
- **The wheel and the trackpad.** The table scroll speed can be different in each browser. Change `TableWheel` to adjust it.
