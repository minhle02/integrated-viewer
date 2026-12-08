# Web build: design

**Status:** proposed on 2026-12-03, built on 2026-12-04, not committed. 345 tests pass under Node. Loading 10 GB from an external drive in a browser used 139 MB (reported on 2026-12-04; the load time and the tool that measured the memory were not noted). On the desktop, 396 tests pass with all four macOS presets and `format-check` and `tidy` are clean, with no suppressions.

How the log viewer runs in a browser (ROADMAP.md, M6). Requirements are in [../../INTENT.md](../../INTENT.md). The code below is pseudocode: it fixes names and shapes, not every detail.

## 1. Goal

One folder, `dist/web/`, that any static web server can serve, with no server code. It opens local log files, and they never leave the machine.

```
dist/web/
  index.html            canvas, loading progress, error messages
  iv_web.js             Emscripten's loader
  iv_web.wasm           the app
  iv_web.data           the bundled fonts, 2.4 MB before compression
  coi-serviceworker.js  adds the headers threads need, if the server does not
  licenses/
```

All URLs are relative, so the folder also works under a sub-path. Opening `index.html` from disk (`file://`) will not work.

## 2. What was checked

| Fact | How |
|---|---|
| All 74 project sources compile for WASM with our warnings, no diagnostics | `em++ -fsyntax-only`, Emscripten 6.0.6. Not linked, third-party code not built |
| A 10 GB load keeps about 19 MB natively, so 32-bit memory should hold it | DESIGN.md 9.2, scaled. Not measured in a browser |
| SDL 3.4.22 has no file chooser for the browser | it builds the dummy dialog |
| SDL's browser video driver has no system clipboard and no input method composition | its sources |
| SDL's browser video driver follows the system theme and can fill the page | its sources |
| SDL builds without threads for Emscripten unless `SDL_PTHREADS` is on | its `CMakeLists.txt` |
| `showOpenFilePicker` is in Chrome, Edge and Opera, not in Firefox or Safari | [caniuse](https://caniuse.com/mdn-api_window_showopenfilepicker), searched 2026-12-03 |

## 3. Decision: threads, and reads proxied to the main thread

The engine runs as on desktop, on pthreads (Web Workers). A pthread that reads a file asks the browser's main thread, sleeps, and is woken when the bytes are in memory.

- `ports::ByteSource`, the engine, the app and the views do not change.
- This settles "Reading files" in ROADMAP.md M6.

| Alternative | Why not |
|---|---|
| No threads | `ByteSource` and the engine must become asynchronous, and loading gets only part of each frame |
| `WORKERFS`, or `FileReaderSync` in each worker | a sleeping pool thread cannot receive the file |
| Copying the files into memory | cannot hold 10 GB |

**The cost:** threads need `SharedArrayBuffer`. The browser allows it only over **HTTPS or on `localhost`**, and only with two headers (`Cross-Origin-Opener-Policy`, `Cross-Origin-Embedder-Policy`). `coi-serviceworker` (one MIT script, vendored and pinned) adds them where the server cannot, reloading the page once on the first visit. **Over plain HTTP to another machine this design does not work.**

## 4. Philosophy

- The web app is a fourth app under `apps/`, with its own providers.
- Engine, app layer, views and UI kit are the same code as on desktop.
- Browser code sits behind existing interfaces: `FileSystem`, `ByteSource`, `Host`.
- CMake picks the source files per platform. Shared code has no `#ifdef`.
- A picked file is known to the engine by a made-up path.
- Only the browser's main thread touches browser objects.
- The main thread never waits for another thread's work.
- Files are read where they are, a block at a time.

## 5. Organisation

```
apps/web/            Main.cpp, Provider, WebHost, index.html
modules/platform/    the bridge file system, 5.1             (web only)
modules/ui-window/   Window.cpp, plus waiting per platform
cmake/Web.cmake      flags that every target needs, third-party too
```

```mermaid
classDiagram
    class FileSystem {
        <<interface>>
        +open(path) expected~ByteSource~
    }
    class ByteSource {
        <<interface>>
        +size() uint64_t
        +read(offset, buffer) expected~size_t~
    }
    class Host {
        <<interface>>
        +chooseFiles(done)
        +setClipboard(text)
    }
    class PickedFiles {
        +add(browserId, name, size) path
        +find(path) optional~Entry~
    }
    class BrowserFilePicker {
        +choose(done)
    }

    FileSystem <|.. BrowserFileSystem
    ByteSource <|.. BrowserByteSource
    Host <|.. WebHost
    BrowserFileSystem ..> BrowserByteSource : creates
    BrowserFileSystem --> PickedFiles : looks up
    WebHost --> BrowserFilePicker : asks
    BrowserFilePicker --> PickedFiles : adds to
```

### 5.1 The bridge file system

It gives the engine the files the user picked, through the interfaces it already uses.

| Part | Language | Does |
|---|---|---|
| `BrowserFiles.js` | JavaScript | opens the picker, keeps the `File` objects, reads a slice |
| `BrowserFilePicker` | C++, main thread | asks for files, and turns the answer into paths |
| `PickedFiles` | C++, any thread | path to browser id and size. It locks |
| `BrowserFileSystem`, `BrowserByteSource` | C++, pool threads | `open` looks the path up, `read` asks the main thread |

A path is `/picked/<id>/<name>`: the file list shows and sorts by the name, as on desktop.

**Permission.** The browser's own file chooser is the permission. The app can read only the files the user picks there, cannot write them, and loses them when the tab closes. The browser shows no further "Allow" prompt for picked files.

**Which picker:**

| Browser | Picker |
|---|---|
| Chrome, Edge, Opera | `window.showOpenFilePicker` |
| Firefox, Safari | `<input type="file" multiple>` |

The choice is made at run time. Both give `File` objects, so everything past the picker is the same. Neither limits the file types, as log names vary.

```js
// BrowserFiles.js. The table lives as long as the page.
const files = [];

async function pickFiles(done) {
  let picked = [];
  try {
    if ('showOpenFilePicker' in window) {
      const handles = await window.showOpenFilePicker({multiple: true});
      picked = await Promise.all(handles.map((handle) => handle.getFile()));
    } else {
      picked = await pickWithInput();  // resolves on 'change' or 'cancel'
    }
  } catch (error) {
    if (error.name !== 'AbortError') console.error(error);  // Abort: given up
  }
  done(picked.map((file) =>
      ({id: files.push(file) - 1, name: file.name, size: file.size})));
}

function readSlice(id, offset, target, length, context) {
  files[id].slice(offset, offset + length).arrayBuffer().then(
      (bytes) => {
        HEAPU8.set(new Uint8Array(bytes), target);
        finish(context, bytes.byteLength);
      },
      () => finish(context, -1));  // such as a file changed since the pick
}
```

Its tests run under Node, which has `Blob`: the test puts blobs in the table, and runs on a pthread so that the main thread is free to answer.

## 6. Sequences

### Open the page

```mermaid
sequenceDiagram
    participant B as Browser
    participant S as Server
    participant M as main()
    B->>S: index.html
    opt not cross-origin isolated
        B->>B: register service worker, reload once
    end
    B->>S: iv_web.js, .wasm, .data
    B->>B: start 7 workers
    B->>M: run
    M->>M: build window, engine and runtime on the heap
    M->>B: set main loop, one call per animation frame
```

### Choose files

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
    C->>J: pickFiles
    J->>U: the browser's file chooser
    alt files picked
        U->>J: pick files
        J->>C: id, name and size of each
        C->>P: add each
        C->>H: paths
    else given up
        J->>C: nothing
    end
    H->>V: done(paths), then wake
```

From here the order dialog, load, filters and search are as on desktop.

### Read a block (load, filter, search and scroll)

```mermaid
sequenceDiagram
    participant W as Pool thread
    participant M as Main thread
    participant F as File object
    W->>M: proxy read(id, offset, length)
    Note over W: sleeps
    M->>F: slice(offset, end).arrayBuffer()
    F-->>M: bytes
    M->>M: copy into the WASM memory
    M-->>W: finish with the count, or an error
```

Several reads can be in flight at once. A file changed after it was picked fails to read, and shows as a read error.

### Copy and paste

```mermaid
sequenceDiagram
    actor U as User
    participant B as Browser
    participant H as WebHost
    participant I as Dear ImGui
    U->>I: Copy
    I->>H: setClipboard(text)
    H->>B: navigator.clipboard.writeText
    U->>B: Ctrl+V or Cmd+V in a text field
    B->>H: paste event with the text
    H->>I: set as its clipboard text
    I->>I: next frame pastes it
```

## 7. Pseudocode

```cpp
// BrowserByteSource, on a pool thread. Never on the main thread.
expected<size_t, Error> read(const uint64_t i_offset, span<byte> o_buffer) {
  const int32_t count = queue.proxySyncWithCtx(mainThread, [&](auto ctx) {
    jsRead(m_id, double(i_offset), o_buffer.data(), o_buffer.size(), ctx);
  });  // JS: slice, arrayBuffer, copy, finish(ctx, count)
  if (count < 0) return unexpected(Error{ERROR_CODE_IO, "failed to read file"});
  return count;
}

// Window, web: called once per animation frame, and never sleeps.
void step(const std::function<void()>& i_draw) {
  pollAndHandleEvents();  // input or a wake sets m_framesLeft
  if (redrawDue()) needOneFrame();  // redrawWithin, or the cursor blink
  if (m_framesLeft == 0U) return;  // the canvas keeps the last picture
  --m_framesLeft;
  runInbox();
  renderAndPresent(i_draw);
}

// apps/web/Main.cpp
int main() {
  static std::unique_ptr<App> app = App::create();  // members in dependency order
  app->thread.start();
  emscripten_set_main_loop_arg(tick, app.get(), 0, false);
}  // nothing is shut down: closing the tab ends everything
```

## 8. Browser differences

| Subject | Plan |
|---|---|
| Fonts | preload `assets/`, so `BundledFonts` is unchanged. Check the path SDL reports |
| Stack | Emscripten's default is small: set 1 MB for the main thread and pthreads |
| Memory | allow growth up to 4 GB |
| Exceptions | `-fwasm-exceptions` on all code |
| Threads | `SDL_PTHREADS` on, pool of 7 started before `main` (6 workers and the session) |
| Command key on a Mac | set `ConfigMacOSXBehaviors` at run time |
| Browser shortcuts (Ctrl+F, Ctrl+V) | check which reach the app, and that paste events still fire |
| Wheel and trackpad | check scroll speed in the table, adjust in `TableWheel` if needed |
| Hangul | no system font: the bundled one is used (1.6 MB, Hangul only) |
| Typing Korean or Chinese | **does not work:** SDL reports no composition. Pasting works |

**To prove early, as browsers differ:**

- Either picker opens although the click is handled one frame later. Browsers want a recent click. If not, an HTML button is laid over the app's.
- Copy is allowed although the text arrives from the engine some time after the click.

## 9. Steps

Each step ends in something you can check, and one commit.

| Step | Work | Done when |
|---|---|---|
| 1 | `web-release` preset, `cmake/Web.cmake`, leave desktop-only targets out | `core`, `engine`, `app` and `mvu` tests pass under Node |
| 2 | `apps/web`, `Window::step`, fonts | the empty viewer draws and responds in a browser |
| 3 | the bridge file system (5.1), `WebHost` | its tests pass. Files picked in Chrome, Firefox and Safari load, filter, search and scroll. Load time and memory of 10 GB recorded |
| 4 | clipboard, keys, wheel, page size | the M3 manual checklist passes |
| 5 | `cmake --install` into `dist/web`, service worker, hosting notes | works from `python3 -m http.server`, which sends no headers |

Build, once done:

```
cmake --preset web-release
cmake --build --preset web-release
cmake --install build/web-release --prefix dist/web
```

- The preset uses Emscripten's toolchain file, found through `EMSDK`.
- Browser-only sources are in folders named `web`. The desktop `tidy` leaves them out, and `cmake --build --preset web-release --target tidy` checks them. `format` takes every source.
- `dist/` goes into `.gitignore`.
- The desktop presets must still pass after each step.

**Not included:** devices and streaming (M4), keeping anything after a reload, phones and touch, drag and drop.

**Unmeasured:** load and search speed. Reading through the main thread is the part most likely to be slow. If it is, try more bytes per read before changing the design.

## 10. Questions to answer first

| Question | Assumed |
|---|---|
| How is the folder served: HTTPS, `localhost`, or plain HTTP on a network? | HTTPS or `localhost`. Plain HTTP needs the no-threads design |
| Must Korean display, or be typed? | display later by bundling a font, typing not needed |
| Which browsers must work? | Chrome and Edge first, then Firefox and Safari |
| Is the browser's file chooser enough as the permission prompt, or should the app show its own question first? | the chooser is enough |
| Should picked files be reopened after a reload, or a whole folder be pickable? | neither. Both need more than this design |
| Start now, ahead of M3's last checks, M4 and M5? | yes: nothing here depends on them |
