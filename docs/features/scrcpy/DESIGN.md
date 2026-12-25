# Scrcpy viewer: design

This document describes how the design meets [INTENT.md](INTENT.md). The words server, mirror, packet, config packet, key frame, picture, video size, display and control message have the meanings that INTENT.md gives.

## 1. Summary

This section gives the main idea of the design.

A **mirror service** is the app's side of a mirror, as the capture service is for logcat. It posts the calls of the app to the **mirror hub**, a state machine on the device loop of the program. The hub holds all mirrors of the process. It copies the server to the device, starts it, and connects to it. It reads the packets with no thread of its own, and gives them to a **video sink** in tasks of the CPU pool. The sink is a port: on desktop it decodes with OpenH264, and on the web it gives the packets to the browser. The app holds the state of the mirror, as data. The view draws the picture through a **screen**, which each target gives.

All connections go through the ADB server, as the logcat streams do. On the web, each connection is one more stream of the host's tunnel. The server's own socket is on the device, so the system of the computer does not matter.

| As is | To be |
|---|---|
| The tool shows logs only. | A second app shows the screen of a device and controls it. |
| `DeviceService` opens only the log of a device. | The mirror hub copies a file to a device, runs a command and connects to a socket of the device, with the channels of the loop's reactor. |
| `iv_adb` knows the services `track-devices`, `transport` and `logcat`. | It also knows `sync`, `shell` and `localabstract`, it encodes a file copy, and it reads the features of a device. |
| The window draws text and shapes only. | `ui-window` also gives a YUV texture, for pictures. |
| The reference web app uses the TypeScript library `@yume-chan/adb-scrcpy`. | The protocol is in C++, in `scrcpy/core`, for desktop and web. |

### 1.1 Philosophy

This subsection lists the principles that the design follows.

- Scrcpy and logcat do not know each other.
- The app holds the state of a mirror. The mirror hub holds the connections.
- `scrcpy/core` holds the protocol: bytes in, data out. No I/O, no threads, no clock.
- Every connection goes through the ADB server. The app never opens a port on the computer.
- The shell carries the server's text only. The video and the control messages use the server's socket.
- One mirror is one server process, one video channel and one control channel.
- A call from the app never waits.
- Drop pictures, never packets.
- The decoder runs in a task of the CPU pool, never in a step of the hub.
- The view draws only when a picture arrives or the user acts.
- The view knows a rectangle. The screen knows the pixels.
- On the web, pictures stay in the browser. Only packets leave WebAssembly.
- The video size comes from the server's session packets, the same way on each target.
- The app gives control messages in the pixels of the video size that it knows.
- A touch is a finger, never a mouse.
- Each touch that goes down comes up once.
- A drag that starts on the picture stays on the picture.
- No thread of a mirror waits for the device. The device loop waits for all mirrors, and a mirror takes no worker of the engine's pool.
- A missing capability is a null port, never a port that fails.

### 1.2 Decisions

This subsection lists the main choices and the reason for each one.

| Question | Answer | Reason |
|---|---|---|
| Which codec? | H.264 only | Each Android device has a hardware H.264 encoder. The test device (SM-X133) has AV1 in software only. H.264 needs no decoder library on the web. |
| Which decoder on desktop? | OpenH264 2.6.0, the binary that Cisco builds, loaded at run time | It needs no build step: the build downloads one file and checks its hash. It is about 1.2 MB, with a BSD license. Cisco pays the H.264 license for the binaries that it distributes. FFmpeg needs its own build system, and a Windows build needs MSYS2. |
| Is the decoder fast enough? | Yes. It takes 3 to 5 ms for one picture of 800×1336 on an Apple M-series machine | Measured with the prototype in `bench/proto/scrcpy`. One thread can decode more than 60 pictures each second. |
| Which H.264 profile? | The encoder's own | OpenH264 decoded the Baseline profile and the encoder's default profile with no errors. |
| Which decoder on the web? | The browser's `VideoDecoder` (WebCodecs) | It is in the browser, and usually uses the hardware. The reference web app uses it. |
| How does a picture reach the page on the web? | The browser draws it on a `<canvas>` over the ImGui canvas | A copy into WebAssembly costs about 1.6 MB for each picture, and a second copy into WebGL. The canvas costs no copy. |
| How do mouse events reach the app on the web? | The canvas over ImGui has `pointer-events: none`. ImGui gets each event | One input path for each target. |
| How does the app connect to the server's socket? | Through the ADB server: `host:transport:<serial>`, then `localabstract:scrcpy_<scid>` | No `adb forward`, so no port on the computer. The web host needs no change. On Windows the ADB server passes the name to the device, which runs Linux. |
| Which side listens? | The server (`tunnel_forward=true`) | The ADB server cannot connect from the device to the web page (`adb reverse`). |
| Which version of the server? | 4.1, pinned. The app passes `4.1` to the server, and the server refuses another version | Server 3.1 does not follow a rotation on Android 16: its capture keeps the old size, and the picture shows bars inside the video. Server 4.1 makes a new capture at the new size, and says the size in a session packet. Measured on the SM-X133 (Android 16). The message formats change between versions. |
| Where is the server file? | Beside the program on desktop, and preloaded in the web build, as the fonts are | It is 733 KB. The same code reads it on each target. |
| Where does the video size come from? | From the session packets of the server. One comes first, and one more each time that the server makes a new capture, such as after a rotation | The server says the size directly. The web decodes in the browser, so C++ never sees a picture there. A session packet comes before the config packet and the pictures of the new size. |
| How does the web decoder get its settings? | `SpsReader` also gives the codec string, such as `avc1.42c01f` | `VideoDecoder.configure` needs it. |
| What happens to a config packet? | `ConfigJoiner` puts it in front of the next packet | WebCodecs needs the SPS and PPS in the key chunk. OpenH264 takes the joined packet too. scrcpy's own client does the same. |
| What if the sink falls behind? | The desktop sink keeps only the newest picture. The web decoder takes each packet | A decoder needs each packet to decode the next. A picture that nobody saw is not needed. |
| How does a display change work? | Stop, then start with the new display | The server takes the display at start only. The reference web app does the same. |
| How does the app list the displays? | It runs `dumpsys display` and reads the block `Display <n>:` of each display, with its `mDisplayId` and its size | One command and one text. The `mPrimaryDisplayDevice` line is not a safe link to another command, because some devices do not write the id in it. The device needs no server for it. |
| How does the menu name a display? | `Display <id> (<width>x<height>)`, such as `Display 0 (1920x1200)`. With no size known, `Display <id>` | The id is what the server takes. The size tells the screens apart. |
| What order has the list, and what is the chip? | First the display whose device is `Built-in Screen`, then the displays with another device name, then the displays with no `mPrimaryDisplayDevice` line. Each part is in id order. Each row has a chip with the device name at the right. The built-in chip has the accent color. The other chips are dimmed. A display with no device has no chip | The user looks for the built-in screen first. The name is the text of `mPrimaryDisplayDevice=` up to the `(` or the end of the line. |
| Which id does the app give the server? | The `mDisplayId` of the display | The server's `display_id` is the logical id of Android, which is the `mDisplayId`. |
| What about a virtual display, such as the capture of another mirror? | It is not in the list. Its `mPrimaryDisplayDevice` has `(virtual:` | The user looks for the screens of the device. |
| Is a new device list needed? | No. The app watches `DeviceService`, as logcat does | One device list on the machine. |
| Which pointer does a touch use? | A finger: pointer id −2 (`GENERIC_FINGER`), pressure 1 while down and 0 at the end, no buttons | The server gives pointer id −1 (`POINTER_ID_MOUSE`) to Android as a mouse. Some apps treat a mouse drag differently: they select text, and a list does not fling. The reference web app also sends a finger. |
| What if a drag leaves the picture? | The touch continues, at the nearest edge of the picture. It ends where the mouse is released | A swipe that ends past the edge, such as a swipe from the top to open the notifications, must not stop early. |
| Where can a touch start? | On the picture only. A press on a bar does nothing | A bar is not a part of the device's screen. |
| What ends a touch other than a release? | Stop, a change of display, the window losing the focus, and a new video size. The app sends the end itself | Otherwise the device keeps a finger down until the next touch. |
| How does a touch end when the video size changes? | The app sends the end at once, with the new video size and the last point scaled to it | The server ignores a touch with the old video size, the end too. |
| Pinch and gestures with more than one finger? | Only the three-finger swipe of the toolbar button. No pinch | Official scrcpy makes a pinch with Ctrl and a drag: a second finger, mirrored around the center. It can come later as one more `Touch` message for each event. |
| How does the three-finger swipe place its fingers? | On a line at right angles to the drag, 100 pixels of the video apart, the middle finger at the mouse. The line takes its direction when the drag is 1 in 100 of the long side of the video long, and keeps it until the release. The whole line moves inside the picture at the press. After that, each finger is clamped to the picture | A hand that swipes has its fingers across the motion. The reference web app put them in a row always, so a swipe to the side had its fingers one behind the other. The video and the touches are both in the display's current rotation, so a rotation of the device needs nothing more. |
| When do the fingers of a swipe go down? | When the drag tells its direction: three DOWN at the press, then three MOVE at the mouse. A release before that is a tap: three DOWN and three UP, in a row | The direction is not known at the press. |
| Which pointer ids has a swipe? | 100, 101 and 102 | The mouse has −2 and a plugin 0 to 9. The server makes the second and third DOWN `ACTION_POINTER_DOWN`, and the first two UP `ACTION_POINTER_UP`. |
| How long is the swipe asked for? | For the next press only, as in the reference web app. The button again, Stop, a change of display, a new video size and the end of the mirror cancel it. Leaving the picture does not | The reference web app cancelled it when the mouse left the picture. The mouse then went back to the button, and the press turned it on again. |
| Which threads has a mirror? | None of its own. The device loop of the program runs the steps of all mirrors. A decoder runs in a task of the loop's CPU pool: 2 threads on desktop | A mirror waits for the device nearly all the time. A waiting thread in the engine's pool takes a worker from the logcat engine. The loop waits for all mirrors at once. A control message does not wait behind a decoder, because the decoder is in the pool. |
| How many threads does the web app need? | None for the mirror. The loop and the decoder run on the main thread. The file worker reads the files of plugins | A thread of WebAssembly is a Web Worker, which the page makes at start (`PTHREAD_POOL_SIZE`). A thread past that number waits until the browser makes a worker. A page that holds more than one feature, such as the integrated page, needs the sum. |

