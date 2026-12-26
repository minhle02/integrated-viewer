# Plugins: intent

> The [plugin platform](../plugin-platform/INTENT.md) replaces the API of this file with one API. Read this file for the history of the components and actions. Where the two differ, the plugin platform is correct.

This file says what plugins do for the user and for the people who write them.

A plugin adds controls to the scrcpy viewer, such as the rotary knob and the steering wheel buttons of a car's head unit (Android Automotive, AAOS). A plugin is a small Lua script. It builds its controls from ready components, and it can draw controls of its own. The controls send keys, touches and text to the device, and run shell commands on it.

The app ships a plugin for standard AAOS, and a **Navigation** plugin with the Back, Home and Recent apps keys of any Android device. A vendor whose head unit needs other commands writes a plugin of its own, with no change to the app.

This file describes plugin API 1. [Plugin API 2](../plugins-v2/INTENT.md) adds tasks, the overlay, streams and assets.

These words have one meaning in the plugin documents:

| Term | Meaning |
|---|---|
| plugin | A folder with a `plugin.toml` and a Lua script. It adds one card to the extension panel. |
| extension panel | The floating window over the picture that holds the cards. It is not a panel of the logcat viewer. |
| card | The controls of one plugin, under the plugin's name. |
| component | One control that the app gives: `RotaryControl`, `IconButton`, `GridLayout`, or `Custom`. |
| part | One area of a component that the user can press, such as the center button of a rotary control. |
| action | What a part does when it is pressed or released: a function of the plugin, a key, or a shell command. |
| `dev` | The object that a plugin uses to reach the device: `key`, `touch`, `text`, `shell`. |
| nudge | A push of the rotary knob to one side: up, down, left, right, or a diagonal. |

## 1. What the user gets

This section lists what the user can do.

- A button in the toolbar shows or hides the extension panel. The app keeps whether the panel is open, and opens it again at the next start. Each mirror keeps its own. At the first start the panel is hidden.
- The panel floats over the picture. The user moves it by its title bar and resizes it by its sides and bottom corners. It stays inside the area of the picture. A press on the panel is never a touch on the picture.
- On the web, the picture shows around the panel, as on desktop.
- The panel has one card for each plugin. The card of the AAOS plugin has:
  - **CCP KNOB**: a rotary control with a center button, a ring that turns, and 8 nudge buttons. Under it: Apps, Search and Back.
  - **SWHL**: the steering wheel keys: Call, OK, Seek, Track, Vol+, Vol−, Voice and Mute.
- The card of the Navigation plugin has one row of three buttons: **Back**, **Home** and **Recents**. The toolbar of the mirror has no buttons for these keys: they are in this card, so the user can hide them, as any other card.
- Two buttons in the title bar set how the panel shows the cards:
  - **Grid**: the cards are in columns. A wider panel has more columns, so a card does not stretch. A drop-down under the title bar says how many plugins Grid shows, as `Shown: 4 of 6`. Its list has a check box for each plugin. Grid shows the cards of the checked plugins only. The list stays open while the user checks and unchecks plugins.
  - **Single**: a drop-down under the title bar lists all the plugins, also those that Grid does not show. The panel shows only the card of the plugin that the user chooses, and that card is never wider than 420.
  The app keeps the mode, the chosen plugin and the plugins that Grid does not show. Each mirror keeps its own. At the first start the mode is Grid, and Grid shows all plugins.
- A plugin that the app finds for the first time is checked, so Grid shows it. The app keeps only the plugins that the user unchecks.
- A plugin that the panel does not show still runs. Its tasks and its drawing on the picture go on.
- A button that sends a key presses the key on the device, and its release releases it. So a held button stays held on the device. Apps, Search and Back of the AAOS card work so, and the three buttons of the Navigation card. The steering wheel keys go through the car service, which presses and releases at once (section 7).
- The ring turns one step for each click on its left (counter-clockwise) or right (clockwise) half. The mouse wheel over the knob also turns it, one step for each notch.
- The controls work while a mirror runs. At other times they are grey.
- The device never keeps a button held. The app releases a held part when the user releases the mouse button, and also when the mirror stops, the window loses the focus, or the plugins reload.
- A plugin that fails does not stop the app or the mirror. Its card shows the error, with the file and the line.
- **Reload** at the top of the panel reads all plugins again. A plugin's author uses it to try a change with no restart.

