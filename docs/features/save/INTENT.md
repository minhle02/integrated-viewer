# Save: intent

The user can save logs to a file of their own. A **stream** sends lines from a device to the app. A **capture** is the file that the app writes for one stream. The user can save the log of a stream, or several past captures joined into one file.

## 1. What the user gets

This section describes the Save buttons and the messages that show the result.

- **Save in the top bar.** The button is in the **Open files** group, in the second row. It writes the whole capture of the stream that is running to one file.
  - The button is on only while a stream runs. After the user presses **Stop**, the button is off. The capture stays on screen.
  - Filters do not change what the app saves. The file has every line that the device sent, as the device wrote it. The file also has the lines that do not parse.
  - The stream keeps running during the save. The app copies the capture up to its last line when the copy opens.
- **Save in the Explorer.** The button is in the Explorer header, next to **Open**. **Delete** is alone at the right edge.
  - The button writes the content of all the ticked files to one file. It writes them one after the other.
  - The app orders the files by file name as written, then by path. The open dialog uses the same order.
  - The button is on only when all the ticked files come from one place that can save. That place is either the past streaming data (the captures of the app) or the logs of a host. If the user ticks other files, or files of both kinds, the button is off.
- **The status bar shows the result.** It shows "Saving…", "Saved 12 MB to name.log", or "Not saved:" followed by the reason, in red.
  - When a host makes the download, the app does not know the size. The status bar then shows "Saved to name.log".
  - The message disappears when the user opens files or starts a stream.
- A button that is off has a tooltip. The tooltip tells the user why the button is off.

## 2. Where the file goes

This section says where the file goes for each target.

| Target | What happens |
|---|---|
| Desktop | The system's save dialog asks for the file. The dialog starts with the capture's name, such as `logcat-1796752557077246000.log`, or `combined.log` for several files. If the user picks a file that already exists, the system asks whether to replace it. |
| Web, with the engine in the page | The app shows no dialog in any browser. All browsers then behave the same. The browser **downloads** the file to its download folder. The file has the capture's name, or `combined.log`. The browser can add `(1)` to a name that it already has. |
| Web, with a host's engine | The top bar's Save is off. The Explorer's Save downloads the ticked logs of the host, if the host offers the download. |
| Web, with no devices | Save is off. |
| VSCode | **Save Capture As…** saves the capture of a streaming tab. |

## 3. Rules

This section lists the rules for saves and for streams.

- If a save fails, the file that was there stays unchanged.
- The app refuses to save to a file that is also one of the sources. The write would destroy the log.
- The app runs one save at a time. While a save runs, both Save buttons are off.
- The app gives no warning when a new stream starts or when the user opens files. The file of the earlier stream stays in the past streaming data.
- **(assumed)** A save made while the stream runs contains the lines that arrived when the user pressed Save.