## 2. High-level design

This section shows the parts and the data between them.

### 2.1 Blocks

Solid arrows are calls. Dotted arrows are events.

```mermaid
flowchart TB
    subgraph Apps["apps/integrated-desktop and apps/integrated-web"]
        Main["Main: builds and wires"]
        Screen["DesktopScreen or WebScreen<br/>implements scrcpy::Screen"]
    end

    subgraph UI["scrcpy/ui"]
        View["ScrcpyWidgetView<br/>toolbar, screen area"]
    end

    subgraph App["scrcpy/app"]
        Update["MirrorUpdate<br/>state, messages, commands"]
        Effects["MirrorEffects"]
        Source["MirrorSource"]
    end

    subgraph Svc["scrcpy/mirror"]
        Service["MirrorService<br/>implements Mirror"]
        Hub["MirrorHub, MirrorHubUpdate<br/>on the device loop"]
    end

    Core["scrcpy/core<br/>protocol, SPS, control messages"]

    subgraph Plat["Platform"]
        Devices["AdbDeviceService"]
        Sink["OpenH264Sink or BrowserVideo<br/>implements VideoSink"]
        Adb["iv_adb"]
    end

    Main --> View & Update & Service & Screen
    View -->|draw rect| Screen
    View -->|messages| Update
    Update -->|commands| Effects
    Effects --> Service
    Service -.->|events| Source
    Source -.-> Update
    Service -->|calls| Hub
    Hub -.->|news| Service
    Hub --> Core & Sink & Adb
    Update --> Core
    Devices --> Adb
    Sink -.->|newest picture, desktop only| Screen
```

| Part | Owns | Responsible for | Never |
|---|---|---|---|
| `ScrcpyWidgetView` | which pop-up is open | drawing the toolbar and the screen area, turning input into messages | holds the video size apart from the state |
| `MirrorUpdate` | devices, displays, phase, video size, keyboard on or off | the state machine of a mirror, control messages from input | waits, opens a connection |
| `MirrorService` | the events, streams and copies of one mirror | posting the calls to the hub, taking its news | waits, decides what the user sees |
| `MirrorHubUpdate` | the runs of all mirrors, the queue of server starts, the decoders on lease | push, start, connect, read, send, stop | I/O of its own, waits |
| `scrcpy/core` | nothing | encoding and decoding the protocol | I/O, threads |
| `VideoSink` | the decoder | decoding or passing on the packets | knows scrcpy |
| `Screen` | the texture or the canvas | putting the newest picture in a rectangle | knows the state of the app |

### 2.2 Start

The user presses **Start**. The steps after `startMirror` run on the device loop, in `MirrorHubUpdate`.

```mermaid
sequenceDiagram
    actor U as User
    participant A as MirrorUpdate
    participant M as MirrorService
    participant H as MirrorHubUpdate
    participant D as Device
    participant K as VideoSink

    U->>A: StartPressed
    A->>M: start(serial, display, ticket)
    M->>H: post(Start)
    H-->>A: Phase PUSHING
    H->>D: push(server bytes, /data/local/tmp/iv-scrcpy-server.jar)
    H-->>A: Phase STARTING
    H->>D: shell: CLASSPATH=... app_process / ... Server 4.1 scid=... display_id=...
    loop every 100 ms, for at most 10 s
        H->>D: connect(scrcpy_<scid>)
    end
    H->>D: connect(scrcpy_<scid>) for control
    D-->>H: dummy byte, device name, codec, session packet (video size)
    H-->>A: Started(device name, video size)
    loop each packet
        alt a session packet: a new capture, such as after a rotation
            D-->>H: session packet (width, height)
            opt the video size changed
                H-->>A: VideoSized(width, height)
            end
        else a media packet
            D-->>H: packet
            H->>H: ConfigJoiner, SpsReader (codec string)
            H->>K: push(packet), in a task of the CPU pool
        end
    end
```

