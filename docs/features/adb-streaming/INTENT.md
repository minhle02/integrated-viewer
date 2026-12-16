# ADB streaming: intent

This file says what the ADB streaming feature does for the user.

A **stream** is the live log of one device, which the app gets over ADB. A **capture** is the file that the app writes for one stream.

## 1. What the user gets

This section lists what the user can do with a stream.

- The user picks a device. The user starts and stops the stream.
- The app shows a device that is not ready in grey. The app also shows the reason: offline, or not allowed on this computer.
- The view follows the newest line. It stops following when the user scrolls up, clicks a line, or presses pause.
- **Pause freezes the view only.** The capture continues. The line count grows.
- Filters, search, bookmarks and copy work on a stream in the same way as on a file. A new filter reads the stream again from its start.
- **Stop** ends the stream. The lines stay on screen. The user can still scroll, filter, search and save them.
- A new stream starts fresh. It starts at the newest line that the device holds, and it writes a new file.
- The stream stops and says why when one of these happens:
  - the device goes away.
  - the server stops.
  - the connection breaks.
  - the disk is full.

  The lines that arrived stay.
- If the app cannot reach the ADB server, the app shows "adb not reachable" and the reason. It also offers **Retry**.

## 2. Captures

This section says where the app saves each capture, and when it deletes one.

- The app writes each stream to its own file: `temp-live-run/logcat-<ns>.log`. `<ns>` is the time when the stream starts, in nanoseconds since 1970.
  - On desktop, the file is in the folder of the program.
  - On the web, the file is in the private file system of the browser (OPFS).
- Nothing is lost. The capture has every line, as the device sent it.
- Captures stay after the stream ends. They also stay after the app closes. The user can open, save and delete them in the [Explorer](../explorer/INTENT.md).
- At each start, the app deletes the captures that were last written more than 3 days ago.
- The app gives no warning when a new stream starts or when the user opens files. The earlier capture stays. That is why the app gives no warning.

## 3. Where it works

This section lists each target and the way it reaches devices. A **target** is one place where the app runs.

| Target | Devices |
|---|---|
| Desktop | The app uses the ADB server of the machine. It starts the server if necessary. |
| Web | The app uses the website's host. The host gives the page connections to an ADB server. A page with no host shows no device controls. |
| VSCode | The app uses the `adb` of the machine that runs the extension. In a remote window, that is the remote machine. |
| Web with a host's engine | This target has no devices. |

## 4. Open questions

This section lists the questions that are still open.

1. What rate does a real device stream at over ADB?
2. The app limits captures by age only. 3 days of heavy streaming can fill the disk or the quota of the browser. When there is no space, the stream stops and says why. The app deletes nothing early. A size limit can come later.
