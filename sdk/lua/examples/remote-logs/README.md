# Remote logs

This example opens the logs of a ticket from a server, without leaving the viewer. It adds the page **Tickets** to the rail. The page has two buttons:

| Button | What it does |
|---|---|
| **Download** | A helper writes the logs to a temporary file. The engine of the app reads the file. **Save** copies it |
| **Read on server** | The engine of the server reads the logs. A helper carries its messages. **Save** opens the link of the server |

Use **Download** if the user needs the log after the connection ends. Use **Read on server** if the log is large and only some lines are necessary.

## Try it

1. Start the example host. [host.py](../../../python/examples/host.py) tells how to make the zip:

   ```sh
   pip install websockets
   python host.py /path/to/android-logs.zip --port 8765
   ```

2. Add this folder to the viewer.
   - **Desktop:** the helper is a Python program. It needs Python 3.9 or later and the package `websockets`.
   - **Web:** the helper is a Worker, so the user needs nothing. The site must forward `/remote`, with WebSockets, to the host. `npm run serve` of `apps/web-common/server` does this. List the folder in `window.ivPlugins`.
3. Open **Tickets**, type `android-logs`, and press a button.

If the server is not on the site of the page, or not on `http://localhost:8765` on desktop, set **Server** in the options of the plugin.

## Use it with your server

Change only the helpers, `bin/remote.js` and `bin/remote.py`. The top of `main.lua` lists their commands. In the helper, add the sign-in, the address of your server and the form of its answers.

- A link that works one time, as the one of the example host, does not work with a download tool that uses many connections. Such a tool needs a link that works many times, `Range` requests and no cookie.
- `fetch` to another origin needs CORS on the server. A `WebSocket` has no CORS, so the server must check the `Origin` header.