- The server accepts the video channel first and the control channel second, on the same socket name. Only the first channel has the dummy byte and the device name.
- After a rotation, the server sends a session packet with the new size, then a config packet, then the pictures. The size of the state changes before the first picture of the new size arrives.
- The hub gives its news to the service. The service puts them in the events that the app takes with `drain`.
- The hub starts one server at a time, because the server file has one place on the device. A second start waits in a queue until the first one has its video channel.
- While the server starts, a connection fails. The hub tries again every 100 ms (`MirrorTimes::retryPause`), for at most 10 s (`connectLimit`). Both are timers.
- `Started` comes when the control channel is open too. Until then the video channel is paused.
- If the server ends before the channels connect, the hub stops the mirror at once, with the error lines that the server wrote.

### 2.3 A picture, on desktop and on the web

This subsection shows what happens to one packet after the hub cuts it.

```mermaid
sequenceDiagram
    participant H as MirrorHubUpdate (device loop)
    participant T as DecodeTask (CPU pool)
    participant K as OpenH264Sink
    participant S as PictureSlot
    participant W as Window (UI thread)
    participant V as ScrcpyWidgetView
    participant X as DesktopScreen

    H->>T: lease the decoder, with the packets that wait
    T->>K: push(packet)
    K->>K: decode, 3 to 5 ms
    K->>S: put(picture), drops a picture nobody took
    K->>W: wake
    T-->>H: HubDecoded, the decoder comes back
    W->>V: draw
    V->>X: draw(rect)
    X->>S: take()
    X->>X: SDL_UpdateYUVTexture, ImGui::Image
```

```mermaid
sequenceDiagram
    participant M as MirrorHubUpdate (main thread)
    participant B as BrowserVideo.js (main thread)
    participant C as canvas over ImGui
    participant V as ScrcpyWidgetView
    participant X as WebScreen

    M->>B: push(packet), a copy out of WebAssembly
    B->>B: VideoDecoder.decode
    B->>C: draw the VideoFrame, then close it
    V->>X: draw(rect)
    X->>B: place(rect in CSS pixels)
```

- The hub leases the decoder of a mirror to one `DecodeTask` at a time, so the decoder gets the packets in order. The packets that come while the decoder is out wait in the run. The next task takes them when the decoder comes back.
- When more than 30 packets wait, the hub drops them up to the last key frame. With no key frame, it drops them all and asks the server for a new video with the reset-video control message (type 17, server 4.1).
- On the web, the CPU role of the loop is an `InlineExecutor`. The task runs on the main thread, and `BrowserVideo` gives the packet to the browser at once. So no packet waits there.

On the web, the canvas draws pictures by itself. The ImGui frame only moves the canvas when the rectangle changes.

### 2.4 Touch and keys

This subsection shows how input reaches the device.

```mermaid
sequenceDiagram
    actor U as User
    participant V as ScrcpyWidgetView
    participant A as MirrorUpdate
    participant E as MirrorEffects
    participant M as MirrorService
    participant H as MirrorHubUpdate

    U->>V: press the mouse on the picture
    V->>V: Letterbox::toVideo(mouse, rect, video size)
    V->>A: Pointer(DOWN, x, y)
    A->>A: pressed = (x, y), Touch DOWN with the video size of the state
    A->>E: SendControl(message)
    E->>M: send(message)
    M->>H: post(Control)
    H->>H: ControlCodec::encode, then write
    loop while the button is down, once each frame that the mouse moved
        U->>V: move, also off the picture
        V->>V: Letterbox::clampToVideo(mouse, rect, video size)
        V->>A: Pointer(MOVE, x, y)
        A->>E: SendControl(Touch MOVE)
    end
    U->>V: release, or the window loses the focus
    V->>A: Pointer(UP, clamped x, y)
    A->>A: pressed = none
    A->>E: SendControl(Touch UP)
```

- `send` posts the message to the hub and returns. The hub encodes it and gives it to the reactor. The reactor writes it when the socket can take it.
- A press starts a touch only on the picture. After that, each point is clamped to the picture, so a drag past the edge goes on at the edge.
- The state holds the point of a touch that is down (`pressed`). The app sends UP itself when the touch ends in another way:

  | Event | What the app does |
  |---|---|
  | Stop, or a change of display | Sends UP at `pressed`, then stops the mirror |
  | The mirror ends by itself | Clears `pressed`. The server is gone, so nothing is sent |
  | A new video size | Sends UP at `pressed` scaled to the new size, with the new size |
  | A second DOWN while one is down | Ignores it |

- A swipe of three fingers is held apart from `pressed`, in `swipe`. After `SwipeToggled`, `swipeArmed` is set. The next DOWN clears it and makes `swipe` with the point of the press, and sends nothing. Each MOVE keeps the point. When the drag is long enough (`FingerLine::knowsDirection`), the app takes the step across the drag (`FingerLine::across`) and the move that keeps the line inside the picture (`FingerLine::fit`). Then it sends three DOWN at the press and three MOVE at the mouse, and three MOVE for each later MOVE. An UP sends three UP and clears `swipe`. Each rule of the table above ends a swipe in the same way, with three UP if its fingers are down. Each of them also clears `swipeArmed`.

- The server ignores a touch with an old video size. The app keeps the video size of the state, so only a touch that crosses a rotation can meet this, and the rule above ends it.
- A long press is a DOWN, no MOVE, then an UP. It needs nothing more.
- A key goes the same way, as `InjectKeycode`. Text that ImGui gives as characters goes as `InjectText`.

### 2.5 Display change, Stop, and the end of a mirror

This subsection shows how a mirror ends.

```mermaid
sequenceDiagram
    actor U as User
    participant A as MirrorUpdate
    participant M as MirrorService
    participant H as MirrorHubUpdate
    participant D as Device

    alt the user presses Stop
        U->>A: StopPressed
        A->>M: stop()
        M->>H: post(Stop)
    else the user picks another display
        U->>A: DisplayChosen(id)
        A->>M: stop()
        M->>H: post(Stop)
        A->>M: start(serial, id, new ticket)
    else the device goes away or the server ends
        D-->>H: the video channel ends
    end
    H->>H: close the channels and the shell, cancel the timers
    D->>D: the server's sockets close, so it ends
    H-->>A: Stopped(ticket, error if the user did not ask)
```

- An event with an old ticket changes nothing. So the events of a stopped mirror do not change the new one.
- A stop waits for the control messages that the hub wrote, for `MirrorTimes::controlWrite` (1 s) at most. If the decoder is out at the stop, it is reset when it comes back.
- The last picture stays on the screen after the mirror ends, in grey.

### 2.6 The display list

This subsection shows how the app lists the displays of a device.

```mermaid
sequenceDiagram
    participant A as MirrorUpdate
    participant M as MirrorService
    participant H as MirrorHubUpdate
    participant D as Device

    A->>M: listDisplays(serial, ticket)
    M->>H: post(ListDisplays)
    H->>D: shell:dumpsys display
    D-->>H: the text of the command
    H->>H: DisplayList::parse(text)
    H-->>A: Displays(ticket, list)
```

What the command prints, on the SM-X133 (the lines that the app reads):

```
  Display 0:
    mDisplayId=0
    mPrimaryDisplayDevice=Built-in Screen
    mBaseDisplayInfo=DisplayInfo{"Built-in Screen", displayId 0, ..., real 1920 x 1200, ...}
    mOverrideDisplayInfo=DisplayInfo{"Built-in Screen", displayId 0, ..., real 1920 x 1080, ...}
```

