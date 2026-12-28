# Web file names: design

This document describes how the design meets [INTENT.md](INTENT.md). The packed files and the pages are in [the web design](../web/DESIGN.md).

These words have one meaning in this document:

| Word | Meaning |
|---|---|
| hash | The first 6 hex digits, in lower case, of the SHA-256 of a file's bytes |
| hashed name | The name of a file with `-<hash>` before the first dot: `iv_logcat_web.wasm.xz` becomes `iv_logcat_web-a07e42.wasm.xz` |
| stem, tail | The two parts of a name, at its first dot: the stem `iv_logcat_web` and the tail `.wasm.xz` |
| page template | The source of a page, such as `index.html.in`, with placeholders such as `@IV_APP_WASM@` |
| stage folder | A folder in the build tree, `web/`, that holds the files of one target with their hashed names. The install copies it. |

## 1. Summary

This section gives the main idea of the design.

After the link and the packing, a CMake script hashes each file that a page loads. It copies each file to its hashed name in the stage folder. Then it writes the page from the page template, with the hashed names in place of the placeholders. The install removes the hashed files of earlier builds and copies the stage folders. `XzDecoder.js` loads the two files that the page names.

The names change only when the content changes. A browser can keep a hashed file for as long as it wants. A cached page from an earlier release asks for the files of that release, which do not mix with new files.

| As is | To be |
|---|---|
| Each release uses the same names. The browser can use an old `iv_logcat_web.js` with a new `.wasm`. Then the app does not start. | Each file has a hashed name. A page asks only for the files of its own build. |
| `ivXz.load(Module, 'iv_logcat_web', say)` adds `.wasm.xz` and `.data.xz` to the name. | `ivXz.load(Module, {wasm, data}, say)` loads the URLs that the page gives. |
| The pages are source files. The install copies them. | The pages are page templates. The build writes the pages. |
| The install never deletes. After an update, a person deletes the old files by hand. | The install removes the hashed files of earlier builds, and the same names without a hash. |
| A page from the browser cache after a release can load new files with old ones. | A cached page loads its own old files. If they are gone, the page gets a new copy of itself and loads again, one time. |

### 1.1 Philosophy

This subsection lists the principles that the design follows.

- A page is the only file that names other files.
- An address that people or browsers keep has a fixed name. All other files have a hashed name.
- The hash is of the bytes that the server sends.
- The same bytes always give the same name.
- Only CMake makes the names and writes the pages.
- The build makes the names. The install only removes and copies.
- A placeholder without a value stops the build.
- `XzDecoder.js` loads what the page names. It knows no file names.
- The page gives Emscripten every file. Emscripten fetches no file by its own name.
- A page that is out of date repairs itself one time, then stops.

### 1.2 Decisions

This subsection lists the main choices and the reason for each one.

| Other way | Why not |
|---|---|
| A query, such as `iv_logcat_web.js?v=a07e42` | No rename and no clean-up. But the old file and the new file cannot be on the server at the same time. Some caches ignore the query. |
| A manifest with a fixed name, such as `files.json`, that the page reads first | One more request before each download. The manifest can also be out of date in the cache. |
| A template engine, such as Jinja2 | It adds Python to the web build. `configure_file` does the same work. [EmbedWasm.cmake](../../../cmake/EmbedWasm.cmake) already uses it for `XzDecoder.js`. |
| Write the pages when CMake configures | The hashes are not known then. |
| Hash in a `POST_BUILD` step of the app | That step runs only when the app links again. A change to the page template alone would not write the page again. |
| Hash in the install | The install would do the work of the build. The tests could not check the pages in the build tree. |
| Hash the unpacked `.wasm` and `.data` | The browser keeps the `.xz` files. So the hash is of the `.xz` bytes. |
| 8 digits, as Vite uses | The name must differ only from the earlier names of the same file. With 6 digits, the chance that two builds get the same name is 1 in 16.7 million. |
| A hashed name for `CoiServiceWorker.js` | The pages register the service worker by its URL, which must stay the same. The browser already checks this script for changes without its HTTP cache. So a hash gives nothing. |
| A hashed name for `host.js` | The site writes `host.js` and puts it next to the pages. The fixed name is the agreement between the site and the pages. |

