# Menu bar: intent

This file says what the user gets when the device bar becomes the menu bar.

Now the bar at the top of the window has the word **Device**, the device drop-down, and the theme drop-down at the right end. The bar cannot show which log the window is about, and the user cannot change how the window is laid out.

After this feature, the bar is the menu bar. It can show a title that the integrator gives, such as the name of a ticket. It has a **View** button, which opens the view settings of the page. On the Integrated page, these are the layouts, with a picture of each. The device drop-down and the theme drop-down show their names inside the box. The [logcat layout](../logcat-layout/INTENT.md) feature comes before this one: it gives the Logcat page the layout that this feature keeps.

The [menu bar mockup](../../ui-mockup/menu-bar/index.html) shows each case.

These words have one meaning in the documents of this feature. The words widget, active, rail and page have the meanings that the [integrated view intent](../integrated-view/INTENT.md) and the [logcat fork intent](../logcat-fork/INTENT.md) give. The words standalone app, integrated app and logcat view have the meanings that the [logcat in one view intent](../logcat-one-view/INTENT.md) gives.

| Term | Meaning |
|---|---|
| menu bar | The bar above the page, from the left edge to the right edge, or from the rail to the right edge. It was the device bar. |
| group | A part of the menu bar that holds controls that belong together: the title, the device group, or the look group. |
| device group | The device drop-down, and **Retry** and the reason when adb cannot be reached. |
| look group | The **View** button and the theme drop-down. |
| View panel | The panel that **View** opens. The page draws what is in it. |
| title | A short text that the integrator gives the window, such as `AAOS-48213`. The user cannot change it. |
| integrator | The person or the program that starts the app or sets up the web page: a script, a site, or a host of a remote engine. |
| layout | Which widgets the Integrated page shows, and where. |
| mirror | A scrcpy widget. A layout can have two. |

## 1. What the user gets

This section lists what the user can do.

### 1.1 The menu bar

- The title is at the left end of the menu bar, if the integrator gives one.
- The other groups are at the right end, in this order, from left to right:
  1. The device group, if the page has a way to the devices.
  2. The look group.
- A divider (`|`) separates two groups that touch: the device group and the look group. The empty space between the title and the device group separates them, so no divider is there.
- The device drop-down shows **Device:** inside the box, in dim text, then the device. The drop-down has no icon. The word **Device** is not beside the box any more.
- When adb cannot be reached, the drop-down shows **Device: adb is not reachable**, in red. **Retry** and the reason follow, as now.
- The theme drop-down shows **Theme:** inside the box, in dim text, then the theme, such as **Theme: Slate Dark**. The drop-down has no icon. Its list does not change: **System** first, then the themes.
- The standalone app and the integrated app have the same menu bar. The integrated app also has the rail at the left.

### 1.2 The title

- The integrator gives the title when the app starts:
  - On the desktop, with the start option `--title TEXT`.
  - On a web page, with `window.ivRemote.title`, or with `window.ivTitle` on a page with no remote engine. The page reads it once, when it starts.
- The title is at the left end of the menu bar. It is bold, in the blue mark color of the theme. It has no frame.
- The user can select the title and copy it: a drag or a double-click selects, Ctrl+C (⌘C on macOS) copies, and a right-click opens a menu with **Copy**. The user cannot change the title.
- The title is not wider than 360 points. A longer title scrolls while the user selects. **Copy** copies all of the selection. A tooltip shows all of the title.
- The title is also in the title of the window, before the name of the app: `AAOS-48213 — Integrated Viewer`. On the web, the title of the tab is the same.
- With no title, the left end of the menu bar is empty. The window has the name of the app only, as now.
- **New window** gives the title to the fork window.

### 1.3 The View panel

- **View** opens the View panel under it. The page that shows draws what is in the panel, and acts on what the user does in it.
- A click on a choice in the panel chooses it at once and closes the panel. Esc, or a click outside, closes it.
- The app keeps each choice between runs.
- Only the Integrated page has view settings. The Logcat page has one layout, which the [logcat layout intent](../logcat-layout/INTENT.md) gives. On a page with no view settings, **View** is off, and its tooltip says **The Logcat page has no view settings**.
- An app with no page that has view settings has no **View** button. Thus the standalone app has none.

### 1.4 The layouts of the Integrated page

- The View panel of the Integrated page has the section **Integrated layout**. It shows a picture of each layout: a small grid with a block for each widget, with its icon and its name. A check and a blue frame mark the layout now.
- The pictures are in a grid of two columns and two rows, in the order of the table below. The first row has **Mirror, terminal, logcat** and **Two mirrors, terminal**. The second row has **Two mirrors** and **Two mirrors, logcat**.
- Each layout has one widget across the top. Under it are two widgets side by side, or one widget with all the width.
- In the picture of a layout with two mirrors, the blocks of the mirrors say **Mirror 1** (the top) and **Mirror 2**. In the picture of **Mirror, terminal, logcat**, the block says **Mirror**.

  | Layout | Top | Lower left | Lower right |
  |---|---|---|---|
  | **Mirror, terminal, logcat** (the layout at the first start) | Mirror | Terminal | Logcat widget |
  | **Two mirrors, terminal** | Mirror | Terminal | Second mirror |
  | **Two mirrors** | Mirror | Second mirror, with all the width | |
  | **Two mirrors, logcat** | Mirror | Second mirror | Logcat widget |