- The command has a limit of 10 s (`MirrorTimes::listLimit`), which is a timer. A new request cancels the old one.
- `DisplayList::parse` starts a block at each line `Display <n>:`. In the block, the first line `mDisplayId=<id>` gives the id.
- The size is the `real <w> x <h>` of the line `mOverrideDisplayInfo=`, or if there is none, of `mBaseDisplayInfo=`. The size is 0 x 0 when neither line has it.
- Only the first line of each kind in a block counts, because the text after the last block has lines of other kinds of blocks.
- It drops a block with no `mDisplayId`, and a block whose `mPrimaryDisplayDevice=` line has `(virtual:`.
- The device name is the text of the first `mPrimaryDisplayDevice=` line of the block, from the `=` up to the `(` or the end of the line. An empty text counts as no device.
- The list has the built-in screen first, then the displays with another device name, then the displays with no device. Each part is sorted by id. The app picks the first display when the device is chosen.

### 2.7 The web viewer

This subsection gives the parts that only the web viewer has. The app, the view, the mirror service, the mirror hub and the protocol are the same as on desktop.

**The page.** The mirror is in the page of the integrated web app. `apps/integrated-web` builds `iv_integrated_web.js`, `.wasm.xz` and `.data.xz`. Its page is `integrated.html`. The `web` install component puts all of them in `dist/web`, beside the logcat viewer. The pages share `host.js` and the files of `apps/web-common`: `CoiServiceWorker.js`, `CanvasScaleFix.js` and `XzDecoder.js`. So the host site needs no change: `npm run serve` serves `https://localhost:8443/integrated.html`.

| Question | Answer | Why |
|---|---|---|
| Where is the page? | `dist/web/integrated.html`, beside `logcat.html`. The [integrated view](../integrated-view/DESIGN.md) describes it | One origin and one `host.js` for both pages. The service worker covers the folder. |
| How does the app reach devices? | `BrowserReactor` under the loop, and `AdbDeviceService` with no launcher. The loop of `ProgramLoop` runs on the main thread, and `MirrorHub` is on its router | The same as the logcat web viewer. |
| Where is the server file? | Preloaded at `/assets/scrcpy-server-v4.1`, as the fonts are. `cmake/ScrcpyServer.cmake` downloads it for the web build too | The same code reads the file on each target. |
| What if the page has no `window.ivAdbHost`? | The device list stays empty. A `NoDevices` service in `apps/integrated-web` reports the error "This page has no devices: it has no window.ivAdbHost.", and the menu bar shows it as it shows an adb that cannot be reached | The same rule as the logcat viewer, with no change to the mirror's view. |
| What if the browser has no `VideoDecoder`? | The sink is null. Start ends with the error "the video decoder is missing", as desktop does with no OpenH264 | One path for a missing decoder. |
| What covers what? | The video canvas is over the ImGui canvas. It gets a hole for each ImGui window over the picture: a pop-up, a tooltip, the extension panel of the [plugins](../plugins/DESIGN.md). `WebScreen` hides the canvas only after the mirror ends | Those windows are drawn by ImGui, under the video. A CSS `clip-path` cuts them out of the canvas at no cost, and the video still shows around them. The end banner is not a window: desktop keeps the last picture in grey, and the web shows the empty area with the banner. |
| How many threads? | The file worker, and room to spare in `PTHREAD_POOL_SIZE` | The loop and the decoder run on the main thread. No thread of the mirror waits. |

**BrowserVideo.** It is in `iv_platform`, for the web only, with `BrowserVideo.js` as its JavaScript library. The hub calls it on the main thread, in a `DecodeTask` that runs inline.

```cpp
namespace iv::platform {

// Decodes with the browser's VideoDecoder and draws on a canvas over the page.
// Only the main thread can reach the decoder. The device loop runs there, so
// push and reset call the browser at once. On another thread, they give their
// work to the main thread and do not wait for it. Web only.
class BrowserVideo final : public ports::VideoSink {
 public:
  // Whether the browser has VideoDecoder.
  static bool isOffered();

  // Gives the packet to the browser's decoder, without a wait. Returns the
  // error of an earlier packet, if the browser could not decode it.
  std::expected<void, base::Error> push(ports::VideoPacket i_packet) override;
  void reset() override;  // without a wait

  // Puts the canvas at a rectangle in ImGui units. i_display is
  // the size of ImGui's display, which the page's canvas fills. i_holes are the
  // windows over the canvas, as VideoHole{x, y, width, height}.
  void place(float i_x, float i_y, float i_width, float i_height,
             float i_displayWidth, float i_displayHeight,
             std::span<const VideoHole> i_holes = {});
  void hide();  // main thread

  // Called by BrowserVideo.js, on the main thread, when the decoder fails.
  void fail(const std::string& i_message);

 private:
  emscripten::ProxyingQueue m_queue;
  std::mutex m_mutex;
  std::optional<base::Error> m_error;  // set by the main thread
};

}  // namespace iv::platform
```

What `BrowserVideo.js` does:

- **First use:** it makes `<canvas id="iv-video-<n>">`, where `n` is the number of the `BrowserVideo`, with `position: fixed`, `pointer-events: none`, hidden, and puts it after the ImGui canvas. Mouse and keys still go to ImGui.
- **A packet:**
  - Before the first key packet, and after `reset`, it drops a packet that is not a key packet.
  - On a key packet, it makes the decoder if there is none, or configures it again if the packet's codec string is not the configured one. It configures with `{codec, optimizeForLatency: true}` and no `description`, so the decoder reads Annex B, with the SPS and PPS in the packet.
  - It gives an `EncodedVideoChunk` with `type` key or delta, `timestamp` the PTS in microseconds, and the bytes.
- **A picture (`output`):** it sets the canvas's width and height to the picture's `displayWidth` and `displayHeight` when they change, draws the picture with `drawImage`, and closes it.
- **An error:** the decoder's `error` callback, or a failed `configure`, calls the exported `ivBrowserVideoFailed(owner, message)`, where `owner` is the `BrowserVideo` that pushed the last packet. `BrowserVideo` keeps it, and the next `push` returns it. So the mirror ends with the message.
- **reset:** it closes the decoder. The next key packet makes a new one. The error of the old video goes too, on the main thread, after the decoder: so an old error cannot end the new mirror. The destructor of `BrowserVideo` runs the work that it holds, and lets the decoder go. On a thread other than the main thread, it waits for the main thread.
- **place:** it scales the rectangle from ImGui units to the ImGui canvas's `getBoundingClientRect()`, sets `left`, `top`, `width` and `height` in CSS pixels, and shows the canvas. The canvas keeps the video's pixels; the browser scales them.

The copy out of WebAssembly is the only copy. `push` never waits: on the main thread it calls the browser, and on another thread it gives the work to the main thread. The decoder needs each packet, so none is dropped after the first key packet.

**WebScreen.** It is in `apps/integrated-web`.

| Call | Does |
|---|---|
| `draw(rect, dimmed)` | Keeps the rectangle for `afterFrame`. Hides the canvas if `dimmed` |
| `hide()` | Calls `BrowserVideo::hide` once |
| `afterFrame()` | Called by the web wiring after the view, when every window of the frame has its place. It takes the rectangles of the visible ImGui windows that are not the viewer's own window and that overlap the picture: pop-ups, tooltips, the extension panel. Then it calls `place` with the picture's rectangle, ImGui's display size and those holes, only when one of them changed |