## 2. High-level design

This section shows the main parts and how they work together.

### 2.1 Build and install

This subsection shows how the files get their names and reach `dist/web/<app>`.

[WebStage.cmake](../../../cmake/WebStage.cmake) makes the stage folders. It runs one time for `apps/web-common` and one time for each page. For `apps/web-common`, it also writes `WebCommonNames.cmake`, which gives the names of the shared files to the pages. [WebPrune.cmake](../../../cmake/WebPrune.cmake) runs in the install.

```mermaid
flowchart LR
    subgraph common["apps/web-common"]
        XD["XzDecoder.js<br/>(EmbedWasm.cmake)"] --> SC["WebStage.cmake"]
        CSF["CanvasScaleFix.js"] --> SC
        SC --> CW["web/XzDecoder-c81f07.js<br/>web/CanvasScaleFix-0e6b93.js"]
        SC --> N["WebCommonNames.cmake"]
    end
    subgraph app["apps/logcat-web"]
        L["link iv_logcat_web"] --> P["XzPack.cmake<br/>.wasm.xz, .data.xz"]
        L --> JS["iv_logcat_web.js"]
        P --> SA["WebStage.cmake"]
        JS --> SA
        T["index.html.in"] --> SA
        N --> SA
        SA --> AW["web/iv_logcat_web-3f9a1c.js<br/>web/iv_logcat_web-a07e42.wasm.xz<br/>web/iv_logcat_web-5bd210.data.xz<br/>web/index.html"]
    end
    CW --> I["cmake --install<br/>WebPrune.cmake, then<br/>copy each web/"]
    AW --> I
    CS["CoiServiceWorker.js"] --> I
    I --> D["dist/web/logcat-web"]
```

- `WebStage.cmake` writes the page last, first to `index.html.part`, then renames it. The page is the output that the build tracks. So a build that stops before the end runs the step again.
- The step of a page depends on the app target, on the page template, on `WebCommonNames.cmake` and on the scripts. The link of the app makes its `.xz` files, so the target stands for them. A change to the page template alone writes the page again.
- Each run empties the stage folder first. So the folder holds only the files of the last build.
- `iv_logcat_web.js` makes the workers of the pool from its own URL. So its hashed name needs no change in Emscripten.

### 2.2 Install

This subsection shows how the install keeps one release in the folder.

For each stage folder, the install runs `WebPrune.cmake` and then copies the folder. `WebPrune.cmake` reads the hashed names in the stage folder. For each name, it removes from the folder of the app in `dist/web` the other files with the same stem and the same tail and any hash. It also removes the name without a hash, which builds before this design made.

| In the stage folder | `WebPrune.cmake` removes from `dist/web/logcat-web` | It keeps |
|---|---|---|
| `iv_logcat_web-a07e42.wasm.xz` | `iv_logcat_web-91c3d0.wasm.xz`, `iv_logcat_web.wasm.xz` | `iv_logcat_web-3f9a1c.js`, `iv_scrcpy_web-77aa01.wasm.xz` |
| `XzDecoder-c81f07.js` | `XzDecoder-02b4e9.js`, `XzDecoder.js` | `host.js`, `index.html` |

The match is exact: the stem, a dash, 6 hex digits, the tail. So `iv_logcat_web` does not match `iv_logcat_web2-...`.

### 2.3 Open the page

This subsection shows the page load, and the repair of a page that is out of date.

```mermaid
sequenceDiagram
    participant B as Browser
    participant P as index.html
    participant S as Server
    B->>S: index.html (fixed name)
    B->>S: XzDecoder-c81f07.js, CanvasScaleFix-0e6b93.js
    P->>P: isolate (service worker), as before
    par
        P->>S: host.js
    and
        P->>S: iv_logcat_web-a07e42.wasm.xz, iv_logcat_web-5bd210.data.xz
    end
    P->>S: iv_logcat_web-3f9a1c.js
    P->>P: the app starts, remove the repair mark
    alt a hashed file is missing (404), or a shared script did not load
        alt no repair mark in sessionStorage
            P->>P: set the repair mark
            P->>S: fetch index.html with cache 'reload'
            P->>B: location.reload()
        else repair mark is set
            P->>P: show "Could not load <file>. Reload the page."
        end
    end
```

