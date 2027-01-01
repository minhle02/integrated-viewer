# Log source: intent

This file says what the author of a plugin gets to show logs from any place in the viewer.

Now a page chooses its engine one time, when it starts. So a site needs a landing page: the user signs in there, picks a ticket, and then goes to the viewer. That page has no devices and no local files.

After this feature, a plugin does this work inside the viewer. The viewer does not know what a ticket, a sign-in or a download is. It gives the plugin four means: temporary files, log sources, a change of the engine, and saves.

| Term | Meaning |
|---|---|
| log source | Logs that a plugin gives to the viewer: a title, files, and the engine that reads them |
| local engine | The engine in the process of the app |
| remote engine | An engine on a server. See [Remote engine](../remote-engine/INTENT.md) |
| helper | A program (desktop) or a Worker (web) that a plugin starts, as in the [plugin platform](../plugin-platform/INTENT.md) |
| temporary file | A file that the app gives a place to, and later deletes |

## 1. What the author of a plugin gets

- **Temporary files.** The plugin asks for a path, and its helper writes the file. The file is on the disk of the machine on desktop, and in the private file system of the browser (OPFS) on the web.
- **Log sources.** The plugin adds a source with files for the local engine, or with names for a remote engine that a helper reaches.
- **A change of the engine while the app runs.** To open a source is to change to its engine. There is no reload.
- **Saves.** The plugin says what **Save** does for its source, and it reports the state. The app gives the parts: a save of temporary files, and a call that opens a URL. With a URL, the browser or the download tool of the user gets the file from the server.

The plugin already has the means for its user interface: a page on the rail, or a section in the **Plugins** tab of the Logcat page, with text fields, lists and a progress bar.

## 2. Two uses

| | Download, then read | Read on the server |
|---|---|---|
| The user | Types the link of a ticket in the plugin | The same |
| The helper | Downloads the logs into temporary files | Asks the server to get the logs, and carries the bytes of the engine |
| The engine | Local | Remote |
| The network carries | All of the logs, one time | Only the rows in view |

Each plugin decides which of the two it uses, on desktop and on the web.

## 3. What the user gets

- The user stays in the viewer, with devices and local files.
- The user can change between a source, a local file and a stream at any time. The filters stay. The search, the time filter and the bookmarks start again, as for each new log.
- **Save** in the top bar works for a source, if its plugin permits it. The status bar shows the state that the plugin reports.
- If the connection to a remote engine is lost, the rows on screen stay, and a message gives the reason.

## 4. Rules

- The app has no code for tickets, sign-in, downloads or servers.
- The Explorer does not show log sources.
- A source opens in the order of its files. The plugin knows the order.
- The app deletes temporary files that are older than 3 days, when it starts.
- A plugin reaches only its own temporary files and its own sources.

## 5. Targets

The integrated app and the logcat app, on desktop and on the web. VSCode and the command line have no plugins.

## 6. Out of scope

- Logs of two sources in one list of rows.
- A new connection after a loss. The plugin decides.
- A link to a remote engine that the page gives. Only a plugin gives one.
