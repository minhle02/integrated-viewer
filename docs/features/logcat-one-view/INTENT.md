# Logcat in one view: intent

This file says what the user gets when the standalone logcat app and the Logcat page of the integrated app show the same window.

The two apps show the full logcat viewer with the same view class, but they show it in two forms. The standalone app has the device drop-down and the theme drop-down in the logcat top bar. The integrated app has a menu bar above the viewer, and **New window** in the top bar. So the user sees two different apps, and each change to the top bar must work in two layouts.

After this feature, the logcat viewer has one form. Each app puts the same menu bar above it. The integrated app also has the rail at the left. The standalone app gets **New window** too.

The [logcat fork mockup](../../ui-mockup/logcat-fork/index.html), case 2, shows the Logcat page of the integrated app. The standalone window is that page without the rail.

These words have one meaning in the documents of this feature. The words widget, active, rail and page have the meanings that the [integrated view intent](../integrated-view/INTENT.md) and the [logcat fork intent](../logcat-fork/INTENT.md) give. The words fork, source window, fork window, source capture and join have the meanings that the logcat fork intent gives.

| Term | Meaning |
|---|---|
| standalone app | The logcat app with no other features: `iv_logcat_desktop` on the desktop, `logcat-web/index.html` on the web. |
| integrated app | The app with the rail: `iv_integrated_desktop` on the desktop, `integrated-web/index.html` on the web. |
| logcat view | The full logcat viewer: its top bar, the side panel, the log, the search results, the selected line and the status line. |
| menu bar | The bar above the logcat view, from the left edge to the right edge: the device drop-down, the reason and **Retry** when adb cannot be reached, and the theme drop-down at the right end. |
| feature | A part of an app that uses the chosen device: the logcat stream, the scrcpy mirror or the terminal. |

## 1. What the user gets

This section lists what the user can do.

### 1.1 One look

- The standalone app shows the rail, the menu bar, and the logcat view under it. The Logcat page of the integrated app shows the same. The rail of the standalone app has **Logcat** and **Settings** only.
- The Settings page of the standalone app is the one of the integrated app: the theme, the ADB source, and the plugins.
- The standalone app loads plugins, as the integrated app does. The [PID finder](../logcat-plugins/INTENT.md) ships with it.
- The logcat top bar is the same in both apps. It has three groups, from left to right:
  1. **Open files**, and **Save** under it.
  2. **Start**, **Stop** or **Retry**, and the pause button. **New window** is under them.
  3. The time filter, the quick filter and the level buttons. The search field, with its case button and **Re**, is under them. This group takes the width that the other groups leave.
- The logcat top bar has no device drop-down and no theme drop-down. The menu bar has them.
- A change to the logcat view shows in both apps in the same way.

### 1.2 The menu bar of the standalone app

- The menu bar works as the menu bar of the integrated app:
  - The drop-down of the devices that adb sees, with **Device:** inside it. A device that is not ready shows why, such as **offline**, and cannot be picked.
  - When adb cannot be reached, the drop-down says so, and the bar shows **Retry** and the reason.
  - When no device is chosen and only one device is ready, that device is chosen.
  - The theme drop-down is at the right end. The app keeps the theme that the user picks between runs, as it does now.
- The menu bar chooses the device for the stream. **Start** streams from the device that the menu bar shows.
- A page with no way to the devices shows only the theme drop-down in the menu bar. The logcat top bar then has no second group, as now. Two pages are of this type: a web page whose site gives no host for adb, and a web page with a remote engine (`window.ivRemote`).

### 1.3 A change of device during a stream

- The device drop-down can be used while the stream runs.
- While the stream starts or runs, a pick of another device opens a dialog:
  - The title is **Change the device?**
  - The text is **Changing device will stop the logcat. Are you sure?**
  - Under it: **From** the device now, **to** the device picked.
  - The buttons are **No** and **Yes**.
- **Yes** stops the stream and chooses the new device. The log stays shown, as a stream that has stopped. The stream does not start again by itself: the user presses **Start**.
- **No**, Esc, or a click outside the dialog closes it. Nothing changes.
- If the device picked is not ready any more while the dialog is open, the dialog closes. Nothing changes.
- While no stream starts or runs, a pick changes the device at once, with no dialog.
- The integrated app does not change. Its dialog keeps its text, which names the scrcpy mirror, the shell and the logcat.

### 1.4 New window in the standalone app

- The logcat top bar of the standalone app has **New window**, under **Start**, as in the integrated app.
- **New window** does what the [logcat fork intent](../logcat-fork/INTENT.md), section 1.4, says, with one difference: the new window is a window of the standalone app, not of the integrated app.
  - The button works when the log is a capture: a stream that runs, or a stream that has stopped. Its tooltip says why it is off.
  - The fork window has the same chosen device and the same quick filter.
  - If the source window still streams, the fork window copies the source capture up to the join, then streams by itself.
  - If the source window does not stream any more, the fork window opens the source capture as a file.
- Each app forks into itself. A fork of the standalone app opens the standalone app. A fork of the integrated app opens the integrated app, on its Logcat page.
- A page with no way to the devices has no **New window**, as it has no stream.

## 2. Where it works

This section lists each target.

| Target | Menu bar | Dialog on a change of device | New window |
|---|---|---|---|
| Desktop, macOS and Windows (`iv_logcat_desktop`) | The devices and the theme. | Yes. | A new process of `iv_logcat_desktop`, with the same `--adb`. |
| Desktop, macOS and Windows (the Logcat page of the integrated app) | The devices and the theme. | Yes. | A new process of `iv_integrated_desktop`, on its Logcat page, with the same `--adb`. |
| Web, with the site's host for adb (`window.ivAdbHost`) | The devices and the theme. | Yes. | A new tab of `logcat-web/index.html`, at the same address. |
| Web, with no host for adb | The theme only. | No: there are no devices. | No. |
| Web, with a remote engine (`window.ivRemote`) | The theme only. | No: there are no devices. | No: the captures are on the remote host. |

The VSCode extension does not change. It has its own TypeScript UI.

## 3. Targets

This section lists the numbers that the feature must meet. Use a release build to measure them.

| What | Target |
|---|---|
| The first frame of the standalone app | Not later than before this feature. |
| Memory of the standalone app | Less than 1 MB more than before this feature. |
| A pick of a device while no stream runs | The next frame shows the device. |
| The fork of the standalone app | The targets of the [logcat fork intent](../logcat-fork/INTENT.md), section 3. |

## 4. Not in this feature

This section lists what this feature does not do. Each item can come later.

- A fork from one app into the other.
- A change to the logcat widget of the Integrated page.
- A start of the stream after a change of device, by itself.
- The VSCode extension.
