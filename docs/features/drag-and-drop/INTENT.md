# Drag and drop: intent

The user drops log files on the Log panel to open them. On desktop, the user can also drop a folder, to see it in the Files tab. This is a faster way to do what **Open files** and **Open folder** do.

The mockup is [drag-and-drop](../../ui-mockup/drag-and-drop/index.html).

## 1. Why

This section gives the reasons for the feature.

- The user often has the log in view already, in Finder, in Explorer or in the download list of the browser. With **Open files**, the user must find the same file again in a dialog.
- Without this feature, the desktop app ignores a drop. The web page reads each dropped file into memory and then ignores it. A large log can stop the page.

## 2. Terms

This section gives the words that this feature uses.

| Term | Meaning |
|---|---|
| Log panel | The table of the log on the Logcat page. The search results under it are not part of it. |
| drag | The user moves files over the window and holds the mouse button. |
| drop | The user releases the mouse button. |
| drop sign | The box that shows over the Log panel during a drag. |
| order dialog | The **Open files** dialog, which lists the files, oldest first, before they open. |

## 3. What the user gets

This section describes what the user sees and does.

### 3.1 Where and when

- Only the Log panel accepts a drop. The other panels, the other pages, the mirrors and the logcat widget do not.
- The Log panel accepts a drop only when all of these are true:
  - No stream starts or runs.
  - No files load.
  - No dialog is open.
- So the panel accepts a drop when it is empty, when the files on the screen are loaded, and when the stream on the screen is stopped.

### 3.2 The drag

- During a drag over the window, the Log panel shows the drop sign: **Drop to open logs**.
- The border of the sign is stronger while the mouse is over the panel.
- The sign goes away when the user drops, leaves the window or presses Escape.
- When the panel does not accept a drop, there is no sign.

### 3.3 A drop of files

- This works the same on desktop and on the web.
- A drop of one or more files on the panel shows the order dialog. This is the same dialog as after **Open files**, with the same order: by name.
- The dialog shows for one file too. So a drop by accident never closes the log on the screen.
- **Open** replaces the log on the screen. **Cancel** changes nothing.
- The app does not look at the name or the type of a file. A file that it cannot read shows an error, as with **Open files**.

### 3.4 A drop of a folder

- On desktop, the folder becomes a root in the **Files** tab, as with **Open folder**, and the app shows that tab. The log on the screen stays.
- A folder that is a root already is not added again. The app only shows the tab.
- On the web, the app refuses the folder. It shows the **Files** tab with this message: "Folders cannot be opened here. Drop the files in the folder instead."
- A drop can have files and folders together. Each one follows its own rule.

### 3.5 When a drop does nothing

- A drop outside the Log panel, or while the panel does not accept one, does nothing.
- The app ignores a drop of anything that is not a file or a folder.
- On the web, a drop never makes the browser leave the page to show the file. This is true for each part of the page.

## 4. Targets

This section lists where the feature works, and the limits that it must meet.

| Target | Drop |
|---|---|
| Integrated app, desktop and web | Yes, on its Logcat page |
| Logcat app, desktop and web | Yes |
| VSCode | No. The editor has its own rules for a drop |

| What | Target |
|---|---|
| Memory for a drop | Does not grow with the size of the files |
| Time from the drop to the order dialog | The same as from the choice in **Open files** |

## 5. Out of scope

This section lists what the feature does not do. Each item can come later.

- Open all files of a folder with one drop.
- Add the dropped files to the open files.
- Install an APK, or push a file to the device, with a drop on a mirror.
- Drag a file out of the window.
- Drag rows to change their order.
