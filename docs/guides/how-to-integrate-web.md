# Adding the web viewer to your site

<!-- from: docs/features/web/INTEGRATION.md -->

This guide tells you how to add the web viewer to your site. The viewer is a static WebAssembly build of a logcat viewer. Alone, it opens local files. To stream from Android devices, your site gives the viewer connections to an ADB server.

**You override no C++ class.** Everything you write is JavaScript or TypeScript, plus whatever your server needs.

| You want | You write |
|---|---|
| Local files only | Nothing. [Serve the files](#1-serve-the-viewer) |
| Devices, over your own connection | [`IvAdbHost` and `IvAdbStream`](#3-your-own-connection-ivadbhost-and-ivadbstream), and a relay on your server |
| Devices, with a PacketMux backend like ours | [A `SessionManagerConfig`](#4-a-packetmux-backend-sessionmanagerconfig): your addresses and your token |
| One scrcpy on the device for all viewers | [`IvMirrorHost`](#6-a-shared-mirror-ivmirrorhost), and a backend that runs scrcpy |
| Devices, with PacketMux over another kind of connection | [A PacketMux `Transport`](#5-packetmux-over-your-own-connection-transport) |

**PacketMux** is the session protocol that our backend uses. A **relay** is the part of your server that passes bytes between the page and the ADB server.

```mermaid
flowchart LR
    V["Viewer<br/>(WASM)"] -- "window.ivAdbHost" --> H["host.js<br/>yours"]
    H -- "your network" --> S["your server"]
    S -- "TCP" --> A["ADB server<br/>127.0.0.1:5037"]
    A --- D["devices"]
```

The viewer does not know about WebSockets, WebRTC, addresses or tokens. All of these are behind `window.ivAdbHost`.

## 1. Serve the viewer

This section tells you how to build the viewer and serve its files.

Build the viewer. You need Emscripten, with `EMSDK` set. We use version 6.0.6.

```sh
cmake --preset web-release
cmake --build --preset web-release
cmake --install build/web-release --component web --prefix dist/web
```

The install makes `dist/web/logcat-web/` and `dist/web/integrated-web/`. Each folder is complete. This guide uses `logcat-web`.

| File in `dist/web/logcat-web/` | What it is |
|---|---|
| `index.html` | The page that starts the viewer |
| `iv_logcat_web-<hash>.js`, `iv_logcat_web-<hash>.wasm.xz`, `iv_logcat_web-<hash>.data.xz` | The viewer and its fonts: 2.8 MB, packed with xz. The page unpacks them |
| `XzDecoder-<hash>.js` | Unpacks the `.xz` files in the page |
| `CoiServiceWorker.js` | Adds the two headers below, if your server does not add them |
| `CanvasScaleFix-<hash>.js` | Lets the viewer draw at display scales such as 1.15 |
| `licenses/` | Include them with the viewer |
| `host.js` | **Yours.** The commands above do not create it |

`<hash>` is 6 hex digits of the SHA-256 of the file. A file gets a new name only when its content changes. The install removes the files of earlier builds. See [web file names](../features/web-file-names/INTENT.md).

Put the folder anywhere on your site, for example `/viewer/`. All addresses in it are relative. Link to the folder with the `/` at the end, such as `/viewer/`. Without the `/`, the relative addresses are wrong.

**Requirements:**

- **HTTPS**, or `localhost`.
- The viewer uses threads, so the page must be cross-origin isolated. Send these two headers with the viewer's files:

  ```
  Cross-Origin-Opener-Policy: same-origin
  Cross-Origin-Embedder-Policy: require-corp
  ```

  If you do not send them, `CoiServiceWorker.js` adds them and reloads the page once. Sending them yourself is better. It also avoids a clash with a service worker of your own.
- **Give it a page of its own.** The viewer fills the document. It hides everything else in `body`. So it cannot go into a `div` of an existing page. Link to it, or open it in a new tab.
- A frame is possible only if **the page around it is also cross-origin isolated**. This affects what the outer page may load. So a new tab is much simpler.
- With `Cross-Origin-Embedder-Policy`, anything the page loads from another origin needs CORS or a `Cross-Origin-Resource-Policy` header.
- With `Cross-Origin-Opener-Policy`, the viewer's page has no `window.opener` link to your page. Pass credentials by cookie or by storage of the same origin. Do not pass them by calling into the opening page.
- Serve `.js` files as JavaScript. The `.xz` files can have any type. The page unpacks them, so do not configure compression for them: it gains nothing.
- **Caching.** If you can set headers, send `Cache-Control: no-cache` for the `.html` files and `Cache-Control: public, max-age=31536000, immutable` for the files with a hash in their names. Then a browser checks the page at each visit and never downloads an unchanged file again. Without these headers, the viewer still works: a page that the browser kept from an earlier version, and whose files are gone, loads itself again one time.

If your site has a Content Security Policy (not tried by us): `index.html` has an inline script and an inline style. The viewer also needs WebAssembly and workers from its own origin.

## 2. Give it devices: `host.js`

This section tells you how to write `host.js`, which gives the viewer its connections to devices.

`index.html` imports `./host.js`, from its own folder. Then it starts the viewer. The module sets `window.ivAdbHost`.

- Set `window.ivAdbHost` **while the module loads**. The viewer looks for it once, at start. Do slow work, such as fetching a token, inside `open`.
- Without it, the viewer works with files. It shows no device controls. A missing or broken `host.js` only logs a message in the console.
- `host.js` is any ES module. Plain JavaScript is enough.
- Do not edit the files that the install puts in `dist/web`. The next install overwrites them.
- To add plugins, set `window.ivPlugins`. To give a plugin a value, such as a ticket in the address of the page, set `window.ivPluginArgs` by the name of the plugin: `window.ivPluginArgs = {'remote-logs': {ticket}}`. The viewer reads both one time, at the start. See [the plugin guide](../../sdk/lua/README.md#8-install-a-plugin), and the example [remote-logs](../../sdk/lua/examples/remote-logs/README.md#a-link-to-a-ticket) for a site that keeps its own page of tickets.
- To give the page a title, set `window.ivTitle` to a string while the module loads, such as `window.ivTitle = "AAOS-48213"`. The viewer shows it at the left end of the menu bar, and the tab shows `AAOS-48213 — Integrated Viewer`. The viewer reads it one time, at the start.

This is the whole contract, in [IvAdbHost.ts](../../apps/web-common/server/src/IvAdbHost.ts):

```ts
export interface IvAdbStream {
  read(options: {signal: AbortSignal}): Promise<Uint8Array | null>;
  write(bytes: Uint8Array): Promise<void>;
  close(): void;
}

export interface IvAdbHost {
  open(options: {signal: AbortSignal}): Promise<IvAdbStream>;
}
```

**One `IvAdbStream` is one TCP connection to the ADB server.** The bytes are the ADB server's own protocol. Forward them unchanged.

## 3. Your own connection: `IvAdbHost` and `IvAdbStream`

This section shows how to build `IvAdbHost` and `IvAdbStream` over your own connection.

The code below is a mock. Fill in the parts that connect to your server.

```ts
import type {IvAdbHost, IvAdbStream} from './IvAdbHost';

// Stands for whatever carries bytes between the page and your server.
interface MyConnection {
  receive(signal: AbortSignal): Promise<Uint8Array | null>;
  send(bytes: Uint8Array): Promise<void>;
  drop(): void;
}
declare function connectToMyServer(signal: AbortSignal): Promise<MyConnection>;

class MyAdbStream implements IvAdbStream {
  constructor(private readonly connection: MyConnection) {}

  async read({signal}: {signal: AbortSignal}): Promise<Uint8Array | null> {
    // if bytes are queued: remove the first piece and return it
    // if close() was called, or the server finished: return null
    // if the connection was lost: throw new Error('why, in words for the user')
    // else wait for one of the above, or for signal's "abort":
    //   throw signal.reason, and keep every byte for the next call
    return this.connection.receive(signal);
  }

  async write(bytes: Uint8Array): Promise<void> {
    // send all of bytes; resolve once they are accepted, throw if they cannot be
    // within 10 s, or the viewer gives up and closes the stream
    await this.connection.send(bytes);
  }

  close(): void {
    // drop the connection now; a waiting read returns null,
    // and a waiting write should reject
    this.connection.drop();
  }
}

class MyAdbHost implements IvAdbHost {
  async open({signal}: {signal: AbortSignal}): Promise<IvAdbStream> {
    // authenticate if needed, then open ONE new connection to your relay
    // if signal aborts first: close what was started, and throw signal.reason
    // on failure: throw new Error('why, in words for the user')
    return new MyAdbStream(await connectToMyServer(signal));
  }
}

window.ivAdbHost = new MyAdbHost();
```

### Rules the viewer depends on

Your code must follow these rules. The viewer depends on them.

A thread of the viewer sleeps while it waits for your promise. For `open` and `read`, it waits until you settle the promise. So **a promise that ignores its signal and never settles hangs that part of the viewer**.

| Rule | Why |
|---|---|
| `open` rejects when its signal aborts | The viewer gives up after 15 s, and it uses this signal only |
| `read` rejects when its signal aborts, and loses no bytes | The viewer aborts reads all the time, as often as ten times a second. Any rejection of an aborted read means "nothing yet" |
| `read` never returns an empty array | The viewer would ask again at once. That makes a busy loop |
| Do not reuse an array that `read` returns | The viewer may keep part of it for later calls |
| `write` settles within 10 s | After 10 s, the viewer fails the write and closes the stream. `write` has no signal |
| `close` ends a waiting `read` (with `null`) and a waiting `write` (by rejecting) | The viewer uses `close` to end a stream. The viewer does not wait for either |
| Several streams are open at once | One stream watches the device list for as long as the page lives. Another carries the log |
| Receive from your server only as fast as the viewer calls `read` | Otherwise, memory grows without limit under a busy log |
| Error messages are for people | The viewer shows them |
| `open` may be called again and again | With no server, the viewer retries after 0.5 s. Then it waits twice as long each time, up to 8 s. Do not open a login popup from `open` |

On one stream, only one `read` or `write` runs at a time. The `bytes` given to `write` is a copy. You may keep it. A piece may be any size. Piece boundaries mean nothing.

### Your server: a relay

This section describes what the relay does on your server.

```
on a new connection from the page:
    check who is asking (cookie or token), and the Origin header
    tcp = connect to 127.0.0.1:5037        # failure: refuse, and say why
    copy page -> tcp and tcp -> page, each only as fast as the other side takes it
    when either side ends or fails: close both
```

- The ADB server must already run on that machine. Start it with `adb start-server`. The web viewer cannot start it.
- **This endpoint controls every device attached to that machine.** It gives shell access, lets you install apps, and gives access to files. Never expose it without authentication.
- The viewer requests only three services. They are `host:track-devices`, `host:transport:<serial>` and `exec:logcat -v threadtime -T 1`. Your relay may refuse everything else. Each request has 4 hex digits of length, then the name.

## 4. A PacketMux backend: `SessionManagerConfig`

This section tells you how to use our backend with your own addresses and your own token.

[apps/web-common/server](../../apps/web-common/server) is a complete host. `AdbHost` implements `IvAdbHost`. It works over one shared PacketMux session. It has WebRTC, with a WebSocket fallback. You only state where your backend is. Change the code inside the `if` at the bottom of [host.ts](../../apps/web-common/server/src/host.ts) to this:

```ts
const config: SessionManagerConfig = {
  // Called for every dial, so a refreshed token is picked up.
  wsUrlFor: () => `wss://${location.host}/my/transport/ws?token=${myToken()}`,
  // Only for mode 'webrtc'.
  rtcOfferUrlFor: () => `/my/transport/rtc/offer?token=${myToken()}`,
  mode: 'webrtc', // or 'websocket'
};

const {adb, mirror} = createHosts(
  window,
  (rtcExtension) => new SessionManager({...config, rtcExtension}),
);
window.ivAdbHost ??= adb;
window.ivMirrorHost ??= mirror; // only if your backend has section 6.2
```

```sh
cd apps/web-common/server
npm install
npm run build:host      # writes host.js, one file, into each folder of dist/web
npm test                # with IV_BACKEND_URL set, also tries a backend with our paths and no token
```

Your backend needs these parts:

| Part | Detail |
|---|---|
| PacketMux server | Version 0.3.0. This is the version that `package.json` names |
| Stream kind `tcp-forward` | Params `{port: int, host: string = "127.0.0.1"}`. It connects there and copies data both ways. Allow only the loopback address and port 5037 |
| WebSocket endpoint | Each binary message holds one PacketMux frame |
| WebRTC offer endpoint (optional) | Accepts `POST {session_id, sdp}`. The endpoint answers with `{sdp}`. Status 409 means no free slot. 403 means refused. 404, 405 or 501 means not offered. Any failure falls back to the WebSocket |
| WebRTC data channel | Label `transport`. It is negotiated, has id 0, and is ordered. It uses no STUN or TURN |

Our `host.ts` expects both endpoints on the page's origin. So there is no CORS and no mixed content. For local work, [vite.config.js](../../apps/web-common/server/vite.config.js) forwards `/api` to `http://127.0.0.1:7878`. The security notes in section 3 apply here too.

## 5. PacketMux over your own connection: `Transport`

This section tells you how to run PacketMux over your own connection. You write a `Transport` class.

Implement the PacketMux `Transport`. Usually, extend `PushTransport`:

```ts
import {PushTransport} from 'packetmux';

// Stands for your connection. It must carry whole messages, in order.
interface MyPipe {
  queuedBytes: number;
  onMessage: (message: Uint8Array) => void;
  onClose: () => void;
  send(message: Uint8Array): void;
  close(): void;
}

class MyTransport extends PushTransport {
  constructor(private readonly pipe: MyPipe) {
    super();
    // set these before the first message can arrive, so none is lost
    pipe.onMessage = (message) => this.handleMessage(message);
    pipe.onClose = () => this.handleClose();
    // set this.maxMessageSize if the pipe carries less than 1 MiB
  }

  get bufferedAmount(): number {
    return this.pipe.queuedBytes; // accepted, and not yet sent
  }

  protected sendMessage(message: Uint8Array): void {
    this.pipe.send(message);
  }

  protected closeSource(): void {
    this.pipe.close();
  }
}
```

Then make the private `dial(sessionId)` method of [SessionManager](../../apps/web-common/server/src/tunnel/SessionManager.ts) return it:

```ts
private async dial(sessionId: string): Promise<Transport> {
  // open your connection, telling the server sessionId; reject if it fails
  return new MyTransport(await openMyPipe(sessionId));
}
```

Keep `SessionManager`. It reconnects. It starts a new session if the server forgets the old one. `AdbHost` stays as it is.

## 6. A shared mirror: `IvMirrorHost`

This section tells you how to run one scrcpy for all viewers of a device. It is optional, and it is only for `integrated-web`.

Without it, each viewer starts a scrcpy of its own through `ivAdbHost`. Many of them can stop a device. With it, your backend runs scrcpy one time for each display, and gives its video to all viewers.

Set `window.ivMirrorHost` while the module loads, as you do for `window.ivAdbHost`. The user then picks the mirror source on the Settings page. Set `isDefault` to true to make yours the default. The contract is in [IvMirrorHost.ts](../../apps/web-common/server/src/IvMirrorHost.ts), and the rules for the host are in [the design](../features/shared-mirror/DESIGN.md#21-rules).

**Use WebRTC, with the video on a media track.** WebRTC goes direct to your backend, also where HTTP goes through a proxy that is far away. You can give H.264 packets from a WebSocket to `packet`, but we strongly discourage it.

### 6.1 Rules for your backend

| Rule | Why |
|---|---|
| Run one scrcpy for each pair of serial and display. Stop it after the last viewer leaves | This is the purpose |
| Use scrcpy 4.1, as the viewer does | Version 3.1 does not notice a rotation on new versions of Android |
| Send the H.264 of scrcpy as it is. Do not encode it again | It costs time and quality |
| Put SPS and PPS in front of each key frame | A viewer can start at any key frame |
| Give a new viewer the last key frame and all packets after it, or ask scrcpy for a new video | A still screen sends no packets. The viewer would show nothing |
| Ask scrcpy for a key frame each second, and start at 8 Mbit/s | A viewer that lost a packet recovers in 1 s. A very large key frame is easy to lose |
| Give each finger of each viewer its own pointer id | All viewers send the same ids |
| When a viewer leaves, lift its fingers and its keys | Otherwise the device keeps them down |
| After a rotation, ignore a touch that has the old video size, except an `up` | The point is wrong, but the finger must go up |
| Check who the viewer is | The input controls the device |
| Limit the speed of ADB while a mirror runs, below the speed of the connection | A large file copy slows the touches and the video |

### 6.2 Our messages

Our [MirrorHost.ts](../../apps/web-common/server/src/tunnel/MirrorHost.ts) works with a backend that has these parts. With another backend, write your own `IvMirrorHost`.

- The offer of section 4 has two video media lines, `recvonly`. Answer with H.264 on `sendonly` tracks. Line 0 and line 1 are the values of `track`.
- There is a second data channel. Its label is `mirror`. It is negotiated, has id 1, and is ordered.
- Each message on it is a JSON text. `id` is a number that the viewer picks, and the answers have the same one.

| From the viewer | Answer |
|---|---|
| `{type: "displays", id, serial}` | `{type: "displays", id, displays}`, or `{type: "failed", id, reason}` |
| `{type: "open", id, track, serial, displayId}` | `{type: "started", id, deviceName, width, height}`, then the video |
| `{type: "input", id, input}`, where `input` is an `IvInput` | None |
| `{type: "close", id}` | None |

The backend also sends `{type: "sized", id, width, height}` when the video has a new size, and `{type: "stopped", id, reason}` when the mirror is over.

## 7. Check it

This section tells you how to test the connection in the browser.

Open the browser console on the viewer's page. Run this code:

```js
const patience = () => ({signal: AbortSignal.timeout(10000)});
const stream = await ivAdbHost.open(patience());
await stream.write(new TextEncoder().encode('000chost:version'));
console.log(new TextDecoder().decode(await stream.read(patience())));  // starts with OKAY
stream.close();
```

Then follow the [checklist](../development.md).

| You see | Likely cause |
|---|---|
| "This viewer needs HTTPS (or localhost)." | The page is served over plain HTTP |
| "This viewer cannot start threads here." | The page is not cross-origin isolated. The headers are missing, or the page around a frame is not isolated |
| No device controls | `ivAdbHost` was not set before the viewer started. Look for "No devices" in the console |
| "adb not reachable" | `open` rejects, or the connection ends. The status line says why |
| The device list never arrives | `open` or `read` ignores its signal |
| No choice of the mirror source in Settings | `ivMirrorHost` was not set before the viewer started |
| "the shared mirror needs WebRTC…" | The session uses the WebSocket. Look for "WebRTC unavailable" in the console, which has the reason |
| "the host did not take the data in time" | `write` took more than 10 s, or never settled |

## 8. What the viewer stores

This section describes the files that the viewer writes to the browser.

The viewer also writes each stream to the origin's private file system (OPFS). The file name is `temp-live-run/logcat-<ns>.log`. The viewer deletes files older than 3 days. It does this when it next starts with devices. Other scripts of the same origin can read these files. Logs can hold personal data. Choose the origin with that in mind. Streaming needs a browser that has `createSyncAccessHandle`.