- In each layout that has the logcat widget, it is at the lower right. Its view is made for that place, not for the lower left.
- A splitter is between the top and the lower part, and one is between two lower widgets. Each splitter keeps its place when the layout changes: the top has the same share of the height in each layout, and the lower left has the same share of the width in each layout that has two lower widgets.

- The two mirrors show two displays of the chosen device, such as the main display and the cluster display of a car. Each mirror has its own display drop-down, its own **Start** and **Stop**, and its own buttons.
- The two mirrors are the same, except for the rules that choose their display. Each mirror has all the plugins, in its own plugin panel. The plugins of a mirror send their keys and touches to the display of that mirror. Each panel keeps its own **Grid** or **Single** choice between runs.
- Each mirror chooses its display by these rules:

  | When | The first mirror | The second mirror |
  |---|---|---|
  | A device is chosen that the mirror did not have before: at the start of the app, or when the user picks another device | Takes the built-in display, as now. | Takes the first display that the first mirror does not show. If no display is free, it takes none: its drop-down says **Choose a display**, and **Start** is off. |
  | The user picks a display | Takes it. No rule changes it later. | Takes it, also the one that the first mirror shows. No rule changes it later. |
  | The same device comes back after it went away | Goes back to its last display only. | Goes back to its last display only. |

- A mirror starts by itself only with a display that the device has, as [section 1.6 of the integrated view intent](../integrated-view/INTENT.md#16-starting-by-itself) says for its waits. A stop by the user is final for that mirror, as now.
- While a mirror waits to start by itself and does not have its display, it reads the displays of the device again every 2 seconds. Thus a display that comes late, such as the cluster display of a car that starts again, is found.
- If the display does not come within the wait, the mirror does not start by itself and does not take another display. **Start** is off, and its tooltip says why. The user can pick another display.
- The logcat widget is not on the page in **Two mirrors, terminal** and **Two mirrors**. The logcat stream does not stop: the Logcat page of the rail shows it.
- The terminal is not on the page in **Two mirrors** and **Two mirrors, logcat**. A terminal that runs stops when the user picks one of them, after the dialog below.
- A change of layout that takes away a mirror or the terminal while it is active opens a dialog:
  - The title is **Change the layout?**
  - The text names what stops, such as **Changing the layout will stop Mirror 2 on HWC display 1 (Display 2). Are you sure?** A mirror has the name that the View panel gives it, **Mirror 1** or **Mirror 2**, and then the display that it shows, if it has one.
  - Under it: **From** the layout now, **to** the layout picked.
  - The buttons are **No** and **Yes**.
- **Yes** stops what the new layout does not have, then changes the layout. **No**, Esc, or a click outside the dialog closes it. Nothing changes.
- A change of layout that takes away no active widget changes the layout at once, with no dialog. The logcat widget is never the cause of the dialog, because its stream goes on.
- A change of device stops all active features, both mirrors too. The dialog of the device bar names them.

## 2. Where it works

This section lists each target.

| Target | Title from | Device group | View |
|---|---|---|---|
| Integrated app, desktop | `--title` | Yes. | Yes. On on the Integrated page, off on the Logcat page. |
| Integrated app, web | `window.ivTitle` | Yes, with the site's host for adb. | Yes, as on the desktop. |
| Standalone app, desktop | `--title` | Yes. | No. |
| Standalone app, web, with the site's host for adb | `window.ivTitle` | Yes. | No. |
| Standalone app, web, with no host for adb | `window.ivTitle` | No. | No. |
| Standalone app, web, with a remote engine | `window.ivRemote.title` | No. | No. |

The VSCode extension does not change. It has its own TypeScript UI. The standalone scrcpy app and the standalone terminal app do not change.

## 3. Targets

This section lists the numbers that the feature must meet. Use a release build to measure them.

| What | Target |
|---|---|
| The first frame of each app | Not later than before this feature. |
| Memory of each app, with one mirror | Less than 1 MB more than before this feature. |
| A click on a layout in the View panel | The next frame shows the new layout. |
| The second mirror | The same targets as the first mirror in the [scrcpy intent](../scrcpy/INTENT.md). |

## 4. Not in this feature

This section lists what this feature does not do. Each item can come later.

- More layouts than the four above, and a layout that the user makes.
- Two mirrors of two devices.
- A title that the user types, or that the app makes, such as the device model.
- A change of the title after the start.
- Other menus than **View**, and view settings for the Logcat page.
- The menu of the system on macOS.
- The VSCode extension, the standalone scrcpy app and the standalone terminal app.