## 2. What the author of a plugin gets

This section lists what a plugin can do.

- **Ready components**:
  - `RotaryControl`: a center button, a ring that turns, and 4 or 8 nudge buttons.
  - `IconButton`: a Lucide icon with a short text under it.
  - `Slider`: a bar with a thumb that the user drags, and a `<` button and a `>` button at the ends that move it one step. It has a minimum, a maximum and a step. A plugin sets its value with `setValue` and reads it with `getValue`. The value shows as an integer when the three numbers are whole numbers, and as a float if not.
  - `GridLayout`: rows and columns of components, with an optional title. A cell can hold another grid.
  - `Custom`: an area that the plugin draws itself, with a small set of drawing and input calls, each frame.
- **Actions**: a part takes a Lua function, or one of two short forms: `{ key = "VOLUME_UP" }` or `{ shell = "..." }`. A key in the short form goes down on press and up on release.
- **Press and release**: a button takes two functions, `onPressed` and `onReleased`. `onPressed` runs when the user presses the button. `onReleased` runs when the user lets it go. The center and the nudges of a `RotaryControl` take the same two functions.
- **The device**, through `dev`:
  - `dev.key`: any Android key code, by name or number, down or up.
  - `dev.touch`: a finger at a point of the screen, in fractions of its width and height. A plugin can use up to 10 fingers.
  - `dev.text`: text, as typed.
  - `dev.shell`: a shell command on the device. The commands of one plugin run in their order.
  - `dev.exec`: a shell command on the device, and what it writes. It does not wait. A function of the plugin gets the output in a later frame. A command that runs longer than 500 ms ends with the error `timeout`.
- Key, touch and text go through the mirror's control connection: they arrive within about 1 ms. A shell command takes tens of milliseconds.
- The look follows the app's theme. A plugin names colors by the theme's names, such as `accent`.
- A plugin can split its script into files in its own folder, with `require`.
- Each plugin says which version of the plugin API it needs. The app refuses a plugin that needs a newer version, and says so on its card.

## 3. Safety

This section says what a plugin cannot do.

- A plugin reaches only the device. It cannot read or write files of the computer, start programs on it, or open network connections.
- The Lua libraries `io`, `os`, `package` and `debug` are not there. Lua's own loading of files and of compiled code is not there.
- A plugin that runs too long in one call, or uses too much memory, is stopped. Its card shows why.
- `dev.shell` runs as ADB's shell user on the device, as the user's own `adb shell` does. A user who adds a plugin trusts it with the device.

## 4. Where plugins come from

This section lists where each target finds plugins.

| Target | Plugins |
|---|---|
| Desktop | The plugins beside the program (the plugins that ship with the app), and the user's plugins in the `plugins` folder of the app's settings folder. A user's plugin with the same id replaces the one beside the program. |
| Web | The plugins in the page's data (the plugins that ship with the app), and the plugins that the host lists in `window.ivPlugins`. |

## 5. Targets

This section lists the numbers that plugins must meet. Use a release build to measure them.

| What | Target |
|---|---|
| Memory of each plugin | Less than 1 MB for the AAOS plugin. At most 8 MB, or the plugin is stopped. |
| Time of each frame for the AAOS card | Less than 0.2 ms |
| Size of the app | It grows by less than 400 KB: Lua and the plugin code |
| From a press to the key on the device | The same as a key that the user types on the picture: both go through the mirror's control connection |

## 6. Not in this feature

This section lists what plugins do not do. Each item can come later.

- Images in a `Custom` area.
- The output of a shell command, given back to the plugin.
- Settings that a plugin keeps between runs.
- A ring that turns with a circular drag.
- Plugins for the logcat viewer.
- Plugins in C++ or another compiled language.

## 7. AAOS

This section says what is checked on AAOS.

- Each control of the AAOS plugin works on the AAOS emulator: the rotary control (center, ring, 8 nudges), Apps, Search, Back, and the steering wheel keys.
- Back, Home and Recents of the Navigation plugin work on a phone or a tablet, and on the AAOS emulator.
- The steering wheel keys and the rotary go through `cmd car_service`, which presses and releases a key at once. So these keys are not held while the button is held.
- The head units of other vendors are not in this feature. A vendor that needs other commands writes a plugin of its own.
