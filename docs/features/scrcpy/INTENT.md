# Scrcpy viewer: intent

This file says what the scrcpy viewer does for the user.

The scrcpy viewer shows the screen of an Android device, live, and sends the user's touches and keys to it. It uses the server of the open-source tool [scrcpy](https://github.com/Genymobile/scrcpy). The app copies the server to the device and starts it there. The server sends the screen as H.264 video.

These words have one meaning in the scrcpy documents:

| Term | Meaning |
|---|---|
| server | The scrcpy server: a Java program that runs on the device. It records the screen and receives the control messages. |
| mirror | One run of the server for one device, from **Start** to **Stop**. |
| packet | One unit of H.264 video that the server sends, with its header. |
| config packet | A packet that holds the settings of the video (the SPS and PPS of H.264). A decoder needs it before it can decode pictures. |
| key frame | A packet that a decoder can decode with no earlier picture. |
| picture | One decoded image of the screen. The documents do not say "frame" for it, because a frame is a message on the wire. |
| video size | The width and height of the pictures, in pixels. It changes when the device rotates. |
| display | One screen of the device. A device can have more than one, such as a car head unit. |
| control message | A message from the app to the server: a touch, a scroll, a key, a text or a button. |

## 1. What the user gets

This section lists what the user can do.

- The user picks a device and presses **Start**. The screen of the device appears within 2 seconds.
- The picture fits the area that the app gives it and keeps its shape. Bars fill the rest.
- The picture follows the device when it rotates, also while a mirror runs.
- The user picks a display. The list shows the screens of the device, not virtual displays, as `Display 0 (1920x1200)`: the id that the server takes, and the size. A chip at the right of each row has the name of the device. The built-in screen is first and its chip stands out; the other chips are dimmed. A change of display while a mirror runs stops the mirror and starts a new one.
- **Control** of the device:
  - A click is a tap. A drag is a swipe. A press that the user holds is a long press. The mouse wheel scrolls.
  - The device gets each touch as a finger, not as a mouse. So lists fling, and text is not selected by a drag.
  - A touch starts only on the picture. A drag that goes past the edge of the picture continues at the edge, so a swipe from an edge works.
  - The device never keeps a finger down. A touch ends when the user releases the button, and also when the mirror stops, the display changes, the window loses the focus, or the device rotates.
  - **Back**, **Home** and **Recent apps** are in the Navigation card of the plugin panel, not in the toolbar. See the [plugin platform intent](../plugin-platform/INTENT.md).
  - A **three-finger swipe** button in the middle of the toolbar makes the next drag on the picture a swipe of three fingers. The fingers are on a line at right angles to the drag, as the fingers of a hand: a row for a swipe up or down, a column for a swipe to the side, a slant for a slant. The first few pixels of the drag give the direction. The line keeps that direction until the release, and all three fingers stay on the picture. A release with no drag is a tap of three fingers in a row. The button shows on, and the mouse is a hand over the picture, until the swipe ends. The button is for one swipe only. A second press before the drag, Stop, a change of display or a rotation cancels it.
  - When keyboard input is on and the screen has the focus, keys and typed text go to the device. Keyboard input is on by default. A button turns it off, so that the user can use shortcuts of the app.
- **Stop** ends the mirror. The server ends on the device. The picture goes, so that an old picture never looks live. The area shows **No mirror**. A mirror that ends with an error shows **The mirror stopped.** and the reason, with **Try again** while the device is there.
- The app shows a device that is not ready in grey, with the reason: offline, or not allowed on this computer.
- The mirror stops and says why when one of these happens:
  - the device goes away.
  - the server fails to start. The app shows the error that the server wrote.
  - the connection breaks.
  - the decoder cannot read the video.
- If the app cannot reach the ADB server, the app shows "adb not reachable" and the reason. It also offers **Retry**.

## 2. In the integrated app

This section says how the scrcpy viewer relates to the other features.

- The scrcpy viewer has no app of its own. It is in the [integrated view](../integrated-view/INTENT.md) only, on desktop and web. That view shows the scrcpy viewer, the terminal and a small logcat view in one window. It is composed in C++. The scrcpy viewer gives it a view, `ScrcpyWidgetView`, which draws the state in the space it is given.
- The scrcpy viewer does not need the logcat viewer, and the logcat viewer does not need it.
- The two features share only what is not a feature: the device list, the ADB client, the ports, the window and the UI kit.

## 3. Where it works

This section lists each target and the way it reaches devices.

| Target | Devices | Video |
|---|---|---|
| Desktop, macOS and Windows | The ADB server of the machine. The app starts the server if necessary. | The app decodes the video with OpenH264. |
| Web | The website's host, through `window.ivAdbHost`, as for the logcat viewer. A page with no host shows no device controls. | The browser decodes the video (WebCodecs). |

The scrcpy viewer is not in VSCode.

## 4. Targets

This section lists the numbers that the scrcpy viewer must meet. Use a release build to measure them.

| What | Target |
|---|---|
| From **Start** to the first picture | Less than 2 s on a device that is ready |
| Pictures shown while the screen moves | Each picture that the device sends, up to 60 each second |
| From a tap to the change on screen | No slower than the `scrcpy` program on the same machine |
| Processor use while the screen does not move | Near zero: the app draws only when a picture arrives |
| Memory of the desktop app | The window (about 130 MB), plus less than 30 MB while a mirror runs |
| Size of the desktop app | It grows by less than 2 MB: the server (about 733 KB) and OpenH264 (about 1.2 MB) |

## 5. Not in this feature

This section lists what the scrcpy viewer does not do. Each item can come later.

- Audio.
- Recording the screen to a file.
- Copying the clipboard between the computer and the device.
- The extended controls of the reference web app, such as the rotary knob and the steering wheel buttons. The [plugin platform](../plugin-platform/INTENT.md) adds them.
- Gestures with more than one finger from the mouse, other than the three-finger swipe, such as a pinch to zoom.
- More than one device at a time.
- Other codecs: H.265 and AV1. Most devices have no hardware encoder for AV1.
- Turning the device's screen off while it is mirrored.

## 6. Open questions

This section lists the questions that are still open.

1. Does the web keep up with 60 pictures each second through the host's tunnel? A mirror sends up to about 20 Mbit/s. A log stream sends much less.
2. Which version of the server do we keep up with? The design pins one version (section 1.2 of [DESIGN.md](DESIGN.md)).
