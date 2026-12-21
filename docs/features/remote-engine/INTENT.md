# Remote engine: intent

The engine reads logs. It can run in a process, or on a machine that is not the one that shows the log.

This document says what the engine gives three readers: a user, a host, and a user of an SDK. A **host** is the program of an integrator that serves the viewer. A **viewer** is the app that shows logs.

## 1. What the user gets

This section lists what a user gets from the remote engine.

- The viewer shows logs that are on a server. The engine reads them there. Only the rows in view cross the network.
- The viewer shows logs from a ticket's archive before the host downloads all of them. While the server gets the files, the user puts them in order.
- When the user opens a ticket again, it opens from its caches. The server does not download a log again when the log's cache is complete.
- Scrolling stays within the 300 ms delay that the app allows. The viewer loads one screen of rows above the rows in view, and one screen below them. So a usual scroll does not wait for the network.
- The host can ask the web viewer to show the "put in order" dialog when it starts. The dialog holds the files that the host chooses. The user puts them in order and presses **Open**. **Cancel** closes the dialog, and the viewer stays empty.
- The local engine remains. The desktop app, the command line, and the web page without a server use the engine in their own process, with no encoding.

## 2. What a host gets

This section lists what a host gets from the remote engine.

- The program `iv_logcat_host` holds one engine. A host starts one program for each viewer that connects. The host communicates with each program over stdin and stdout.
- The host owns the network, sign-in, access, downloads, decryption, and unpacking. The engine and the viewer only pass bytes.
- The host gives the program the names of the files it serves. The engine reads only those files. The exception is when the host gives the program the argument `--open-paths`.
- The host can stream logs from the Android devices of the machine. It can do so only when it starts the program with `--streams`.
- The program writes its own logs as frames. A host can keep these frames in a file.
- A host chooses whether the web viewer shows the "put in order" dialog when it starts. It sets `openFilesAtStart: true` on `window.ivRemote`. Without this field, the viewer starts with no dialog, as before.
- If the engine crashes, only the process of that engine ends. The other viewers keep running.

## 3. What a user of an SDK gets

This section lists each SDK, who uses it, and what it gives.

| SDK | For | Gives |
|---|---|---|
| Python, `ivlogcat` | A server written in Python | `Engine` and `VirtualFileSystem`. It starts `iv_logcat_host`, serves files by name, and relays the viewer's bytes |
| TypeScript, `ivlogcat/node` | The VSCode extension, or a server on Node | `Program`. It starts `iv_logcat_host` with real paths, and relays the frames |
| TypeScript, `ivlogcat/web` | A webview, or a web page with a UI of its own | `Viewer`: the app logic in WebAssembly, without a drawing library. The UI sends intents and receives state |

## 4. Rules

This section lists the rules of the remote engine.

- The engine never accesses the network. The viewer never accesses the network either. The page or the host gives the viewer a link.
- One engine for each viewer.
- The wire format between a host and `iv_logcat_host` is a contract. A change to the wire format does one of these things:
  - It changes a file identifier.
  - It adds fields at the end of a table.
  - It adds members at the end of a union.
- What a viewer sees never names a path on the disk of the server. The exception is a capture path, when the host lets the program stream.
- The dialog at start exists only in remote mode. Without `window.ivRemote`, the viewer opens the files of the user. A browser opens its file chooser only after a click of the user, so the viewer cannot show it at start.
- The engine refuses a wrong message from a viewer, and it keeps running. A wrong message from the host ends the program.
- The program and the SDKs run on Linux (x64 and arm64), macOS, and Windows. A Linux program built static against musl runs on any distribution.

## 5. Open questions

This section lists the questions that are still open.

- Nobody measured the speed of a large frame on Windows. The pipe buffer there is 4 KiB by default.
- How is the static musl program included in the Linux wheel of the Python SDK?
- The speed of the musl build on x64 is an open question. Only arm64 is measured.
- Past captures in a remote viewer are an open question. The program does not list, save, or remove them.
