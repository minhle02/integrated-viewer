# Explorer: intent

The user finds log files in a tree, ticks several, and opens, saves or deletes them. A **tree** lists folders and files. A **tick** is a check box on a row.

## 1. What the user gets

This section lists what the user sees and does in the Explorer.

- **Stream and capture.** A **stream** writes to a **capture**, which is a log file.
- **Two tabs in the side panel:** **Files** and **Filters**. A third tab, **Plugins**, shows while a plugin has a [logcat panel](../logcat-plugins/INTENT.md). The titles are in a row at the top. A click on a title shows that tab.
  - **Filters** has the filters at the top. The bookmarks are under the filters.
  - **Files** has the tree at the top. Under the tree, it shows either the list of open files, or the stream controls while a stream is shown.
  - Starting a stream and opening files do not change the tab.
- **The tree** shows folders and files under one or more roots. A **root** is a top-level entry in the tree.
  - The user clicks the arrow, or double-clicks, to open or close a folder.
  - The tree shows the size of each file.
  - The tree lists folders first, then files. The tree sorts each group by name, as written.
  - A folder shows at most 2,000 entries. If there are more, it shows a row "n more".
- **Ticks.** The user ticks a file to select it. The user ticks a folder to select the files listed under it. So the user ticks the root of the past streaming data to select all captures.
- **Open (n)** opens the ticked files. It uses the "put in order" dialog, as the Open files button does. A double-click on one file opens that file alone.
- **Save** joins the ticked files into one file. See [Save](../save/INTENT.md).
- **Delete** deletes the ticked captures. It first shows a question dialog.
- The **Open folder** button is enabled on desktop only. On the web, the button is disabled.

## 2. Roots

This section lists the roots on each platform.

| Root | Desktop | Web, engine in the page | Web, host's engine |
|---|---|---|---|
| A folder the user opened | yes | no | no |
| **past-streaming-data**: the captures of earlier streams | yes | yes, if the page can stream | no |
| The host's logs, named after the ticket (such as `android-logs`) | no | no | yes, if the host offers a listing |

- The past streaming data is on the machine that runs the app, or in the browser. It is not on the Android device. The app does not browse the device.
- The fixed roots stay. The user can close the folders that the user opened.
- The app does not keep the opened folders after a restart.

## 3. Deleting

This section tells how the user deletes captures and caches. A **cache** is data that the app makes when a file is opened.

**Captures.** The user ticks captures in **past-streaming-data**. Then the user presses **Delete**.

- **Delete** is enabled only when every ticked file is a capture. If any other file is ticked, **Delete** is disabled, and its tooltip says "Only past streaming data can be deleted". For host files, the tooltip says "Files of the host are not deleted here".
- A capture that is **in use** has no check box. The row says "in use". A capture is in use when the stream writes to it now, or when it is among the open files.
- When the stream stops, its capture is no longer in use. The user can then tick, open, save and delete it. If the log on screen shows the capture, the deletion closes that log first.
- The app first shows a question dialog:

  > **Delete captures**
  > Delete 3 captures (47 MB)?
  > logcat-1733650000.log, logcat-1733660000.log, and 1 more
  > Their caches are deleted too. This cannot be undone.
  > [Cancel] [Delete]

  The dialog names up to 5 files. Then it says "and n more". If the log on screen shows one of them, the dialog also says "The log on screen shows one of these, and is closed." Escape and Cancel each close the dialog. Nothing is deleted.
- After the deletion, the app lists the folder again. The app clears the ticks of the deleted files.
- If another window or tab holds a capture open, that capture stays. A line under the header says how many captures stayed, or it shows the error.
- The app also deletes captures that are older than 3 days. It does this at each start.

**Caches.** A folder named `.iv_cache` has a delete button in its row. The app first shows a question dialog that says: "Everything in this folder is deleted. The caches are made again when a file is opened." Only a folder with exactly that name has the button. A cache that a window still holds stays. The app shows it as "in use".

## 4. The host's files

This section tells what the user can do with the files that the host serves.

- With a host's engine, the root lists the logs that the host serves. The list shows folders and sizes. **Open** opens the ticked logs.
- **Save** downloads one file from the ticked logs, in file-name order, if the host offers it.
- **Delete** is disabled for host files. The host owns the files.
- A host that offers no listing has no root.

## 5. Open questions

This section lists what is not decided yet.

- One web app has one engine. The engine is either its own, or the host's. So the web app cannot show local files and host files together. A later design can let the browser's engine read the host's files, or join two engines. Nothing is decided.
