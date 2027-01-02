# Shared mirror: intent

This file says what the user and the integrator get when a server gives the mirror to the app.

Now each mirror starts its own scrcpy server on the device. With many users on one remote device, many scrcpy servers run there, and they can halt the device.

After this feature, a backend can run scrcpy one time for each display, and share its video with all viewers. The app shows that video and sends the input of the user to the backend. It starts nothing on the device.

The words mirror, packet, key frame, picture, video size and display have the meanings that the [scrcpy viewer](../scrcpy/INTENT.md) gives. The words ADB source and helper have the meanings that [remote ADB](../remote-adb/INTENT.md) gives.

| Term | Meaning |
|---|---|
| built-in mirror | The mirror of the app itself: the app starts scrcpy on the device, over ADB |
| shared mirror | A mirror that a backend runs. Many viewers show the same video |
| mirror source | Where the app gets the mirror: **Built-in scrcpy**, or a shared mirror of a site or a plugin |
| backend | The server of the integrator. It runs scrcpy and reaches the devices |
| link | The connection between one viewer and the backend |
| media track | The part of a WebRTC connection that carries live video |
| data channel | The part of a WebRTC connection that carries messages |

## 1. Why WebRTC

In many office networks, HTTP and WebSocket traffic goes through the head office before it reaches a server. The head office can be thousands of kilometers away, and a round trip then takes 200 ms or more. No change to HTTP or WebSocket code makes that distance shorter.

WebRTC can connect the viewer and the backend directly. So each part of the link uses it: the video, the input and ADB.

- **WebRTC is the transport for a shared mirror.**
- **WebSocket is possible, but we strongly discourage it.** Each touch can take the long way, and the user sees the result 200 ms later or more.

WebRTC is direct only if the network lets UDP pass between the viewer and the backend. The integrator must make sure of this.

## 2. What the user gets

### 2.1 The choice

- The **Settings** page has an option **Mirror source**, in the part **Connection**.
- Its choices are **Built-in scrcpy**, and each shared mirror that the site (web) or a plugin (desktop) offers, by its title.
- **Built-in scrcpy** is the default. A site can make its shared mirror the default, so that a new user does not start one more scrcpy on the device. The choice of the user always wins.
- The option shows only if there is a shared mirror to choose.
- It does not depend on the option **ADB source**. The user can pick each one alone. A plugin that gives both can ask that its ADB source is picked together with its mirror. The user can change the ADB source after that.
- A saved choice that nothing offers now stays in the list, marked as missing.
- Only the user changes it. The choice applies to all mirrors of the window, and the app keeps it between runs.
- A change stops the mirrors that run. The user starts them again.

### 2.2 The mirror

- The user picks the device in the device bar, as now. The list of devices still comes from ADB. The mirror source gets only the serial of the device, so its backend must have that device.
- The list of displays, the picture, the touches, the keys, the three-finger swipe and the cards of plugins work as with the built-in mirror.
- A new viewer sees the picture immediately, also when the screen of the device does not change.
- Each user can control the device. If a site wants to limit this, its backend does it.

### 2.3 When it fails

- The mirror shows the reason.
- A mirror that does not start in 15 s fails.
- The app never changes to the built-in mirror by itself. That could start the many scrcpy servers that this feature prevents.

### 2.4 The state of the link

This part is optional. If the integrator reports it, the bar of the mirror shows the transport and the round trip in dimmed text, such as `WebRTC · 12 ms`. So the user can see why a mirror is slow.

## 3. What the integrator gets

- **On the web:** one object, `window.ivMirrorHost`, in `host.js`. It gives the displays, the video and the input channel.
- **On desktop:** one call, `plugin.registerMirrorSource`, which names the source and starts its helper. A plugin can offer a mirror and no ADB.
- **One WebRTC connection for each viewer,** also if the integrator gives both ADB and the mirror. Each kind of data has its own place in it:

| Data | Place |
|---|---|
| Video | A media track |
| ADB, in PacketMux, if the integrator gives ADB | A data channel |
| Input, displays, video size | A second, small data channel |

The app does not know the address, the sign-in or the network. All of them belong to the integrator, and so does the limit on the speed of ADB while a mirror runs.

## 4. Targets

| Target | Feature |
|---|---|
| Integrated app, web | Yes |
| Integrated app, desktop | Yes, with the local ADB source or a remote one |
| Logcat app, VSCode, command line | No. They have no mirror |

These numbers are proposals:

| Item | Target |
|---|---|
| scrcpy servers on the device, for each display that is in use | 1, for any number of viewers |
| Delay from the backend to the picture, above the delay of the network | less than 50 ms, for 95% of the pictures |
| Delay of a touch to the backend, above the delay of the network | less than 50 ms, for 95% of the touches |
| Video | 60 pictures each second, at 8 Mbit/s |

## 5. Out of scope

- The backend itself. The design gives the rules that it must follow.
- Which user can control the device, and when.
- What a site does when WebRTC does not connect. The app shows what the site reports.
- Sound.
- A recording of the video. On the web, the page gets pictures and not packets. The backend has the packets.