`BrowserVideo::place` takes the holes as a list of rectangles, in ImGui units. `BrowserVideo.js` scales them as it scales the picture, and sets the canvas's `clip-path` to a `path(...)` of the pieces of the canvas that are left when the holes are cut out of it, each hole relative to the canvas. The pieces do not overlap, so holes that overlap each other (a tooltip over the extension panel) are right: a path of the canvas and its holes with `evenodd` would show the video again where two holes overlap. With no hole that touches the canvas, it removes the `clip-path`. If the holes cover all of it, the `clip-path` is `inset(100%)`. A hole that does not touch the picture changes nothing.

**Keys.** The keys and text go through SDL and ImGui, as on desktop: the fix in `MirrorParts` that turns text input on applies to the web too. The browser keeps some keys for itself, such as Cmd+W and Cmd+R. Those do not reach the device.

## 3. Low-level design

This section gives the modules, their interfaces and their rules.

### 3.1 Modules

| Module | Holds | Depends on |
|---|---|---|
| `iv_adb` | Adds `ServiceName::sync`, `shell`, `localAbstract`, `SyncPush`, which encodes a file copy and decodes its answer, and `FeatureList`, which reads the features of a device | `iv_base` |
| `iv_ports` | Adds `VideoSink`, `VideoPacket` | `iv_base` |
| `iv_device` | Gives `AdbDeviceService`, the list of devices, as for logcat | `iv_adb`, `iv_io`, `iv_ports` |
| `iv_platform` | Adds `OpenH264Sink` and `PictureSlot` (desktop), `BrowserVideo` (web), and the `ProgramLoop` with its CPU pool | `iv_adb`, `iv_io`, `iv_ports` |
| `iv_ui_window` | Adds `YuvTexture` | SDL3, Dear ImGui |
| `iv_scrcpy_core` | `ServerArgs`, `StreamIntro`, `PacketReader`, `ConfigJoiner`, `SpsReader`, `ServerLog`, `ControlMessage`, `ControlCodec`, `DisplayList`, `Letterbox`, `FingerLine` | `iv_base` |
| `iv_scrcpy_api` | `Mirror`, `MirrorRequest`, `MirrorEvent`. Header only | `iv_scrcpy_core` |
| `iv_scrcpy_mirror` | `MirrorHub`, `MirrorHubUpdate`, `MirrorService`, `MirrorTimes` | `iv_scrcpy_api`, `iv_scrcpy_core`, `iv_adb`, `iv_io`, `iv_ports` |
| `iv_scrcpy_app` | `MirrorUpdate`, `MirrorEffects`, `MirrorSource` | `iv_scrcpy_api`, `iv_scrcpy_core`, `iv_mvu`, `iv_ports` |
| `iv_scrcpy_ui` | `ScrcpyWidgetView`, `Screen`, `KeyMap` | `iv_scrcpy_app`, `iv_ui_kit`, Dear ImGui |
| `apps/integrated-common` | `PanelOverlay`, the plugins' window over the picture | `iv_scrcpy_app`, `iv_scrcpy_ui`, `iv_plugin_host`, `iv_plugin_ui`, `iv_kvstorage`, `iv_mvu` |
| `apps/integrated-desktop` | `Main`, `DesktopMirror`, `DesktopScreen`, the server file | all of the above, `iv_ui_window`, `iv_platform`, `iv_device` |
| `apps/integrated-web` | `Main`, `WebMirror`, `WebScreen`, `BrowserOverlayPainter`, `FetchAssetSource`, `integrated.html` | the same, with `BrowserReactor` and `BrowserVideo` |

```mermaid
flowchart TB
    APPS["apps/integrated-*"]
    SUI["iv_scrcpy_ui"]
    SAPP["iv_scrcpy_app"]
    SMIR["iv_scrcpy_mirror"]
    SAPI["iv_scrcpy_api"]
    SCORE["iv_scrcpy_core"]
    KIT["iv_ui_kit"]
    WIN["iv_ui_window"]
    MVU["iv_mvu"]
    PORTS["iv_ports"]
    DEV["iv_device"]
    PLAT["iv_platform"]
    ADB["iv_adb"]
    IO["iv_io"]

    APPS --> SUI & SMIR & WIN & DEV & PLAT
    SUI --> SAPP & KIT
    SAPP --> SAPI & SCORE & MVU & PORTS
    SMIR --> SAPI & SCORE & PORTS & ADB & IO
    SAPI --> SCORE
    DEV --> ADB & IO & PORTS
    PLAT --> ADB & IO & PORTS
```

No `iv_scrcpy_*` module depends on an `iv_logcat_*` module, and no `iv_logcat_*` module depends on an `iv_scrcpy_*` module. As for logcat, the build checks with a test that must fail to compile: the app does not include `iv_scrcpy_mirror`.

### 3.2 Ports

This subsection gives the port that the mirror adds. The mirror reaches the device with the channels of the loop's reactor, so it needs no port of its own for the device.

```mermaid
classDiagram
    direction TB
    class VideoSink {
        <<interface ports>>
        push(VideoPacket)
        reset()
    }
    class VideoPacket {
        <<struct>>
        bytes
        pts
        isKeyFrame
        codec
        width
        height
        device
    }
    VideoSink <|.. OpenH264Sink
    VideoSink <|.. BrowserVideo
    VideoSink ..> VideoPacket
    OpenH264Sink --> PictureSlot
```

```cpp
namespace iv::ports {

// One packet of video, with the settings that its decoder needs.
struct VideoPacket {
  std::vector<std::byte> bytes;  // Annex B, with a config packet in front if one came
  uint64_t pts = 0U;             // microseconds
  bool isKeyFrame = false;
  std::string codec;             // such as "avc1.42c01f"
  uint32_t width = 0U;           // the video size of this packet
  uint32_t height = 0U;
};

// Takes the packets of one video, in order, one task at a time.
class VideoSink {
 public:
  virtual ~VideoSink() = default;

  // Must return soon. It may decode, but it must not wait for the UI. It fails
  // if the video cannot be read, and then the mirror ends.
  virtual std::expected<void, base::Error> push(VideoPacket i_packet) = 0;

  // The video ended. The next packet starts a new video, with a config packet.
  virtual void reset() = 0;
};

}  // namespace iv::ports
```

- The hub leases a sink to one `DecodeTask` at a time. So the sink gets its packets in order, from one thread at a time. That thread is not always the same.
- The sink must be made before the loop starts, and must end after the loop stops.
- Each connection of the hub is a channel of the loop's reactor to the ADB server, with its own `adb::StreamUpdate`. The hub sends `host:transport:<serial>`, then the service.
- The copy of the server sends `sync:`, then `SEND`, the `DATA` pieces of at most 64 KiB, and `DONE`. It waits for `OKAY` or `FAIL`.
- The server runs with `shell:<command>`.
- The sockets use `localabstract:<name>`. A refusal is an error, and the hub tries again with a timer.
- The streams of plugins use `shell_v2` when the device has it (`adb::FeatureList` reads the answer to `host-serial:<serial>:features`), and else `shell:`.
- `OpenH264Sink` loads the library from beside the program. If the library is not there, the target gives no sink, and a start of `MirrorService` fails with "the video decoder is missing".