- The browser runs no script that comes with a 404. So a missing `XzDecoder-c81f07.js` leaves `window.ivXz` unset. The page checks this before it uses `ivXz`.
- The fetch with `cache: 'reload'` puts a new copy of the page into the HTTP cache. So the reload gets the new page, also when the server sends no cache headers.
- The repair mark is in `sessionStorage`, as the mark of the service worker is. So a page that is broken on the server reloads only one time.

## 3. Low-level design

This section shows the parts and their interfaces.

```mermaid
classDiagram
    class iv_web_page {
        <<CMake function, Web.cmake>>
        iv_web_page(target PAGE template FILES KEY=path...)
        packs .wasm and .data with XzPack.cmake
        adds the target target_page
        installs web/ after WebPrune.cmake
    }
    class WebStage_cmake {
        <<CMake script>>
        FOLDER the stage folder
        FILES KEY=path list
        NAMES optional: writes set(IV_KEY name) lines
        COMMON optional: reads the names of the shared files
        TEMPLATE, PAGE optional: writes the page
    }
    class WebPrune_cmake {
        <<CMake script>>
        STAGED the stage folder
        PREFIX the install folder
    }
    class WebCommonNames_cmake {
        <<written by the build>>
        IV_XZ_DECODER_JS
        IV_CANVAS_SCALE_FIX_JS
    }
    class PageTemplate {
        <<index.html.in and the others>>
        @IV_XZ_DECODER_JS@
        @IV_CANVAS_SCALE_FIX_JS@
        @IV_APP_JS@
        @IV_APP_WASM@
        @IV_APP_DATA@
        @IV_NAV_BUTTONS_JS@
        @IV_USER_PLUGINS_JS@
    }
    class ivXz {
        <<XzDecoder.js>>
        unpack(bytes) ArrayBuffer
        fetch(url, onBytes) ArrayBuffer
        load(Module, files, onStatus)
    }
    iv_web_page --> WebStage_cmake : runs at build time
    iv_web_page --> WebPrune_cmake : runs at install time
    WebStage_cmake --> WebCommonNames_cmake : writes for web-common, reads for a page
    WebStage_cmake --> PageTemplate : configure_file @ONLY
    PageTemplate --> ivXz : load(Module, wasm and data names)
```

- **Keys and placeholders.** A key `APP_WASM` sets the variable `IV_APP_WASM` to the hashed name. The page template uses it as `@IV_APP_WASM@`. `iv_web_page` gives the keys `APP_JS`, `APP_WASM` and `APP_DATA` for each app. `NAV_BUTTONS_JS` and `USER_PLUGINS_JS` are shared page files, as `XZ_DECODER_JS` is.
- **`@ONLY`.** `configure_file` replaces only `@NAME@`. The `${...}` of the JavaScript template strings stay as they are.
- **A check before `configure_file`.** `configure_file` writes an empty text for a variable without a value. So `WebStage.cmake` finds each `@IV_...@` in the page template first. If one has no value, the build stops with its name. A page template uses `@` only in placeholders.
- **`ivXz.fetch` errors.** An error for an HTTP status has the field `status`, such as 404. The message stays the same: `<url>: 404 Not Found`. The page uses `status` to know that a file is missing.

## 4. Pseudocode

This section shows the main interfaces as short sketches.

The function in [Web.cmake](../../../cmake/Web.cmake), which replaces `iv_web_pack`:

```cmake
iv_web_page(iv_integrated_web FOLDER integrated-web PAGE index.html.in)
# adds: APP_JS=$<TARGET_FILE>, APP_WASM=<dir>/<target>.wasm.xz, APP_DATA=<dir>/<target>.data.xz
# OUTPUT web/index.html, DEPENDS the target, the files, the template,
#   WebCommonNames.cmake, WebStage.cmake
# install(CODE WebPrune.cmake STAGED=web PREFIX=$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/integrated-web)
# install(DIRECTORY web/ DESTINATION integrated-web COMPONENT web)
```

`WebStage.cmake`:

