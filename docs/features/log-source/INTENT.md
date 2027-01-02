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
- The **Files** tab shows each source as a root in the tree, with its files under it. See section 3.1.
- **Save** in the top bar works for a source, if its plugin permits it. The status bar shows the state that the plugin reports.
- If the connection to a remote engine is lost, the rows on screen stay, and a message gives the reason.

### 3.1 A source in the tree

```
▾ past-streaming-data                [refresh]
   ☐ logcat-1798858268.log              652 KB
▾ android-logs                     [open] [trash]      downloaded
   ☑ log01.log
   ☐ log02.log
▾ other-logs                           [open] [x]      read on the server
   ☐ log01
```

| The user | What happens |
|---|---|
| Presses **open** in the row of the source | All files of the source open, in the order of the plugin. No dialog shows |
| Double-clicks a file | That file opens alone |
| Ticks files, then presses **Open** | The ticked files open, in the order of the plugin |
| Ticks files, then presses **Save** | The plugin saves the ticked files. So the user can get one log of a server on their machine, and does not have to open it |
| Presses **trash**, for a source of temporary files | The app asks first. Then the source goes away, and the app deletes its files from the machine or the browser. If its log shows, the log closes |
| Presses **x**, for each other source | The source goes away, and no file is deleted. If its log shows, the log closes |

- **Delete** at the top of the tree is off for the files of a source. The user deletes a downloaded ticket as a whole. The app never deletes a file on a server.
- **Open** and **Save** are off if the ticks are in more than one source, or in a source and a folder. The tooltip tells why.
- A root goes away when the user or the plugin removes the source, when the connection is lost, and when the app closes.

### 3.2 Downloaded logs after a restart

- A downloaded log stays for 3 days, as a capture in **past-streaming-data** does. At the next start, the plugin adds its downloaded logs again, so the user does not download them again.
- The user can delete a download sooner, with **trash**.
- A download that did not complete does not come back. The app deletes its file after 3 days.
- A source of a remote engine does not come back. The user opens the ticket again.

### 3.3 A link to a ticket

A site can keep its own page with tickets, and open the viewer for the ticket that the user picks there:

1. The page of the site opens the viewer with the ticket in the address.
2. `host.js` gives the ticket to the plugin as an [argument](../plugin-platform/INTENT.md#12-arguments-from-the-site). It can also set the title of the page, and add a button to the rail that goes back to the tickets.
3. The plugin opens the ticket when the viewer starts.

The same link works from a bug report, as a bookmark, and when the user loads the page again. Without a ticket in the address, the user types one in the plugin.

If the plugin cannot open the ticket, it shows its own page with the reason, in place of an empty Logcat page. The user can correct the ticket there.

## 4. Rules

- The app has no code for tickets, sign-in, downloads or servers.
- The app shows a source in the tree, but it does not browse the server. The tree has only the files that the plugin gave.
- A source opens in the order of its files. The plugin knows the order.
- A plugin can have many sources at the same time. Each source of a remote engine keeps its own connection, and its own engine on the server, until it is removed.
- The app deletes temporary files that are older than 3 days, when it starts.
- A plugin reaches only its own temporary files and its own sources.

## 5. Targets

The integrated app and the logcat app, on desktop and on the web. VSCode and the command line have no plugins.

## 6. Out of scope

- Logs of two sources in one list of rows.
- A new connection after a loss. The plugin decides.
- A link to a remote engine that the page gives. Only a plugin gives one.