### 3.3 Protocol, in `scrcpy/core`

This subsection gives the classes of the protocol. Each one is pure.

```mermaid
classDiagram
    direction LR
    class ServerArgs {
        <<static>>
        mirror(scid, logicalDisplayId, maxSize) string
        listDisplays() string
    }
    class StreamIntro {
        feed(bytes) size_t
        isDone() bool
        deviceName() string
        codecId() uint32
    }
    class PacketReader {
        feed(bytes) vector~Unit~
    }
    class Unit {
        <<variant>>
        Session(width, height)
        Packet(bytes, pts, isConfig, isKeyFrame)
    }
    class ConfigJoiner {
        join(Packet) optional~Packet~
    }
    class SpsReader {
        <<static>>
        read(configBytes) optional~SpsInfo~
    }
    class SpsInfo {
        <<struct>>
        width
        height
        codec
    }
    class ControlMessage {
        <<variant>>
        Touch
        Scroll
        Key
        Text
        BackOrScreenOn
    }
    class ControlCodec {
        <<static>>
        encode(ControlMessage) bytes
    }
    class DisplayList {
        <<static>>
        parse(dumpsysText) vector~Display~
        serverError(line) optional~string~
    }
    class Display {
        <<struct>>
        id
        width
        height
    }
    class Letterbox {
        <<static>>
        fit(area, videoSize) Rect
        toVideo(point, area, videoSize) optional~Point~
        clampToVideo(point, area, videoSize) Point
        scale(point, oldSize, newSize) Point
    }
    class FingerLine {
        <<static>>
        knowsDirection(from, to, videoSize) bool
        across(from, to) Step
        fit(at, step, videoSize) Step
        fingers(at, step, shift, videoSize) array~Point, 3~
    }
    SpsReader ..> SpsInfo
    PacketReader ..> Unit
    DisplayList ..> Display
    ControlCodec ..> ControlMessage
```

| Class | Does |
|---|---|
| `ServerArgs` | The command of the server: `CLASSPATH=/data/local/tmp/iv-scrcpy-server.jar app_process / com.genymobile.scrcpy.Server 4.1`, then `scid=<8 hex digits> log_level=info tunnel_forward=true audio=false control=true video_codec=h264 display_id=<id> max_size=<n> clipboard_autosync=false cleanup=true`. `display_id` is the logical id. `listDisplays` gives the shell command of section 2.6 (`dumpsys display`), which does not start the server |
| `StreamIntro` | The start of the video channel: 1 dummy byte, 64 bytes of device name, then the codec id (32 bits, big-endian). The session packet with the first size follows, and `PacketReader` reads it |
| `PacketReader` | Cuts the channel into units of the scrcpy 4.1 format. Each unit starts with 12 bytes, big-endian. If bit 63 of the first 64 bits is set, the unit is a **session packet**: bytes 4 to 7 are the width, bytes 8 to 11 the height, and no payload follows. Else it is a **media packet**: the first 64 bits are the PTS and the flags (bit 62 "config", bit 61 "key frame"), the next 32 bits the size of the payload that follows. A size of 0 is an error |
| `ConfigJoiner` | Keeps a config packet and puts it in front of the next packet |
| `SpsReader` | Reads the profile, the constraint flags and the level from an SPS, and gives the codec string, such as `avc1.42c01f`, for the web decoder. It also reads the size, which the tests compare with the session packet |
| `ControlCodec` | The bytes of each control message, in the layout of scrcpy 4.1. A scroll takes values from −16 to 16, divides them by 16 and clamps them to [−1, 1] before the fixed-point encoding, as the client of scrcpy 4.1 does. A `Touch` has the pointer id of its field `pointerId`, which is −2 for the mouse, 0 to 9 for a plugin's fingers and 100 to 102 for a three-finger swipe, no buttons, and pressure 1, or 0 for UP. The tests use the bytes of scrcpy's own tests (`app/tests/test_control_msg_serialize.c` at tag v4.1) |
| `DisplayList` | Reads the text of the display command (section 2.6) and gives the displays, each with its id and size. Also finds the line `[server] ERROR: ...` in the server's log |
| `Letterbox` | The rectangle where the picture fits in an area and keeps its shape. `toVideo` turns a point of the area into pixels of the video, or none if the point is on a bar. `clampToVideo` gives the nearest pixel of the video for any point. `scale` moves a point to a new video size |
| `FingerLine` | Where the three fingers of a swipe are. `knowsDirection` says whether a drag is 1 in 100 of the long side of the video long. `across` gives the step from one finger to the next, 100 pixels at right angles to the drag, with x not below 0, and a row for no drag. `fit` gives the move of the whole line that keeps each finger inside the video, or the middle of the video on an axis where the line is too long. `fingers` gives the three points, each clamped to the video |

### 3.4 The mirror service

This subsection gives the interface that the app uses, and where the work runs.

```mermaid
classDiagram
    direction TB
    class Mirror {
        <<interface api>>
        start(MirrorRequest)
        stop()
        send(ControlMessage)
        listDisplays(serial, ticket)
        drain() vector~MirrorEvent~
    }
    class MirrorRequest {
        <<struct>>
        serial
        displayId
        maxSize
        ticket
    }
    class MirrorEvent {
        <<variant>>
        Phase(ticket, PUSHING or STARTING)
        Started(ticket, deviceName, width, height)
        VideoSized(ticket, width, height)
        Stopped(ticket, error)
        Displays(ticket, list or error)
    }
    class MirrorService {
        -MirrorHub& hub
        -function wake
        -uint32 mirror
        -vector events
    }
    class MirrorHub {
        join(service, decoder) uint32
        leave(mirror)
        post(MirrorHubMsg)
    }
    class MirrorHubUpdate {
        <<feature>>
        apply(state, message) effects and news
    }
    Mirror <|.. MirrorService
    Mirror ..> MirrorRequest
    Mirror ..> MirrorEvent
    MirrorService --> MirrorHub : post
    MirrorHub --> MirrorHubUpdate : adds to the router
    MirrorHub ..> MirrorService : news
    MirrorHubUpdate ..> VideoSink : lease
```

| Where | Does |
|---|---|
| UI thread | `MirrorService` posts each call to the hub, and returns. `drain` takes the events. |
| Device loop | `MirrorHubUpdate` does all the steps. It copies the server, starts it and connects. It reads the video channel: `PacketReader`, then for a session packet `VideoSized`, and for a media packet `ConfigJoiner` and `SpsReader`. It writes the control messages. It reads the shell with `ServerLog`, which keeps the last 20 lines for the error of a failed start and finds `[server] ERROR:`. It lists the displays (section 2.6). |
| CPU pool | `DecodeTask` calls `VideoSink::push` for the packets that wait. Desktop: 2 threads. Web: the main thread, inline. |
| File worker | `PieceTask` reads one piece of 64 KB of the file that a plugin copies. |