```cmake
file(REMOVE_RECURSE "${FOLDER}") ; file(MAKE_DIRECTORY "${FOLDER}")
foreach(pair IN LISTS FILES)                 # KEY=path
  file(SHA256 "${path}" sum) ; string(SUBSTRING "${sum}" 0 6 hash)
  # stem and tail split at the first dot of the file name
  file(COPY_FILE "${path}" "${FOLDER}/${stem}-${hash}${tail}")
  set(IV_${KEY} "${stem}-${hash}${tail}")
endforeach()
if(NAMES)    write "set(IV_${KEY} ...)" for each key, to NAMES
if(TEMPLATE) include(COMMON) ; check every @IV_...@ has a value
             configure_file(TEMPLATE "${PAGE}.part" @ONLY) ; rename to PAGE
```

`WebPrune.cmake`:

```cmake
foreach(name IN files of STAGED)             # such as XzDecoder-c81f07.js
  if(name matches "^(.+)-[0-9a-f]{6}(\\..+)$")
    remove each file of PREFIX that matches "^stem-[0-9a-f]{6}tail$", and "stem tail"
```

`XzDecoder.js`:

```js
ivXz.load(Module, {wasm: '@IV_APP_WASM@', data: '@IV_APP_DATA@'}, say);
// fetch: throw Object.assign(new Error(url + ': 404 Not Found'), {status: 404})
```

The script of a page template:

```js
const REPAIRED = 'ivStaleRepaired';
const repairOnce = async (what) => {
  if (sessionStorage.getItem(REPAIRED)) return say('Could not load ' + what + '.\nReload the page.');
  sessionStorage.setItem(REPAIRED, '1');
  await fetch(location.href, {cache: 'reload'}).catch(() => {});
  location.reload();
};
const start = () => isolate().then(...)   // as before, with the hashed names
// ivXz.load rejects with status 404  -> repairOnce(error.message)
// script.onerror of '@IV_APP_JS@'    -> repairOnce('@IV_APP_JS@')
// script.onload                      -> sessionStorage.removeItem(REPAIRED)
const missing = [['@IV_CANVAS_SCALE_FIX_JS@', window.ivFixCanvasScale],
                 ['@IV_XZ_DECODER_JS@', window.ivXz]]  // and ivNav on the integrated page
    .filter(([, loaded]) => !loaded).map(([file]) => file);
if (missing.length) repairOnce(missing.join(', '));
else { ivFixCanvasScale(Module.canvas); start(); }
```

## 5. Tests

This section lists the checks.

- **`web_xz_decoder`** (Node, the real `XzDecoder.js`): `load` takes the two names and loads them. A missing file rejects with `status` 404 and the same message as before.
- **`web_stage`** (a CMake script test, on small files and a small page template):
  - Each name has the form `stem-<6 hex>tail`. The hash is the start of the SHA-256 of the file.
  - The same bytes give the same name. Other bytes give another name.
  - Each copy has the same bytes as its source.
  - The page has the hashed names in place of the placeholders. The `${...}` text stays.
  - A placeholder without a value stops the script with its name.
  - A second run with other bytes leaves only the new files in the stage folder.
- **`web_prune`** (a CMake script test): it removes the old hashed names and the names without a hash. It keeps the new files, the other stems, `host.js`, the pages and `licenses/`.
- **By hand, in the browser:**
  - Each page starts. The Network panel shows only hashed names, and the fixed names of the pages, `CoiServiceWorker.js` and `host.js`.
  - Change the code, build and install again. The page loads the new `.wasm.xz` and the same `.data.xz` from the cache.
  - Rename a hashed file in `dist/web`. The page reloads one time, then shows the error.

## 6. Open points

This section lists the known problems and the open questions.

- **Same bytes from the same input.** The design expects that the same sources give the same `.data.xz` and `.wasm.xz`. Two builds with no change must give the same names. If not, the files are only downloaded again: the result is correct but slower.
- **A cached page with old files that are gone.** The repair needs one reload. A site that keeps the old files for some time, or sends `Cache-Control: no-cache` for the pages, does not need it.
- **Compiled code.** As before, Chrome keeps no compiled code for a module that the page compiles from bytes. Hashed names do not change this.
