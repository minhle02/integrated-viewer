# Adding the web viewer to your site

The viewer is a static, WebAssembly build of a logcat viewer. On its own it opens local files. To stream from Android devices, your site gives it connections to an ADB server.

**You override no C++ class.** Everything you write is JavaScript or TypeScript, plus whatever your server needs.

| You want | You write |
|---|---|
| Local files only | nothing: [serve the files](#1-serve-the-viewer) |
| Devices, over your own connection | [`IvAdbHost` and `IvAdbStream`](#3-your-own-connection-ivadbhost-and-ivadbstream), and a relay on your server |
| Devices, with a PacketMux backend like ours | [a `SessionManagerConfig`](#4-a-packetmux-backend-sessionmanagerconfig): your addresses and token |
| Devices, with PacketMux over another kind of connection | [a PacketMux `Transport`](#5-packetmux-over-your-own-connection-transport) |

```mermaid
flowchart LR
    V["Viewer<br/>(WASM)"] -- "window.ivAdbHost" --> H["host.js<br/>yours"]
    H -- "your network" --> S["your server"]
    S -- "TCP" --> A["ADB server<br/>127.0.0.1:5037"]
    A --- D["devices"]
```

The viewer knows nothing about WebSockets, WebRTC, addresses or tokens. All of that is behind `window.ivAdbHost`.

## 1. Serve the viewer

Build it (Emscripten with `EMSDK` set; we use 6.0.6):

```sh
cmake --preset web-release
cmake --build --preset web-release
cmake --install build/web-release --component web --prefix dist/web
```

| File in `dist/web/` | What it is |
|---|---|
| `index.html` | the page that starts the viewer |
| `iv_web.js`, `iv_web.wasm`, `iv_web.data` | the viewer and its fonts, about 5 MB before compression |
| `CoiServiceWorker.js` | adds the two headers below, if your server does not |
| `licenses/` | ship them with it |
| `host.js` | **yours**. The commands above do not make it |

Put the folder anywhere on your site, such as `/viewer/`. All its addresses are relative.

**Requirements:**

- **HTTPS**, or `localhost`.
- The page must be cross-origin isolated, because the viewer uses threads. Send these with the viewer's files:

  ```
  Cross-Origin-Opener-Policy: same-origin
  Cross-Origin-Embedder-Policy: require-corp
  ```

  Without them, `CoiServiceWorker.js` adds them and reloads the page once. Sending them yourself is better, and avoids a clash with a service worker of your own.
- **Give it a page of its own.** The viewer fills the document and hides everything else in `body`, so it cannot go into a `div` of an existing page. Link to it, or open it in a new tab.
- A frame is possible only if **the page around it is cross-origin isolated too**. That affects what the outer page may load, so a new tab is much simpler.
- With the second header, whatever the page loads from another origin needs CORS or a `Cross-Origin-Resource-Policy` header.
- With the first header, the viewer's page has no `window.opener` link to yours. Pass credentials by cookie or storage of the same origin, not by calling into the opening page.
- Serve `.wasm` as `application/wasm` and `.js` as JavaScript. The file names do not change between versions, so have browsers revalidate them.

If your site has a Content Security Policy (not tried by us): `index.html` has an inline script and style, and the viewer needs WebAssembly and workers from its own origin.

## 2. Give it devices: `host.js`

`index.html` imports `./host.js`, then starts the viewer. The module sets `window.ivAdbHost`.

- Set it **while the module loads**. The viewer looks once, at start. Do slow work, such as fetching a token, inside `open`.
- Without it, the viewer works with files and shows no device controls. A missing or broken `host.js` only logs a message in the console.
- `host.js` is any ES module. Plain JavaScript is enough.
- Do not edit the files in `dist/web`: the next install overwrites them.

The whole contract ([IvAdbHost.ts](../../../apps/web/server/src/IvAdbHost.ts)):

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

**One `IvAdbStream` is one TCP connection to the ADB server.** The bytes are the ADB server's own protocol. Pass them through unchanged.

## 3. Your own connection: `IvAdbHost` and `IvAdbStream`

A mock to fill in:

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

A thread of the viewer sleeps while it waits for your promise. For `open` and `read`, it waits until you settle it, so **one that ignores its signal and never settles hangs that part of the viewer**.

| Rule | Why |
|---|---|
| `open` rejects when its signal aborts | the viewer gives up after 15 s, by this signal only |
| `read` rejects when its signal aborts, and loses no bytes | reads are aborted all the time, as often as ten times a second. Any rejection of an aborted read means "nothing yet" |
| `read` never returns an empty array | the viewer would ask again at once, in a busy loop |
| Do not reuse an array that `read` has returned | the viewer may keep part of it for later calls |
| `write` settles within 10 s | after that the viewer fails it and closes the stream. It has no signal |
| `close` ends a waiting `read` (with `null`) and a waiting `write` (by rejecting) | it is how the viewer ends a stream. The viewer does not wait for either |
| Several streams are open at once | one watches the device list for as long as the page lives, and one carries the log |
| Receive from your server only as fast as `read` is called | otherwise memory grows without limit under a busy log |
| Error messages are for people | they are shown in the viewer |
| `open` may be called again and again | with no server, the viewer retries after 0.5 s, then twice as long, up to 8 s. Do not open a login popup from it |

On one stream, only one `read` or `write` is under way at a time. `bytes` given to `write` is a copy you may keep. Pieces may be any size, and their boundaries mean nothing.

### Your server: a relay

```
on a new connection from the page:
    check who is asking (cookie or token), and the Origin header
    tcp = connect to 127.0.0.1:5037        # failure: refuse, and say why
    copy page -> tcp and tcp -> page, each only as fast as the other side takes it
    when either side ends or fails: close both
```

- The ADB server must already run on that machine (`adb start-server`). The web viewer cannot start it.
- **This endpoint controls every device attached to that machine**: shell, installing apps, files. Never expose it without authentication.
- The viewer asks for three services only: `host:track-devices`, `host:transport:<serial>` and `exec:logcat -v threadtime -T 1`. Your relay may refuse everything else. Each request is 4 hex digits of length, then the name.

## 4. A PacketMux backend: `SessionManagerConfig`

[apps/web/server](../../../apps/web/server/) is a complete host: `AdbHost` implements `IvAdbHost` over one shared PacketMux session, with WebRTC and a WebSocket fallback. You only say where your backend is: change what is inside the `if` at the bottom of [host.ts](../../../apps/web/server/src/host.ts) to this:

```ts
const config: SessionManagerConfig = {
  // Called for every dial, so a refreshed token is picked up.
  wsUrlFor: () => `wss://${location.host}/my/transport/ws?token=${myToken()}`,
  // Only for mode 'webrtc'.
  rtcOfferUrlFor: () => `/my/transport/rtc/offer?token=${myToken()}`,
  mode: 'webrtc', // or 'websocket'
};

window.ivAdbHost ??= createAdbHost(window, () => new SessionManager(config));
```

```sh
cd apps/web/server
npm install
npm run build:host      # writes dist/web/host.js, one file
npm test                # with IV_BACKEND_URL set, also tries a backend with our paths and no token
```

Your backend needs:

| Part | Detail |
|---|---|
| PacketMux server | version 0.3.0, the one `package.json` names |
| Stream kind `tcp-forward` | params `{port: int, host: string = "127.0.0.1"}`; connects there and copies both ways. Allow only the loopback and port 5037 |
| WebSocket endpoint | one PacketMux frame per binary message |
| WebRTC offer endpoint (optional) | `POST {session_id, sdp}`, answers `{sdp}`. 409: no free slot. 403: refused. 404, 405 or 501: not offered. Any failure falls back to the WebSocket |
| WebRTC data channel | label `transport`, negotiated, id 0, ordered. No STUN or TURN |

Our `host.ts` expects both endpoints on the page's origin, so there is no CORS and no mixed content. For local work, [vite.config.js](../../../apps/web/server/vite.config.js) forwards `/api` to `http://127.0.0.1:7878`. The security notes of section 3 apply here too.

## 5. PacketMux over your own connection: `Transport`

Implement PacketMux's `Transport`, usually by extending `PushTransport`:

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

Then make the private `dial(sessionId)` method of [SessionManager](../../../apps/web/server/src/tunnel/SessionManager.ts) return it:

```ts
private async dial(sessionId: string): Promise<Transport> {
  // open your connection, telling the server sessionId; reject if it fails
  return new MyTransport(await openMyPipe(sessionId));
}
```

Keep `SessionManager`: it reconnects, and starts a new session if the server has forgotten the old one. `AdbHost` stays as it is.

## 6. Check it

In the browser console on the viewer's page:

```js
const patience = () => ({signal: AbortSignal.timeout(10000)});
const stream = await ivAdbHost.open(patience());
await stream.write(new TextEncoder().encode('000chost:version'));
console.log(new TextDecoder().decode(await stream.read(patience())));  // starts with OKAY
stream.close();
```

Then follow the [checklist](CHECKLIST.md).

| You see | Likely cause |
|---|---|
| "This viewer needs HTTPS (or localhost)." | the page is served over plain HTTP |
| "This viewer cannot start threads here." | not cross-origin isolated: the headers are missing, or the page around a frame is not isolated |
| No device controls | `ivAdbHost` was not set before the start. Look for "No devices" in the console |
| "adb not reachable" | `open` rejects, or the connection ends. The status line says why |
| The device list never arrives | `open` or `read` ignores its signal |
| "the host did not take the data in time" | `write` took more than 10 s, or never settled |

## 7. What the viewer stores

Each stream is also written to the origin's private file system (OPFS), as `temp-live-run/logcat-<ns>.log`. Files older than 3 days are deleted when the viewer next starts with devices. Other scripts of the same origin can read them, and logs can hold personal data: choose the origin with that in mind. Streaming needs a browser with `createSyncAccessHandle`.
