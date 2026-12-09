# Streaming in the browser: manual checklist

None of this has been run in a browser yet. Under Node, a fake `ivAdbHost` and a fake OPFS cover the viewer's side, and the host site's tunnel ran against the real backend over the WebSocket.

You need the backend on `http://127.0.0.1:7878` and a device with USB debugging on, attached to the backend's machine.

```sh
cd apps/web/server
npm run build
npm run serve          # https://localhost:8443
```

Keep the browser's console open: send what it prints if anything fails.

| # | Do | Expect | OK |
|---|---|---|---|
| 1 | Open the page | it loads as before; the top bar has two rows; the device chooser is in the second group with **Start** and pause under it; your device is chosen | |
| 2 | Open `/api/v3/transport/sessions` in another tab | one session, with `transport` saying `webrtc` or `websocket` | |
| 3 | Press **Start** | new lines appear and are followed; the side panel names a `logcat-<number>.log` | |
| 4 | Scroll up or press pause, then press it again | the view freezes while the line count grows; then it follows again | |
| 5 | Filter, search, bookmark and copy while streaming | they work as on files; new filters read the stream again from its start | |
| 5a | Press Ctrl+F (⌘F on a Mac) with the page in focus | the search field (second row of the top bar) has the keyboard; the browser's own find bar does **not** open | |
| 5c | Stream, then press **Save** under Open files | a file `logcat-….log` is downloaded, with every line so far; the status bar says "Saved … as …" | |
| 5d | Tick two captures of past-streaming-data, press the Explorer's **Save** icon | one file `combined.log` is downloaded, with the two in the order of their names | |
| 5e | Press **Save** with no stream running, and open the page with no devices | the button is off, with a tooltip that says why | |
| 5f | Save in Chrome, Firefox and Safari; reload the page a day later | the file downloads in each; Safari is the one that may refuse a download that comes late; the files made for it (`temp-save`) are gone after a day | |
| 5g | With a host engine (`?ticket=…`, the example host), open the **File Explorer** tab | one root, named after the ticket, which opens to the logs with their sizes; it has no close button | |
| 5h | Tick two of the host's logs, press **Open** | the "put in order" dialog, then the rows | |
| 5i | Tick two of the host's logs, press the Explorer's **Save** icon | one download, with both logs in the order of their names; the status bar says "Saved to …" (no size) | |
| 5j | Tick host logs, look at **Delete**; then tick a capture and a host log together | Delete is off, "Files of the host are not deleted here"; with both kinds ticked Save is off too | |
| 5b | Search `a.b` with **Re** off, then on | off: found as typed; on: `.` matches any character | |
| 6 | Press **Stop**, then **Start** | the lines stay after Stop; Start begins an empty log and a new file | |
| 7 | Start and Stop 15 times in a row | it keeps working | |
| 8 | Unplug the device while streaming | **Stream stopped**, with the reason; what arrived stays | |
| 9 | Stop the backend while streaming, start it again, press **Retry** if shown | a reason that makes sense, then the devices come back | |
| 10 | Add `?tunnel=websocket` to the address, and stream | the same, and the session says `websocket` | |
| 11 | Reload while streaming | the page comes back and can stream; the old session is gone from the list | |
| 12 | Leave the tab hidden for 5 minutes while streaming | the stream went on, with no gap | |
| 13 | Run the snippet below | one file per stream that gave lines, with its size | |
| 14 | Stream a busy device for 10 minutes, then change a filter | no lines lost against `adb logcat`; note how long the new filter takes, and the tab's memory | |
| 15 | Open files, with and without a stream before | files load as before | |
| 16 | Rename `dist/web/host.js` and reload | files work, and there are no device controls | |
| 17 | After 3 days, reload and run the snippet | the old captures are gone | |

The captures, from the console:

```js
const folder = await (await navigator.storage.getDirectory()).getDirectoryHandle('temp-live-run');
for await (const [name, file] of folder.entries()) console.log(name, (await file.getFile()).size);
```
