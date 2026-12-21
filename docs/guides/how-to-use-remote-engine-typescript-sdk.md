# Using the remote engine from TypeScript

This guide tells you how to put the logcat viewer into your own TypeScript UI. The VSCode extension uses this SDK. The design is in [the remote engine design](../features/remote-engine/DESIGN.md#7-the-typescript-sdk-and-the-app-client).

The SDK `ivlogcat` has two parts. You use both.

| Part | Runs in | Holds |
|---|---|---|
| `ivlogcat/node` | Node: an extension host, or a local server | `Program`. It starts the program `iv_logcat_host` and passes its messages. |
| `ivlogcat/web` | A page, or a webview | `Viewer`. It holds the app in WebAssembly. Your UI sends intents to it and draws its state. |

```mermaid
flowchart LR
    subgraph Page["a page, or a webview"]
        UI["your UI"] -- "intents" --> V["Viewer"]
        V -- "state parts" --> UI
    end
    subgraph Node["Node"]
        P["Program"]
    end
    V <-- "kind and bytes,<br/>over your link" --> P
    P <-- "stdin and stdout" --> E["iv_logcat_host"]
```

These are the words that this guide uses.

| Word | Meaning |
|---|---|
| **engine** | The part that reads, filters and searches the logs. It runs in the program `iv_logcat_host`. |
| **app** | The C++ app in WebAssembly, inside `Viewer`. It decides what to show. |
| **intent** | A thing that the user does, such as "open these files" or "scroll 3 rows". |
| **state part** | One part of the state of the app, such as the files or the rows of the log. Its type is `Section`. |
| **frame kind** | Says what a message between `Viewer` and `Program` holds. You pass it on with the bytes. |

**Your UI only draws and takes input.** The app decides everything: what to load, which rows to show, the scroll, and the selection. Your UI does not match patterns, and it does no scroll or selection arithmetic.

## 1. Build the SDK

This section tells you how to build the package.

You need Emscripten and Node.js 22 or newer. See [the development guide](../development.md#typescript-sdk).

```sh
cd sdk/typescript
npm install
npm run build       # builds the preset webview-release, then the package, into dist/
```

The package is not on npm. Add it as a local dependency:

```json
"dependencies": { "ivlogcat": "file:../../sdk/typescript" }
```

The package does not hold `iv_logcat_host`. Build the program with a preset, for example `macos-release` or `linux-musl-release`. Then give its path to `Program.start` as `program`, or set `IV_ENGINE_PROGRAM`. The VSCode extension puts the program in its own package, and gives its path.

The module of the app is `ivlogcat/iv_client.wasm`. Serve this file to the page, or give its bytes to `Viewer.create`. It does not need `SharedArrayBuffer`, so the page does not need to be cross-origin isolated.

## 2. The Node side: `Program`

This section tells you how to start the program and pass on its messages.

```ts
import {Program} from 'ivlogcat/node';

const program = Program.start({
  program: '/path/to/iv_logcat_host',
  cacheFolder: '/path/to/caches',   // optional
  logLevel: 'info',                 // optional, default 'warning'
});
program.onMessage((kind, bytes) => link.toPage(kind, bytes));
program.onLog((record) => console.log(record.text));
program.onClose((why) => link.closedToPage(why));

// From the page:
link.onFrame((kind, bytes) => program.send(kind, bytes));

// When the page goes away:
await program.close();
```

`link` is your own code. In VSCode, it is `postMessage` of the webview. See [ViewerTab.ts](../../apps/vscode/src/vscode/ViewerTab.ts).

| Option | Meaning |
|---|---|
| `program` | The path of `iv_logcat_host`, or the words that start it. Without it, the SDK uses `IV_ENGINE_PROGRAM`. |
| `cacheFolder` | Where the caches of the files of a host are kept. |
| `captureFolder` | Where the logs of streams are written. With it, the program streams from the devices of this machine. |
| `threads` | Threads that read and parse, from 1 to 256. Without it, the program uses its default. |
| `logLevel` | `fatal`, `error`, `warning`, `info`, `debug` or `verbose`. |

- Start **one** `Program` for each `Viewer`.
- `send` takes only the kinds `EngineMessage` (0) and `StreamMessage` (3). Another kind throws `RangeError`. Pass the bytes on as they are.
- `onClose` tells you that the program ended, when you did not call `close`. The text has the last 20 lines of stderr. Pass it to `Viewer.closed`.
- `close()` closes the input of the program. It waits up to 10 seconds. Then it kills the program.

> **Warning.** `Program` always starts the program with `--open-paths`. So its viewer can name any file of this machine. That is correct when the viewer is the user's own, as in VSCode. A server that serves other people must not pass their messages to a `Program`. For that, use [the Python SDK](how-to-use-remote-engine-python-sdk.md).

## 3. The page side: `Viewer`

This section tells you how to start the app in the page.

```ts
import {Viewer, view, type ViewerHost} from 'ivlogcat/web';

const host: ViewerHost = {
  send: (kind, bytes) => link.toNode(kind, bytes),
  chooseFiles: async () => askUserForFiles(),          // [] if the user gives up
  chooseSaveFile: async (name) => askUserWhereToSave(name),  // undefined if the user gives up
  copyFile: async (source, destination) => copyAndCountBytes(source, destination),
  setClipboard: (text) => void navigator.clipboard.writeText(text),
};

const viewer = await Viewer.create(wasmUrl, host, {streams: false});
const stop = viewer.onState((part) => draw(part));

// From Node:
link.onFrame((kind, bytes) => viewer.received(kind, bytes));
link.onClosed((why) => viewer.closed(why));

// When the page goes away:
stop();
viewer.dispose();
```

- `wasmUrl` is a URL, or the bytes of `iv_client.wasm`.
- No method of `ViewerHost` can call the viewer before it returns. Give the answers through the promise.
- The paths of `chooseFiles`, `chooseSaveFile` and `copyFile` are paths of the machine that runs the program. On Windows, the SDK changes `\` to `/` for you.
- `onState` gives you the newest of each state part at once. After that, it gives each state part when it changes. It returns the function that removes the listener.
- After `dispose()`, the viewer tells you nothing and asks you nothing.

See [Main.ts](../../apps/vscode/webview/Main.ts) and [ViewBridge.ts](../../apps/vscode/webview/core/ViewBridge.ts) for a full page.

## 4. Send intents

This section tells you how to ask the app to do something.

An intent is an object class of [view.fbs](../../modules/logcat/client/schema/view.fbs), with the suffix `T`. Make one, and send it:

```ts
viewer.send(new view.OpenPathsT(['/logs/a.log', '/logs/b.log'], true));
viewer.send(new view.TableResizedT(view.PanelId.Log, 40, new view.TrackT(600, 20)));
viewer.send(new view.TableScrolledT(view.PanelId.Log, 3));
```

- `OpenPathsT(paths, arrange)`: with `arrange`, the user puts the files in order first.
- Send `TableResizedT` when a table is shown, and each time its size changes. It tells the app how many rows fit, and the length of the scroll bar track. Without it, the app sends no rows.
- A value that is not an intent throws `TypeError`.

The groups of intents are in [the view bridge](../features/remote-engine/DESIGN.md#75-the-view-bridge): files, filters, the quick filter, search, tables, bookmarks, and the stream.

## 5. Draw the state

This section tells you how to read the state parts.

Each state part is a FlatBuffers reader. It copies nothing. Check its class, and read its fields:

```ts
function draw(part: Section): void {
  if (part instanceof view.LogSection) {
    const rows = part.rows();
    const count = rows?.rowCount() ?? 0n;          // all rows of the panel
    for (let i = 0; i < (rows?.rowsLength() ?? 0); ++i) {
      const row = rows!.rows(i)!;
      const text = row.message()?.textArray();       // UTF-8 bytes
      // draw the row at number rows!.firstHeld() + BigInt(i)
    }
  }
}
```

- The app sends each state part whole.
- A table holds the rows in view, and some rows around them. You cannot ask for rows. Send a scroll intent, and the app sends the new rows.
- Text is UTF-8 bytes. Each cell has spans to highlight, which count bytes. Cut the bytes at the spans first. Then decode each part.
- A color is the number of a mark color. Map it to a color of your theme.
- The state holds the flags that the app calculates, such as whether Apply does something. Use them. Do not calculate them again.

The state parts are `FilesSection`, `FiltersSection`, `LogSection`, `SearchSection`, `StreamSection`, `BookmarksSection` and `NoticesSection`. [The view bridge](../features/remote-engine/DESIGN.md#75-the-view-bridge) lists what each holds. The VSCode screens in [apps/vscode/webview](../../apps/vscode/webview) draw all of them.

## 6. Streams from devices

This section tells you how to stream logs from Android devices.

1. In Node, give `captureFolder` to `Program.start`. The program then streams from the ADB server of this machine.
2. In the page, give `{streams: true}` to `Viewer.create`.
3. Send the stream intents, such as `DeviceChooseT` and `StreamStartT`. Draw `StreamSection`.

To save a capture, the app calls `chooseSaveFile`, then `copyFile`.

## 7. The link between the two sides

This section tells you what your link must carry.

Your link carries two kinds of message:

| Message | From | To |
|---|---|---|
| A frame kind and its bytes | Either side | `Program.send`, or `Viewer.received` |
| The program closed, and why | Node | `Viewer.closed` |

- Keep the order of the messages.
- Keep the bytes as they are. In VSCode, `postMessage` carries a `Uint8Array` as it is.
- The answers of `chooseFiles`, `chooseSaveFile` and `copyFile` are yours to carry. VSCode asks the extension and waits for its answer.

## 8. Tests

`npm test` in `sdk/typescript` runs the tests of the SDK. They use the program in `build/macos-release`, or the program that `IV_ENGINE_PROGRAM` names. See [the development guide](../development.md#typescript-sdk).
