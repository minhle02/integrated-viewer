# Web file names: intent

The web build puts a short hash of the content in the name of each file that a page loads, such as `iv_logcat_web-3f9a1c.wasm.xz`. A new release then has new names, so a browser cannot use an old copy of a file with a new page. This document says what the user and a site get. The web build itself is in [web](../web/INTENT.md).

## 1. What the user gets

This section says what the user sees after a new release.

- **No mix of two releases.** A page loads only the files of its own release. The page never starts with an old `.js` and a new `.wasm`, or the opposite.
- **The new release comes with the page.** When the browser gets the new page, the page loads the new files. The user does not clear the cache.
- **Files that did not change come from the cache.** A file with the same content keeps its name between releases. For example, the `.data` file with the fonts often stays the same. The browser then does not download it again.
- **An old page repairs itself one time.** The browser can keep an old copy of the page after the old files are gone. Then a file of the page is missing. The page gets a new copy of itself and loads again, one time. If the file is still missing, the page shows an error.

## 2. What a site gets

This section says what the folder contains and what the site does with it.

The site still gets one folder, `dist/web/`, for a static web server. The server needs no setting.

```
dist/web/
  logcat.html                        fixed name: the address of the app
  iv_logcat_web-3f9a1c.js            the loader of Emscripten
  iv_logcat_web-a07e42.wasm.xz       the app, packed
  iv_logcat_web-5bd210.data.xz       the bundled files, packed
  XzDecoder-c81f07.js                unpacks the .xz files in the page
  CanvasScaleFix-0e6b93.js           the fix of the canvas at some display scales
  CoiServiceWorker.js                fixed name: a service worker has one address
  host.js                            fixed name: the site writes it
  licenses/
```

The other pages (`scrcpy.html`, `terminal.html`, `integrated.html`) have their files in the same form. `integrated.html` also loads `NavButtons-<hash>.js`.

- **Fixed names.** The pages, `CoiServiceWorker.js`, `host.js` and the licenses keep their names. Links to the app do not change.
- **Hashed names.** All other files that a page loads have a hash in the name.
- **One release in the folder.** After `cmake --install`, the folder holds only the files of the last build. The install removes the hashed files of earlier builds.
- **Copying to a server.** A site can copy the new folder over the old one and keep the old files for some time. Then a page that the browser kept still finds its files. This is not necessary.
- **Advice for the server.** A site that can set headers can send `Cache-Control: no-cache` for the `.html` files and `Cache-Control: public, max-age=31536000, immutable` for the hashed files. Then the browser checks the page at each visit and never checks the hashed files. Without these headers, the design still works.

## 3. Rules

This section lists the limits of the design.

- A hash is the first 6 hex digits of the SHA-256 of the file, as the server sends it.
- The build uses only CMake to make the names and to write the pages. It needs no other program.
- All URLs stay relative. The folder still works under a sub-path.
- `XzDecoder.js` loads the files that the page names. It makes no file name itself.