- `start`, `stop`, `send` and `listDisplays` return at once. A `stop` closes the channels and the timers of the run. A `start` ends the run before it.
- `MirrorHub` adds `MirrorHubUpdate` to the router of the loop, once for the program. It gives the news of the hub to the services. It must be made before the services and before the loop starts.
- Each service has a number, which the hub gave it. The hub holds the runs, the displays, the shell commands, the streams and the copies of all mirrors, each under the number of its mirror.
- Each event goes in a queue of the service, and `wake` is called. The app takes the queue with `drain` in `MirrorSource::poll`.
- `MirrorSource` also takes a `wake` function, which it calls when the list of devices changes.
- The server removes its file from the device when it ends (`cleanup=true`). Each start copies it again.
- A service holds one mirror at a time. `start` stops the earlier one. The hub has one service for each mirror of the program.
- The hub starts one server at a time. The shell commands of a mirror run one after the other, and so do its copies. Its streams run side by side.
- A service has no thread of its own (section 1.2). Its destructor leaves the hub, and ends its streams and copies with `NO_DEVICE`.

The plugins use four more calls of the service, which the hub does on the loop:

| Call | Does |
|---|---|
| `shell`, `exec` | A command of the shell, one after the other for a mirror. |
| `openStream` | A `MirrorStream` for a command, a TCP port or a socket of the device. The hub asks the adb server for the features of the device first. With `shell_v2` it opens `shell,v2,raw:<command>`, so that the error output and the exit code come apart. Without, it opens `shell:<command>`. TCP is `tcp:<port>`, and a socket is `localabstract:<name>`. |
| `push` | A file copy, one at a time for a mirror. A task of the file worker reads each piece of 64 KB, and the next piece is read after the one before is written. A piece that the device does not take in `copyLimit` (30 s) fails the copy. |
| `endDeviceWork` | Ends the streams and the copies with `NO_DEVICE` at once. The hub closes their channels. |

`MirrorStream` is the mailbox between the loop and the app. No call of it waits. `append` never waits. When more than 1 MB of output waits, the stream tells the hub through its `fill` hook, and the hub pauses the channel. It reads again when the app has read the output below 1 MB. The `toSend` hook makes the service take the bytes (`takeToSend`) and post one write. The next bytes go when the hub reports that the write is done. A write that takes more than `streamWrite` (5 s) fails the stream. The open of a stream has a limit of its own, `reply` (10 s).

### 3.5 The screen

This subsection gives how a target draws the picture.

```cpp
namespace iv::scrcpy {

// Puts the newest picture in a rectangle of the window. Each target gives one.
// Called on the UI thread, during the ImGui frame.
class Screen {
 public:
  virtual ~Screen() = default;

  // i_rect is where the picture goes, in ImGui coordinates. It already keeps
  // the shape of the video. i_dimmed: the mirror has ended.
  virtual void draw(const Rect& i_rect, bool i_dimmed) = 0;

  // Nothing of the picture shows, such as before the first picture.
  virtual void hide() = 0;
};

}  // namespace iv::scrcpy
```

| Target | Class | Does |
|---|---|---|
| Desktop | `DesktopScreen` | Takes the newest picture from `PictureSlot`, puts it in a `YuvTexture` (`SDL_PIXELFORMAT_IYUV`), and draws it with `ImGui::Image`. The renderer turns YUV into RGB, not the processor. |
| Web | `WebScreen` | Calls `BrowserVideo::place` with the rectangle in CSS pixels, only when it changes. `hide` hides the canvas. |

`PictureSlot` holds two pictures and swaps them: the sink writes one, the screen reads the other. A picture of 800×1336 is about 1.6 MB.

## 4. Pseudocode

This section gives short sketches of the main interfaces.

### 4.1 State, messages and commands

```cpp
namespace iv::scrcpy {

struct MirrorIdle {};
struct MirrorPushing {};
struct MirrorStarting {};
struct MirrorRunning {
  std::string deviceName;
};
struct MirrorStopped {
  std::optional<base::Error> error;  // why, if the user did not ask for it
};
using MirrorPhase = std::variant<MirrorIdle, MirrorPushing, MirrorStarting,
                                 MirrorRunning, MirrorStopped>;

struct SwipeTouch {
  VideoPoint from;                 // the press
  VideoPoint at;                   // the mouse now
  std::optional<VideoStep> step;   // once the drag tells its direction
  VideoStep shift;                 // keeps the line inside the picture
};

struct MirrorState {
  std::vector<ports::Device> devices;
  std::optional<base::Error> devicesError;
  std::optional<std::string> chosen;  // the serial picked
  std::vector<Display> displays;      // of the device picked
  uint32_t displayId = 0U;
  MirrorPhase phase;
  uint32_t videoWidth = 0U;
  uint32_t videoHeight = 0U;
  bool keyboardOn = true;
  std::optional<VideoPoint> pressed;  // the last point of a touch that is down
  bool swipeArmed = false;            // the next press is a three-finger swipe
  std::optional<SwipeTouch> swipe;    // a three-finger swipe that is held
  uint64_t ticket = 0U;  // of the mirror asked for last
};

// From the view.
struct DeviceChosen { std::string serial; };
struct DisplayChosen { uint32_t id; };
struct StartPressed {};
struct StopPressed {};
struct RetryPressed {};
struct KeyboardToggled {};
struct SwipeToggled {};  // the button of the three-finger swipe
struct Pointer { TouchAction action; uint32_t x; uint32_t y; };  // video pixels
struct Wheel { uint32_t x; uint32_t y; float dx; float dy; };
struct Key { KeyAction action; uint32_t androidKeycode; uint32_t meta; };
struct TextTyped { std::string utf8; };
// From the sources.
struct DevicesChanged { ports::DeviceSnapshot snapshot; };
struct FromMirror { MirrorEvent event; };

using MirrorMsg = std::variant<DeviceChosen, DisplayChosen, StartPressed, StopPressed,
                               RetryPressed, KeyboardToggled, Pointer, Wheel, Key,
                               TextTyped, DevicesChanged, FromMirror>;

struct StartMirror { MirrorRequest request; };
struct StopMirror {};
struct SendControl { ControlMessage message; };
struct ListDisplays { std::string serial; uint64_t ticket; };
struct RetryDevices {};
using MirrorCmd = std::variant<StartMirror, StopMirror, SendControl, ListDisplays,
                               RetryDevices>;

}  // namespace iv::scrcpy
```

### 4.2 Update

```cpp
Step<MirrorState, MirrorCmd> MirrorUpdate::apply(MirrorState s, const MirrorMsg& m) {
  return std::visit(Overloaded{
      [&](const StartPressed&) {
        if (!s.chosen || isActive(s.phase)) return Step{s, {}};
        s.ticket += 1;
        s.phase = MirrorPushing{};
        return Step{s, {StartMirror{{*s.chosen, s.displayId, 0U, s.ticket}}}};
      },
      [&](const DisplayChosen& c) {
        s.displayId = c.id;
        if (!isActive(s.phase)) return Step{s, {}};
        auto out = endTouch(s);  // UP at s.pressed, if a touch is down
        s.ticket += 1;  // the events of the old mirror no longer count
        out.push_back(StopMirror{});
        out.push_back(StartMirror{{*s.chosen, c.id, 0U, s.ticket}});
        return Step{s, out};
      },
      [&](const Pointer& p) {
        if (!std::holds_alternative<MirrorRunning>(s.phase)) return Step{s, {}};
        if (p.action == DOWN && s.pressed) return Step{s, {}};   // one finger
        if (p.action != DOWN && !s.pressed) return Step{s, {}};  // already ended
        s.pressed = p.action == UP ? std::nullopt : std::optional{VideoPoint{p.x, p.y}};
        return Step{s, {SendControl{Touch{p.action, p.x, p.y,
                                          s.videoWidth, s.videoHeight}}}};
      },
      [&](const FromMirror& f) {
        if (ticketOf(f.event) != s.ticket) return Step{s, {}};  // an old mirror
        std::vector<MirrorCmd> out;
        if (const auto* sized = std::get_if<VideoSized>(&f.event); sized && s.pressed) {
          const auto at = Letterbox::scale(*s.pressed, videoSize(s), sized->size);
          out.push_back(SendControl{Touch{UP, at.x, at.y, sized->size.width, sized->size.height}});
          s.pressed.reset();
        }
        if (std::holds_alternative<Stopped>(f.event)) s.pressed.reset();  // the server is gone
        applyEvent(s, f.event);  // phase, device name, video size, displays
        return Step{s, out};
      },
      // ... the other messages
  }, m);
}
```

