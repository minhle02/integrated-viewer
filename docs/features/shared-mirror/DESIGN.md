# Shared mirror: design

This document describes how the design meets [INTENT.md](INTENT.md). Both sides are built: the app on the web and on desktop, the host of the example site, an example helper, and the backend of the v3 remote client. The words built-in mirror, shared mirror, mirror source, backend, link, media track and data channel have the meanings that INTENT.md gives.

## 1. Summary

The app reaches a mirror only through the interface [`Mirror`](../../../modules/scrcpy/api/include/iv/scrcpy/api/Mirror.h). Now `MirrorService` is its only implementation. This design adds a second one for the shared mirror, and a `MirrorSwitch` that picks between the two. The state of the app, the view and the plugins do not change.

| | Web | Desktop |
|---|---|---|
| Who gives the mirror | `window.ivMirrorHost`, in `host.js` | A helper of a plugin, from `plugin.registerMirrorSource` |
| Form of the video | A media track. The browser receives and decodes it | H.264 packets. The helper receives the track, and the app decodes |
| What shows it | A `<video>` element | `OpenH264Sink`, as now |
| Input and displays | Calls with plain objects | Messages of `mirror.fbs` |

### 1.1 Philosophy

- One scrcpy for each display, whatever the number of viewers.
- Each kind of data has its own place. Video does not go through a data channel.
- One link for each viewer.
- A mirror source works without an ADB source. A plugin can connect its two, but the user has the last word.
- The app sends the meaning of an input, never the bytes of scrcpy. So the backend can use its own version of scrcpy.
- The app knows no network. The integrator limits, signs in and connects again.
- The app never changes the mirror source by itself.

### 1.2 Decisions

| Question | Answer | Reason |
|---|---|---|
| Why is the video on a media track? | It does not wait behind ADB data | All data channels of a connection share one queue and one limit of speed. A second data channel for video does not help. Section 7 has the numbers |
| Why does ADB stay on the same connection? | ADB also needs the direct path | Over WebSocket, each round trip of ADB can go through the head office. The integrator limits the speed of ADB |
| Why does the input have its own data channel? | It does not wait in the queue of PacketMux | It still shares the limit of speed of the data channels. So the limit on ADB helps the input too |
| Why does the browser decode, and not our `VideoDecoder`? | A media track gives pictures, not packets | The browser also orders the packets, asks for lost ones and keeps the delay low |
| Why does the web use `host.js`, and not Lua? | Only the page can have an `RTCPeerConnection`, and `host.js` already has the one that carries ADB | A Worker cannot make one, and Lua cannot hold a media track |
| Does a mirror source need an ADB source? | No, but it can name one with `adbSource`. It needs only the serial of the device | A plugin can offer only a mirror, and the mirror also works with the local ADB source |
| How do ADB and the mirror share one link on desktop? | The plugin returns the same helper for both sources | How to connect is the choice of the plugin. The app needs no option for it |
| Why FlatBuffers on desktop, and plain objects on the web? | The app and a helper are two programs, and a pipe carries only bytes. The app and `host.js` are in one page, so a call can pass an object | On the web, FlatBuffers would pack each input only to unpack it in the same page, and each site would need the library. A media track cannot become bytes, so the calls would stay |
| Why do the messages of a mirror have a schema of their own, and are not in `tunnel.fbs`? | The tunnel belongs to `modules/platform`, which must not know touches, displays and video | The tunnel carries the messages as bytes. A later feature with a helper brings its own schema, and the tunnel does not change. The cost: a helper needs the code of two schemas, and each message has one more wrapping |
| How do the two forms stay the same? | The same names and fields in `mirror.fbs` and in the TypeScript interface. One set of sample inputs tests both | Two definitions can become different with time |
| Who gives the video size? | The backend, in a message | The rule of the built-in mirror: a touch needs the video size that scrcpy knows |

## 2. Interface on the web

`host.js` sets `window.ivMirrorHost` while the module loads, as it does for `window.ivAdbHost`. The viewer reads `title` and `isDefault` one time, at the start. The contract is in [IvMirrorHost.ts](../../../apps/web-common/server/src/IvMirrorHost.ts).

