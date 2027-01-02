# Web: intent

The log viewer runs in a browser. It is the same app as on the desktop. This document says what the user and a site get.

## 1. What the user gets

This section says what the user can do in the browser.

- The user gets the full app in a browser tab. The app has the same screens, filters, search, bookmarks and streams as the desktop app.
- The user opens log files from the machine with the browser file chooser. The files never leave the machine. The app reads only the files that the user picks. The app cannot write files.
- Large files open. The app reads each file where it is, one block at a time. The app never copies a whole file into memory.
- Caches make filters and search fast. A cache lasts only while the app is open. At the next start, the app removes each cache that no tab holds.
- When the site offers devices, the user streams logs from an Android device. The user saves the captures as downloads.
- When the site offers a remote engine, the user opens logs that are on the site's server. See [the remote engine](../remote-engine/INTENT.md).

## 2. What a site gets

This section says what the site receives and how it adds the app.

The site gets one folder for each app: `dist/web/logcat-web/` and `dist/web/integrated-web/`. A static web server can serve each folder. The folders need no server code. This page describes `logcat-web`.

```
dist/web/logcat-web/
  index.html                     the canvas, the load progress, error messages
  iv_logcat_web-<hash>.js        the loader of Emscripten
  iv_logcat_web-<hash>.wasm.xz   the app, packed: 0.9 MB, 3.7 MB unpacked
  iv_logcat_web-<hash>.data.xz   the bundled fonts, packed: 1.6 MB, 4.2 MB unpacked
  XzDecoder-<hash>.js            unpacks the .xz files in the page
  CanvasScaleFix-<hash>.js       lets the app draw at display scales such as 1.15
  CoiServiceWorker.js            adds the headers that threads need, if the server does not
  licenses/
```

- All URLs are relative. So the folder also works under a sub-path.
- A file name has a hash of its content, so a browser never mixes two releases. See [web file names](../web-file-names/INTENT.md).
- The files are packed for slow networks. The page unpacks them, so the server needs no setting for compression.
- A site can add `host.js` next to `index.html`. The file `host.js` gives the app devices (`window.ivAdbHost`), plugins (`window.ivPlugins`), and values for the plugins (`window.ivPluginArgs`). Without `host.js`, the app opens only local files. A plugin can add the logs of a server: see [log source](../log-source/INTENT.md).
- See [the integration guide](../../guides/how-to-integrate-web.md) for how to add the app to a site.

## 3. Rules

This section lists the limits that the app and the site must respect.

- The page must load over HTTPS or from `localhost`.
- Threads need `SharedArrayBuffer`. The browser gives `SharedArrayBuffer` only on those pages.
- Over plain HTTP to another machine, the app does not start.
- Opening `index.html` from the disk (`file://`) does not work.
- The app never uses the network itself. The file `host.js` gives the app the links.
- The engine, the app layer, the views and the UI kit are the same code as on the desktop.

## 4. Open questions

This section lists what is not yet known or not yet checked.

- Typing with an input method, such as for Korean or Chinese, probably does not work. SDL reports no composition in a browser. Pasting works.
- Some browsers need a recent click before they open the file chooser or write to the clipboard. The app handles the click one frame later. Check each browser.