### 4.3 View

```cpp
void ScrcpyWidgetView::draw(const MirrorState& s, const Dispatch<MirrorMsg>& send) {
  drawToolbar(s, send);  // display, Start or Stop, swipe, keyboard, plugins

  const Rect area = ImGui::GetContentRegionAvail();
  if (s.videoWidth == 0U) {
    drawPlaceholder(s);  // "Pick a device", "Starting…", the error
    m_screen.hide();
    return;
  }
  const Rect picture = Letterbox::fit(area, {s.videoWidth, s.videoHeight});
  if (m_popupOpen) m_screen.hide();
  else m_screen.draw(picture, std::holds_alternative<MirrorStopped>(s.phase));

  ImGui::InvisibleButton("screen", area);  // takes the mouse and the focus
  const VideoSize size = videoSize(s);
  if (ImGui::IsItemActivated()) {
    // A press starts a touch on the picture only, not on a bar.
    if (const auto at = Letterbox::toVideo(mouse(), area, size)) {
      send.send(Pointer{DOWN, at->x, at->y});
    }
  } else if (ImGui::IsItemActive() && mouseMoved()) {
    const auto at = Letterbox::clampToVideo(mouse(), area, size);
    send.send(Pointer{MOVE, at.x, at.y});
  }
  // Also when the window loses the focus: ImGui then lets go of the item.
  if (ImGui::IsItemDeactivated()) {
    const auto at = Letterbox::clampToVideo(mouse(), area, size);
    send.send(Pointer{UP, at.x, at.y});
  }
  if (ImGui::IsItemHovered() && wheel()) {
    if (const auto at = Letterbox::toVideo(mouse(), area, size)) {
      send.send(Wheel{at->x, at->y, wheelX(), wheelY()});
    }
  }
  if (s.keyboardOn && ImGui::IsItemFocused()) {
    for (const auto key : KeyMap::pressedKeys()) send.send(key);
    for (const auto text : typedText()) send.send(TextTyped{text});
  }
}
```

### 4.4 Desktop wiring

The integrated desktop app makes the loop, the devices and the hub once. `DesktopMirror` holds the parts of one mirror, in the order that this code gives them. The app makes one `DesktopMirror` for each mirror.

```cpp
int main() {
  auto window = ui::Window::create({"Integrated Viewer"});
  platform::ProcessServerLauncher launcher{platform::AdbLocator::find(...)};
  auto loop = platform::ProgramLoop::make();
  device::AdbDeviceService devices{(*loop)->router(), launcher, device::AdbTimes{}};
  scrcpy::MirrorHub hub{(*loop)->router(), readServer()};

  // The decoder runs on the loop's CPU pool: a DesktopMirror is made before
  // the loop starts, and ends after it stops.
  DesktopMirror mirror{hub, devices, *window, besideProgram("libopenh264"), {}, panel};
  // Inside: PictureSlot, OpenH264Sink (none if missing), MirrorService,
  // MirrorEffects, MirrorSource, the runtime, DesktopScreen, PanelOverlay and
  // ScrcpyWidgetView.
  const auto running = (*loop)->start();  // last, so that it ends first

  while (window->frame([&] {
    mirror.runtime().step();
    mirror.view().draw(mirror.runtime().state(), mirror.runtime().dispatcher());
  })) {}
}
```

The web wiring is the same, with `BrowserReactor` under the loop, no launcher, a loop on the main thread, `BrowserVideo` as the sink (none if `BrowserVideo::isOffered()` is false), `WebScreen` as the screen (in `WebMirror`), and `emscripten_set_main_loop_arg` in place of the `while` loop, as `apps/logcat-web` does. Section 2.7 gives the details.

## 5. Tests

This section lists how each part is tested.

| Part | How |
|---|---|
| `scrcpy/core` | Unit tests with bytes: the intro and the packets cut at each place, an SPS of each profile, the control messages against the bytes of scrcpy's own tests, the text of the display command (a display with its size, a virtual display, the override size and the base size, an `mDisplayId` that differs from the header, the device name with and without `(`, the order of the list, lines after the last block), session packets and media packets cut at each place, the letterbox at each shape, a clamp from each side, a scale across a rotation |
| `SyncPush` | Unit tests: the frames of a file of 0 bytes, of 64 KiB, and of 64 KiB + 1, and the answers `OKAY` and `FAIL` |
| `MirrorHubUpdate` | Tests of the pure steps of the hub, with no threads and no reactor: start, a server error, a refused connect, a device that goes away, a stop during each phase, an old ticket, the queue of server starts, the lease of the decoder, a decoder that falls behind |
| `MirrorService` | Tests of the service on a router that the test runs by hand, with a fake reactor: the calls of the app reach the hub, and the news of the hub reach the events, the streams and the copies |
| `MirrorStream` | Tests of the mailbox: the output and its limit, the bytes to send, the hooks `fill` and `toSend`, the end of a stream |
| `MirrorUpdate` | Tests of messages and commands, with no threads. For touch: a press on a bar, a drag off each edge, a second DOWN, an UP with no DOWN, Stop and a display change during a drag, a new video size during a drag, a mirror that ends during a drag. For the three-finger swipe: the button with and without a mirror, a drag too short to tell its direction, a swipe down, a swipe to a side, a swipe at an edge, a tap, Stop before and during the drag, a new video size, the end of the mirror |
| `FingerLine` | Unit tests: the length that tells the direction, the step across a drag down, up, to each side and on a slant, a line that fits, a line at each edge, a line longer than the video, a line that follows the mouse past an edge |
| `ScrcpyWidgetView` | Drawn in a hidden window, in a child area, for each phase and given mouse and key events: the buttons of the toolbar, touch, the wheel, typed text, the plugin panel, the overlay, and the place of the picture |
| `OpenH264Sink` | A recorded H.264 stream from the test device, decoded to a known size |
| `BrowserVideo` | Under Node, with a fake `VideoDecoder` and a fake `document` on `globalThis`, as `FakeAdbHost.js` fakes the host: delta packets before the first key packet are dropped, a key packet configures the decoder with its codec, a new codec configures again, `reset` closes the decoder, a decoder error comes back from the next `push` |
| Web | By hand, in a browser, with a device on the host. The checks go in [development.md](../../development.md) |
| A real device | By hand. The checks go in [development.md](../../development.md) |