```ts
export interface IvMirrorHost {
  /** The choice on the Settings page. "Shared mirror" if there is none. */
  title?: string;
  /** True: used until the user picks another source. */
  isDefault?: boolean;
  /** The displays of a device. Rejects with the reason, for people. */
  displays(serial: string, options: {signal: AbortSignal}): Promise<IvDisplay[]>;
  /** Joins the mirror of a display. Returns at once. The news goes to events. */
  open(request: IvMirrorRequest, events: IvMirrorEvents): IvMirror;
}

export interface IvDisplay {
  id: number;       // the logical id of Android
  width: number;    // 0 if not known
  height: number;
  device?: string;  // such as "Built-in Screen"
}

export interface IvMirrorRequest {
  serial: string;
  displayId: number;
}

/** What the host tells the viewer. */
export interface IvMirrorEvents {
  /** The mirror runs. The first event, apart from stopped. */
  started(info: {deviceName: string; width: number; height: number}): void;
  /** The video has a new size, such as after a rotation. */
  sized(size: {width: number; height: number}): void;
  /** The video, as a media track. */
  track(track: MediaStreamTrack): void;
  /** The video, as packets. Strongly discouraged: see section 2.3. */
  packet(packet: {bytes: Uint8Array; isKeyFrame: boolean; pts: number}): void;
  /** Optional: the state of the link. */
  link(state: {transport: string; roundTripMs?: number}): void;
  /** The mirror is over. The last event. */
  stopped(reason: string): void;
}

export interface IvMirror {
  /** One input of the user. Never waits. */
  send(input: IvInput): void;
  /** Leaves the mirror. No event comes after it. */
  close(): void;
}

export type IvInput =
  | {type: 'touch'; action: 'down' | 'up' | 'move'; pointerId: number;
     x: number; y: number; videoWidth: number; videoHeight: number}
  | {type: 'scroll'; x: number; y: number; videoWidth: number;
     videoHeight: number; dx: number; dy: number; buttons: number}
  | {type: 'key'; action: 'down' | 'up'; keycode: number; repeat: number; meta: number}
  | {type: 'text'; text: string}
  | {type: 'backOrScreenOn'; action: 'down' | 'up'};
```

### 2.1 Rules

- No event comes before `open` returns.
- A host gives `track` or `packet` for one mirror, not both.
- The built-in screen does not have to be first in the displays. The viewer puts it there.
- `displays` must settle in 10 s, and `started` must come in 15 s. After that, the viewer gives up, and it aborts the signal or calls `close`.
- The app can have two mirrors at the same time, each with its own display. So the host needs two media tracks. To add a track later needs a new offer. It is simpler to offer two video transceivers when the link starts.
- After `stopped`, the viewer does not call `close`.
- `pointerId` is −2 for the mouse, 100 to 102 for a three-finger swipe, and 1000 or more for plugins.
- If the link is lost, the host calls `stopped` with the reason. The mirror does not continue on a new link. The user starts it again.

### 2.2 The host of the example site

[MirrorHost.ts](../../../apps/web-common/server/src/tunnel/MirrorHost.ts) is the host that `host.js` of this repository has. It uses the WebRTC connection that `SessionManager` makes for ADB.

