# Exploring and saving the host's files: design

**Status:** built (2026-12-09). Seen only in tests: the example host's HTTP route has not been run with a browser, as `websockets` is not installed here.

Today, with a host engine (`window.ivRemote`, [phase 5](../../upgrade/05_remote_engine/DESIGN.md)), the explorer shows no root and Save is greyed out. This adds both, for the logs the host serves. Delete is not added.

## 1. What the user gets

- The **File Explorer** tab has one root, named after the ticket in the page's address (for example `android-logs`). It lists the logs the host serves: folders, files, sizes. Ticking files and pressing **Open** opens them as now, through the "put in order" dialog.
- **Save** (next to Open) is enabled when the ticked files are all host files. The browser downloads one file with their text joined in file-name order, as it does for a local capture. The suggested name is the file's name, or `combined.log` for several.
- **Delete** stays greyed out for host files, with the tooltip "Files of the host are not deleted here". The host's files are the host's.
- The top bar's Save (a live stream) stays greyed out: a host's engine has no devices, so nothing streams.
- A host that offers neither call behaves as today: no root, no Save.

## 2. Choices made

| Choice | Why |
|---|---|
| The calls are on `IvRemote`, next to `chooseFiles`, **not** new engine requests | The engine never touches the network and has no folder concept; names, access and downloads are the host's ([phase 5 §1.2](../../upgrade/05_remote_engine/DESIGN.md)). So the wire schema does not change, and an older host keeps working. |
| `list` and `save` are optional on `IvRemote` | The page offers what its host supports. The app asks `isOffered` for each. |
| The root's path is the ticket's name, so a listed name is an engine name | `android-logs/log01` is what `OpenFiles` takes, so ticked rows go to `FilesChosen` unchanged. No prefix is stripped anywhere. |
| The host makes the joined download; the page only starts it | A log may be large, and may not be downloaded to the host yet. The browser streams it from the host, so no log is held in the page's memory, and the host is the one that checks access. |
| No delete | There is no safe general meaning of deleting a ticket's log on a host. A host that wants it can add it later, the same way. |

## 3. The host's calls

```ts
interface IvRemote {
  // existing: send, onReceive, onClose, chooseFiles
  /** The ticket's name: the root folder of list(). Without it, no root. */
  rootFolder?: string;
  /** What is in a folder of the host: `rootFolder`, or one of its folders. */
  list?(folder: string): Promise<IvRemoteEntry[]>;
  /** Starts a download of these files, one after another, as one file named
   *  `fileName`. Resolves once it has started, rejects with why it cannot. */
  save?(names: string[], fileName: string): Promise<void>;
}
interface IvRemoteEntry { name: string; folder: boolean; size?: number }
```

- `name` is the whole name (`android-logs/log01`), not the last part, so rows need no joining.
- A name the app sends is always one it was given by `list` or `chooseFiles`. The host must still check it against the ticket: the page can be changed by whoever uses it.
- `save` joins in the order given. The app sorts the names first, as it does for local files.

The JSON below belongs to the **example host** only. The app sees `IvRemote`'s promises and never the JSON, so a real host answers them however it likes (REST, GraphQL, its own socket). The socket's binary messages are the engine's and use FlatBuffers; these calls are the host's own API, as `chooseFiles` is, and small (a listing, a list of names, once per click), so they are not in `logcat.fbs`.

The example host (`sdk/python/examples/host.py`, `remote.ts`) speaks them as more of its JSON text messages and one HTTP route:

```text
-> {"list": "android-logs"}                  <- {"entries": [{"name": "...", "folder": false, "size": 123}]}
-> {"save": ["android-logs/log01", ...]}     <- {"url": "/remote/save/<token>"}   (or {"error": "..."})
```

`remote.ts` then makes the browser fetch the url with an `<a download>`, so the file is saved from the host's response, not through the socket. The route joins the logs, getting each one first if it is not on disk yet, as `on_open` does.

## 4. Parts