- Before the offer, it adds two video transceivers and a data channel. The channel has the label `mirror` and id 1, and both sides make it, so it needs no handshake.
- The messages on the channel are JSON, one for each message. The guide for integrators has [the list](../../guides/how-to-integrate-web.md#62-our-messages).
- If the session uses the WebSocket, the host gives an error. It does not send video through the WebSocket.
- If more than 16 KiB of input waits in the channel, the host leaves out the moves of a finger. The next move replaces them. It never leaves out a press, a lift or a key.
- It does not set `isDefault`, so the built-in mirror stays the default of the example site.

### 2.3 WebSocket

A site that has no WebRTC can send the packets through a WebSocket and call `packet`. `BrowserVideo` then decodes them, as it does for the built-in mirror. It reads the codec from the SPS of a key frame. It never drops a packet, so it never asks for a key frame.

**We strongly discourage this.** See [why WebRTC](INTENT.md#1-why-webrtc). A late packet also holds all packets behind it, because a WebSocket keeps the order.

## 3. Interface on desktop

### 3.1 Lua

```lua
plugin.registerMirrorSource{
  id = "lab",              -- unique among the mirror sources of the plugin
  title = "Lab mirror",    -- the choice on the Settings page
  connect = function()     -- runs as a task, and can wait
    return helper.spawnProcess("bin/lab-mirror", {})
  end,
  adbSource = "lab",       -- optional: an ADB source of this plugin
}
```

- The rules of [`registerAdbSource`](../remote-adb/DESIGN.md#2-lua-api) apply: the load phase only, when the app calls `connect`, errors, and the app owns the helper.
- `plugin.registerMirrorSource` is `nil` on the web. There, `window.ivMirrorHost` gives the mirror.
- A plugin that also gives ADB can return the same helper from the `connect` of both sources. The helper then carries both on one WebRTC connection. The messages do not mix, because each one has the number of its channel.
- The app sends `Hello` one time to a helper, also if it serves both sources.
- The helper ends when no source uses it. So a change of the ADB source to **Local** does not stop a mirror on the same helper.
- After the helper ended, `connect` must return a new one. To return a helper that ended is an error of `connect`.
- `running()` is the one method of a helper that still works after the app has it. With it, `connect` can find out if it can return the same helper again:

```lua
local tunnel

local function connect()
  if not (tunnel and tunnel:running()) then
    tunnel = helper.spawnProcess("bin/lab-tunnel", {})
  end
  return tunnel
end

plugin.registerAdbSource{ id = "lab", title = "Lab", connect = connect }
plugin.registerMirrorSource{ id = "lab", title = "Lab", connect = connect }
```

- The app runs one `connect` of a plugin at a time. The second one starts when the first one ended, so it can find the helper of the first. This is also so at the start of the app.

**`adbSource`.** The mirror needs the serial of a device, and the list of devices comes from ADB. If the devices of the backend are not on this machine, the user also needs its ADB. With `adbSource`, one pick is enough:

- When the user picks the mirror source, the app also picks the ADB source of this id, and keeps it. This ends each open ADB connection.
- It occurs only at the pick. At the next start, the app uses what it kept. So the user can pick another ADB source after it.
- When the user goes back to **Built-in scrcpy**, the ADB source stays.
- It names an ADB source of the same plugin. If there is none with this id, the plugin does not load. So a plugin cannot pick a source of another plugin.

### 3.2 The protocol

The helper of a mirror source uses the same protocol as the helper of an ADB source. A helper that serves only mirrors gets no ADB messages. The rules of [remote ADB](../remote-adb/DESIGN.md#3-the-protocol) apply: the app gives the numbers of the channels, and a side passes over a member that it does not know.

Mirrors are a service of the helper, with the name `mirror`. The app opens a channel with `OpenService` of `tunnel.fbs`. Then each `Payload` on the channel, in both directions, has one message of [mirror.fbs](../../../modules/scrcpy/shared/schema/mirror.fbs), with the identifier `IVMR`. `Failed` and `Close` are those of the tunnel. `OpenService` has no reply.

```
Message of tunnel.fbs: channel 7, Payload
  data: Message of mirror.fbs: MirrorInput, Touch, x = 120, y = 300
```

The data can start at any address. In a language that needs aligned data, such as C++, copy it before you read it.

| From the app | Fields | Reply |
|---|---|---|
| `ListDisplays` | `serial` | `Displays`, or `Failed` |
| `OpenMirror` | `serial`, `display` | `MirrorStarted`, or `Failed` |
| `MirrorInput` | one member of the union `Input`, with the fields of `IvInput` | none |
| `RequestKeyFrame` | none | none |

| From the helper | Fields |
|---|---|
| `Displays` | The list, with the fields of `IvDisplay` |
| `MirrorStarted` | `device_name`, `width`, `height` |
| `MirrorSized` | `width`, `height` |
| `MirrorPacket` | `data`, `key_frame`, `pts` |
| `Link` | `transport`, `round_trip_ms`. The app passes over it for now |

- `data` is one access unit of H.264 in Annex B. A key frame has its SPS and PPS in front.
- `Failed` says why there are no displays or no mirror, or why the mirror is over. The channel is then closed.
- The helper sends packets without a request. The app always reads them.
- A message is at most 1 MiB, as now. If a packet is larger, the helper ends the mirror with `Failed`, and the ADB channels continue.
- The time limits of section 2.1 apply. So a helper that does not know these messages gives an error, not an endless wait.
- After `Displays`, the app sends `Close`. The helper has nothing more to do for the channel.
- `MirrorStarted` comes before the first `MirrorPacket`, and the first `MirrorPacket` is a key frame.

### 3.3 The example helper

[remote-backend](../remote-adb/examples/remote-backend) is the example of remote ADB. Now it also registers a mirror source, and its script [tunnel.py](../remote-adb/examples/remote-backend/tunnel.py) serves both over one connection.

- It does on desktop what `MirrorHost.ts` does on the web: the same two video transceivers, the same `mirror` data channel, the same JSON.
- It needs WebRTC. Over the WebSocket, it answers with `Failed` and the option to change.
- `aiortc` has no call that gives the H.264 of a track. The script puts a queue of its own in front of the decoder of `aiortc`. This uses internals of the library, so the script permits only the versions 1.18.
- If the app does not take 4 MiB of video, the script drops packets up to the next key frame, and asks for one.

## 4. High-level design

```mermaid
flowchart LR
  subgraph App["The app"]
    Update["MirrorUpdate"] --> Switch["MirrorSwitch"]
    Switch --> Built["MirrorService: built-in"]
    Switch --> Shared["shared mirror"]
  end
  Built -- "ADB" --> Device1["scrcpy of this viewer"]
  Shared -- "web" --> Host["host.js"]
  Shared -- "desktop" --> Helper["helper"]
  Host <-- "one WebRTC connection" --> Backend["backend"]
  Helper <-- "one WebRTC connection" --> Backend
  Backend --> Device2["one scrcpy for all viewers"]
```

### 4.1 Start, on the web

```mermaid
sequenceDiagram
  participant A as MirrorUpdate
  participant S as BrowserSharedMirror
  participant H as host.js
  participant B as Backend
  participant V as video element
  A->>S: start(serial, display, ticket)
  S->>H: open(request, events)
  H->>B: join, on the small data channel
  opt the first viewer of this display
    B->>B: start scrcpy
  end
  B-->>H: started, with the video size
  H-->>S: started
  S-->>A: Started
  B-->>H: video, on the media track
  H-->>S: track
  S->>V: srcObject = the track
  V->>V: decode and draw
```

### 4.2 A touch

```mermaid
sequenceDiagram
  actor U as User
  participant A as MirrorUpdate
  participant S as shared mirror
  participant H as host.js or helper
  participant B as Backend
  participant D as scrcpy
  U->>A: press
  A->>S: send(Touch)
  S->>H: input
  H->>B: the small data channel
  B->>B: give the finger an id of this viewer
  B->>D: control message of its scrcpy version
```

## 5. Low-level design

### 5.1 The app

| Part | Change |
|---|---|
| `MirrorSwitch`, in `modules/scrcpy/mirror` | A `Mirror` over the built-in and the shared one. `start` and `listDisplays` go to the selected one. `stop` and `send` go to the one that runs. `drain` joins the events of both |
| `BrowserSharedMirror`, in `modules/scrcpy/web` | A `Mirror` over `window.ivMirrorHost`, with a JavaScript library of its own |
| `MirrorSourceChoice`, in `apps/integrated-common` | What the user picked, the default of the site, and the option of the settings page |
| `MirrorUpdate` | One more phase, `MirrorJoining`, in place of the steps that start a server |
| `BrowserVideo`, web | Can show a media track. See section 5.2 |
| `SharedMirrorUpdate`, in `modules/scrcpy/shared`, desktop | A feature on the device loop, which handles the messages of section 3.2. Its `Mirror` is `SharedMirror`. `HelperMessages` writes and reads the messages |
| `DecodeQueue`, in `modules/scrcpy/mirror` | The queue of packets in front of the decoder, which both mirrors use on desktop. If more than 30 packets wait, it drops up to the last key frame, or asks for a new one |
| `TunnelReactor` | Serves a helper for ADB, for services by name, or for both. A channel to `ports::HelperService` is a channel of a service: the reactor puts each message in a `Payload` and takes it out. So this module does not know what a mirror is |
| `mirror.fbs`, in `modules/scrcpy/shared` | The messages of a mirror. The target `iv_mirror_schema` has their code |
| `modules/plugin/helper`, `modules/io` | The effect `ServeService`, which gives a helper to a service, as `ServeAdb` does for ADB |
| `modules/plugin/lua`, `modules/plugin/host` | `plugin.registerMirrorSource`. Keeps the sources, runs `connect`, and takes the helper that it returns. It closes a helper when no source uses it |
| Settings page | The option **Mirror source**. The web gets the part **Connection** if the page has `window.ivMirrorHost` |
| Settings storage | Section `connection`, key `mirror`: `built-in`, `site` on the web, or `plugin/id` on desktop. No key: the user picked none, so the default counts. A pick of the default is kept too, because a site can change its default |
| Bar of the mirror | Not built. The text of the link, if there is one. Until then, the viewer ignores `link` |

- On desktop, each of the two mirrors has its own `OpenH264Sink` on the same `PictureSlot`. So no decoder passes from one to the other.
- When the source changes, the window stops both mirrors and asks for the displays again. A mirror that runs stays with the source that it started on, so its stop goes there.
- If nothing offers the selected source, a start fails with "The mirror source is missing."
- If `connect` failed or the helper ended, a start fails at once. The error names the log of the plugin.
- On desktop, a start or a list of displays can come before `connect` returns. `SharedMirrorUpdate` then tries the channel again each 250 ms, inside the time limits of section 2.1.

### 5.2 The picture on the web

`BrowserVideo.js` has one `<canvas>` for each mirror, over the canvas of Dear ImGui. For a shared mirror it also has a `<video>`, and it shows one of the two. The `<video>` needs no `VideoDecoder` in the browser.

- The `<video>` is `muted`, `autoplay` and `playsinline`, and it has `pointer-events: none`. So the browser starts it without a click, and the mouse goes to Dear ImGui.
- `place`, `hide` and the holes of `clip-path` apply to the element that shows. `WebScreen` and the overlay of the plugins do not change.
- The media track stays in JavaScript. C++ does not see it.
- The shape of the picture comes from the video size of the messages. During a rotation, the message and the picture do not come at the same instant, so one or two pictures can show in the wrong shape.
- At the end of the mirror, `srcObject` is set to null. The viewer does not stop the track, because the host can use it again.

## 6. Rules for the backend

The [guide for integrators](../../guides/how-to-integrate-web.md#6-a-shared-mirror-ivmirrorhost) has these rules too.

| Rule | Reason |
|---|---|
| Run one scrcpy for each pair of serial and display. Stop it after the last viewer leaves | The purpose of the feature |
| Do not encode the H.264 again. Send the packets of scrcpy as they are | It costs time and quality |
| Give a new viewer the last key frame and all packets after it. If they are more than about 150 KB, ask scrcpy for a new video instead | A still screen sends no packets, so the new viewer would see nothing. A large burst loses packets, and `aiortc` can send only the last 128 again |
| If a viewer asks for a key frame while the screen is still, ask scrcpy for a new video | A still screen sends no key frame each second either |
| Ask scrcpy for a key frame each second | A viewer that lost a packet recovers in 1 s, also if the WebRTC library ignores requests for a key frame |
| Start with 8 Mbit/s | At 20 Mbit/s, a key frame had up to 264 packets. The receiver of `aiortc` that we used kept 128, and could not show a larger one |
| Give each finger of each viewer its own pointer id | All viewers send the same ids. Two users would move one finger |
| When a viewer leaves, lift its fingers and its keys | Else the device keeps them down |
| Ignore a touch that has an old video size, except an `up` | The point is not correct after a rotation, but the finger must go up |
| Check who the viewer is | The input channel controls the device |
| Let many viewers use one UDP port | Each port can need its own rule in the firewall |

### 6.1 The backend of the v3 remote client

Its package `webserver/shared_mirror` follows the rules above, with these limits:

- It uses scrcpy 3.1, which is the version that the backend already has. On new versions of Android, this version does not notice a rotation, so the video keeps its old shape. We saw it on Android 17. Version 4.1, which the app uses, sends the new size after about 0.25 s.
- Its screen recording still runs a scrcpy of its own.
- With a fixed UDP port, it permits one viewer. The others get the WebSocket, and so no shared mirror.
- It does not limit ADB yet.

### 6.2 The limit on ADB

The video and ADB share the physical connection. A large file copy can slow the touches and the video. So the integrator limits ADB while a mirror runs:

- **From the backend to the viewer:** the backend reads the socket of the ADB server more slowly. The flow control of PacketMux then holds only that stream.
- **From the viewer to the backend:** `host.js` or the helper takes the bytes more slowly.
- The limit must be below the real speed of the connection. Else it has no effect.

The app has no code for this.

## 7. Measurements

These numbers come from a prototype. Each row is a single run, so they show the direction and not exact values.

**The browser of the user, with the backend on the same machine.** Delay from the backend to the picture:

| Video | Median | 95% below |
|---|---|---|
| Test video, 8 Mbit/s | 21.6 ms | 38.2 ms |
| Test video, 20 Mbit/s | 30.1 ms | 31.0 ms |
| A real tablet | 20.3 ms | 28.8 ms |

**A simulated link of 30 Mbit/s down and 20 Mbit/s up, with a round trip of 30 ms.** One WebRTC connection, video at 8 Mbit/s on a media track, ADB on a data channel. The receiver is a Python program, not a browser:

| ADB | Touch, 95% below | Pictures each second | Longest freeze |
|---|---|---|---|
| None | 19 ms | 60 | 40 ms |
| Upload, no limit | 79 ms | 58 | 1192 ms |
| Upload, limit of 12 Mbit/s | 30 ms | 60 | 94 ms |
| Download, no limit | 16 ms | 60 | 81 ms |
| Download, limit of 15 Mbit/s | 17 ms | 60 | 1027 ms |

The download reached only about 12 Mbit/s, so its limit had no effect.

On the same link, video at 20 Mbit/s over a data channel fell to between 14 and 19 pictures each second during a download.

## 8. Open points

- **Freezes of about 1 s.** They came in some runs on the simulated link, also without ADB traffic. We suspect the Python receiver, which waits for a lost packet. The cause is not confirmed. If it is the receiver, it affects the helper on desktop and not the browser.
- **The end of the app.** When the app quits, it kills its helpers at once, so the helper cannot close the connection. The backend sees after about 30 s that the viewer is gone. Until then, scrcpy runs without a viewer.
- **Fast rotations.** With scrcpy 4.1 on a tablet, we turned the screen again and again after 1.6 s. In some turns scrcpy sent the new size, and no picture for 4 s or more. The log of the backend shows that scrcpy sent nothing, so the link is not the cause.
- **A browser on a slow link, or one that loses packets,** is not measured.
- **The library of the desktop helper.** `aiortc` 1.18 keeps 512 packets, which is about 600 KB, and cannot show a larger key frame. Another library can be better.
- **After a fall back to the WebSocket,** the session stays there. So a shared mirror does not start until the user loads the page again.
- **One UDP port.** The backend of the v3 remote client permits one viewer with a fixed port.

## 9. Tests

| Test | What it shows |
|---|---|
| `MirrorSwitch` with two fake mirrors | The choice, a change while a mirror runs, the order of the events, input to the correct mirror |
| `DecodeQueue` | The order, the limit of 30 packets, the request for a key frame |
| `SharedMirrorUpdate` with a fake reactor | Start, displays, size, input, limits of time, the end of the helper |
| `TunnelReactor` | A helper for mirrors only, for both, and one for each. Mirror messages between ADB messages, a member that is not known |
| The shared sample inputs: one file with each kind of input, which the desktop test and the web test read | `MirrorInput` and `IvInput` have the same fields and values |
| Lua and host | Registration, `connect`, a missing source, reload. One helper for both sources: a change of the ADB source keeps the mirror, and two connects at once start one helper. `adbSource`: a pick sets the ADB source, a saved source does not, and a wrong id stops the load |
| `BrowserSharedMirror` with a fake host | Each event and each input, `close`, an `open` that throws |
| `MirrorHost` with a fake connection | The tracks, the messages, a lost connection, a session without WebRTC |
| The backend: `MirrorPeer` with `aiortc` as the viewer, and a fake scrcpy | One scrcpy for two viewers, two displays, the next mirror on the same track, a viewer that goes away. It reads the same sample inputs |
| By hand, web | A real device with three viewers: one scrcpy on the device, a still screen, a rotation, two displays, pop-ups over the picture, the overlay of a plugin |
| By hand, desktop | The same, with a helper, on macOS and Windows |