```mermaid
flowchart LR
    View["ExplorerPanel / Save"] --> App["app: ExplorerUpdate, SaveUpdate"]
    App -->|"ListFolder, SaveFiles (Cmd)"| Eff["LogcatEffects"] --> WH["WebHost"]
    WH -->|"host folder"| RL["RemoteLister"]
    WH -->|"host files"| RS["RemoteSaver"]
    RL --> BR["BrowserRemote (JS)"]
    RS --> BR
    BR --> IV["window.ivRemote"]
```

| Where | Change |
|---|---|
| `apps/web/server/src/IvRemote.ts`, `remote.ts` (+ `remote.spec.ts`) | The three optional members; `remote.ts` answers `list` and `save` over the socket, in order, as it does for `chooseFiles`. |
| `modules/platform/src/web/BrowserRemote.js`, `BrowserRemote.h` | `offersList()`, `offersSave()`, `rootFolder()`, `list(folder, done)`, `save(names, fileName, done)`: async, results given back on the main thread. |
| `modules/platform` `RemoteLister`, `RemoteSaver` (new, web only) | Thin classes over those calls, like `RemoteFilePicker`. Each turns the answer into `FolderListing` or `Saved`. |
| `apps/web/WebHost.*` | `listFolder`: a folder under the host root goes to `RemoteLister` (no pool task: it is already asynchronous). `canSave`: also true when the host offers `save`. `saveFiles`: sources under the host root go to `RemoteSaver` and nothing is copied locally. `chooseSaveFile` already gives only a name. |
| `apps/web/WebApp.cpp` | `ExplorerStarted` gets the host root; `SaveAvailable` follows `canSave`. |
| `ExplorerMsg.h`, `ExplorerState.h`, `ExplorerRows.*` | `ExplorerStarted` gains `hostFiles` (optional path). It is a second root, not `pastStreaming`. `savable` is true for files directly under `pastStreaming` or anywhere under `hostFiles`; `deletable` stays `pastStreaming` only. A mix of the two is neither. |
| `ExplorerPanel.cpp` | The Delete tooltip for host files. |
| `sdk/python/examples/host.py` | The two messages and the save route. |

`SaveUpdate`, `SavePressed`, the status line note and `tellBusy` do not change: a host's file is not in use by this window, as it is only read by the host's engine.

## 5. Risks

- **Names are the host's trust boundary.** The example host must refuse names outside the ticket (`..`, another ticket). This is the host's job and the example shows it, with a test.
- **The download starts, not finishes.** The page cannot see a browser's download end, so "Saved" means "the download started", as it does for local captures now.
- **Large listings.** The explorer already limits a folder (`ListingDone.hidden`); the host may send more, and the limit applies the same.
- **Safari and popups.** The download is started from the answer to a click, which can be late; the same risk as [save §5.5](../save/DESIGN.md), seen only in a browser.

## 6. Steps

Each builds, passes the tests, and can be committed alone.

1. **Page side:** `IvRemote.ts`, `remote.ts`, `remote.spec.ts` (list and save answered in order, errors, a lost connection rejects them).
2. **App side of the calls:** `BrowserRemote` additions, `RemoteLister`, `RemoteSaver`, node tests with a fake `window.ivRemote`.
3. **Explorer and Save:** `WebHost`, `WebApp`, the explorer state and rows, tests in `ExplorerUpdateTest`, `ExplorerRows` tests and a web host test; docs ([explorer §3 roots table](../explorer/DESIGN.md), [save](../save/DESIGN.md)) and the web checklist.
4. **Example host:** `host.py` messages, the save route, `test_engine.py`-style test for a name outside the ticket.

### By hand (you)

1. Run `host.py` on an `android-logs.zip` and open the page with `?ticket=android-logs`: the explorer shows the logs with sizes.
2. Tick two, press Open: the order dialog, then the rows.
3. Tick two, press Save: one download with both logs' text, in name order.
4. Delete is greyed out with its tooltip; the top bar's Save is greyed out.
5. Stop the host and press Save: the status line says why it was not saved.
