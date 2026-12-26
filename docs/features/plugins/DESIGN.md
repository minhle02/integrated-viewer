# Plugins: design

> The [plugin platform](../plugin-platform/DESIGN.md) replaces the API and the device port of this file. Read this file for the history of the components and actions. Where the two differ, the plugin platform is correct.

This file gives how plugins work in the scrcpy viewer. [INTENT.md](INTENT.md) says what they do.

## 1. Summary

A **plugin host** finds the plugins, and runs each one in a Lua state of its own. The script of a plugin runs once, at load. It builds a **tree of components** and gives it to the host. The tree is data in C++: the script does not run again for each frame, except for `Custom` areas.

An **extension panel view** draws the trees in a floating window over the picture, with Dear ImGui and the UI kit. The ready components are C++. When the user presses a part, the view runs its action. An action that is a short form (`key` or `shell`) runs in C++. An action that is a function runs in Lua, on the UI thread, and calls `dev`.

`dev` is a port: `PluginDevice`. The scrcpy app gives it, and turns each call into a message of the app. A key, a touch or a text goes to the mirror's control connection. A shell command goes to the shell queue of the mirror in the mirror hub. The hub runs the commands of a mirror one after the other, on the device loop.

### 1.1 Philosophy

- The script describes. The app draws, holds the state of each part, and pairs each press with its release.
- A plugin is untrusted. It reaches only the device, and only through `dev`.
- A plugin that fails ends only itself.
- The plugin modules know nothing of scrcpy. A later app can give `PluginDevice` in another way.

### 1.2 Decisions

| Question | Answer | Why |
|---|---|---|
| Which language? | Lua 5.4, built from source with the app | About 250 KB of code, and less than 1 MB for each state. It builds for WebAssembly with no change. Its sandbox is a choice of libraries. |
| Not a web view? | No | A browser engine costs tens of MB. The app moved to C++ to save memory. |
| Not native plugins? | No | Dear ImGui has no stable ABI. A native plugin is one binary for each platform and each version of the app, and a bug in it ends the app. |
| Retained or immediate? | Retained: the script builds a tree once. `Custom` is immediate | The ready components need no Lua for each frame. `Custom` gives the freedom to draw. |
| One Lua state for all plugins? | One for each plugin | An error, a limit or a reload touches one plugin only. |
| Where does Lua run? | On the UI thread, in the frame | The tree, the drawing and the input are on that thread. No lock is needed. |
| What does a call of `dev` do? | It sends a message to the app, and returns at once | The frame never waits for the device. |
| How does a plugin read the output of a command? | `dev.exec(command, callback)`. It returns at once. The callback runs in a later frame, with the output or an error. A command has 500 ms | A call that waits would stop the UI. In the browser it could not work: the adb streams go through the main thread, which is also the UI thread. |
| How do shell commands keep their order? | One queue for each mirror, in the mirror hub. It runs one command at a time | A press and its release must not change places. |
| What happens to a key, touch or text with no mirror? | It is dropped | The controls are grey then. A held part is released when the mirror stops. |
| What does a touch use for its point? | Fractions of the screen, from 0 to 1 | The plugin does not know the video size, which changes with the rotation. |
| Which pointer ids do plugin fingers use? | 0 to 9. The mouse's finger is −2 (`GENERIC_FINGER`) | A plugin's finger and the user's finger do not mix. |
| How does a plugin name a key? | Android's name with no `KEYCODE_` prefix, or the number | A table of names, made from Android's `KeyEvent`, is in the app. |
| How does a plugin name an icon? | Lucide's name, such as `volume-2` | The app has the Lucide font (1.86.0). A table of names, made from the same version, is in the app. |
| How does a plugin name a color? | The theme's name of a token, such as `accent` or `line` | The card follows the theme and its changes. |
| Limits of a plugin | 8 MB of memory. 1 000 000 Lua instructions for each call | A loop that does not end, or a table that grows, stops the plugin, not the app. |
| When is a part released by the app? | Mouse button up, mirror stopped or a new ticket, window focus lost, a reload, a plugin error | The same rules as a touch on the picture. |
| Where is the panel? | A floating window over the picture: it moves by its title bar and resizes by its sides and bottom corners. A toolbar button shows it | As in the reference web app. The picture keeps the whole area. |
| Are the ready components in C++ or in Lua? | C++ | They need no Lua for each frame. Their geometry, hold and release are tested once, and a release still runs after the plugin's Lua fails. They use the UI kit's tokens and follow the theme. A plugin that needs another look draws it with `Custom`. |
| How does a wide panel show the cards? | Two modes, Grid and Single, chosen in the title bar. Grid puts the cards in columns, at least 282 wide each. Single shows one card, at most 420 wide, in the middle | A card as wide as the panel makes buttons that are too wide to read. See section 3.5a |
| Where does the app keep the mode and the chosen plugin? | The `kvstorage` section `plugins.panel` (`plugins.panel-2` for the second mirror of the integrated apps). It also keeps the plugins that Grid does not show, and whether the panel is open | They are a choice of the user, as the quick commands of the terminal are. The place and the size of the panel are still not kept |
| Which plugins does Grid show? | All, less those that the user unchecked in the drop-down under the title bar. The section keeps the unchecked ids | A plugin that comes later (a new folder, a site plugin on the web) shows with no step by the user. An id stays kept when its plugin goes, so the plugin is still hidden when it comes back |
| What does a hidden plugin do? | It runs as before: its tasks, its overlay drawing and its input on the picture. Only its card is not drawn | The same rule as for a plugin that Single does not show. Hiding is a choice of layout, not a stop |
| Why are Back, Home and Recents a plugin? | The `navigation` plugin ships with the app. The toolbar of the mirror keeps only the controls of the mirror | The keys of a device differ by device: a head unit has the AAOS card, which has its own Back. A card can be hidden, and a vendor can replace it with a plugin of the same id |
| Does a held Back stay held? | Yes. The buttons use the short form `key`: down on press, up on release | The same as the other key buttons. A long press of Back reaches the device |
| Is the panel open at start? | As the user left it. Each app reads `open` of the section into `MirrorState::panelOpen` before the first frame. `PanelOverlay` writes it when it changes | With the navigation keys in the panel, a closed panel at each start would hide them |
| How does the panel show on the web, where the video canvas is over ImGui? | The video canvas gets holes: a CSS `clip-path` cuts out each ImGui window over the picture | The panel, a pop-up or a tooltip shows through, and the video still shows around it. See section 2.7 of the scrcpy [DESIGN.md](../scrcpy/DESIGN.md). |

## 2. High-level design

This section shows the parts and how they work together.

### 2.1 Blocks

```mermaid
flowchart LR
    subgraph App["apps/integrated-*"]
        Wire["wiring"]
    end
    subgraph Scrcpy["scrcpy feature"]
        View["ScrcpyWidgetView"]
        Update["MirrorUpdate"]
        Dev["MirrorPluginDevice<br/>implements PluginDevice"]
        Service["MirrorService<br/>+ MirrorHub with the shell queue"]
    end
    subgraph Plugin["plugin modules"]
        Host["PluginHost<br/>finds and loads plugins"]
        Lua["LuaPlugin<br/>one Lua state each"]
        Tree["Component tree<br/>GridLayout, IconButton,<br/>RotaryControl, Custom"]
        Panel["ExtensionPanel<br/>draws, takes input"]
    end

    Wire --> Host
    View -- "draws, floating" --> Panel
    Panel --> Tree
    Panel -- "function actions" --> Lua
    Lua -- "builds at load" --> Tree
    Panel -- "key, touch, text, shell" --> Dev
    Lua -- "dev.*" --> Dev
    Dev -- "MirrorMsg" --> Update
    Update -- "SendControl, RunShell" --> Service
```

### 2.2 Load

```mermaid
sequenceDiagram
    participant W as Wiring
    participant H as PluginHost
    participant F as Files
    participant L as LuaPlugin

    W->>H: load(folders)
    H->>F: each */plugin.toml
    F-->>H: id, name, api, entry
    H->>H: a user's plugin replaces a built-in one of the same id
    H->>L: create(manifest, folder)
    L->>L: new state, safe libraries, limits
    L->>L: run entry: panel.add(...) builds the tree
    alt an error
        L-->>H: error with file:line
        H->>H: the card shows the error
    else
        L-->>H: tree
    end
```

### 2.3 A press

```mermaid
sequenceDiagram
    participant U as User
    participant P as ExtensionPanel
    participant L as LuaPlugin
    participant D as MirrorPluginDevice
    participant A as MirrorUpdate
    participant S as MirrorService

    U->>P: mouse down on Vol+
    alt short form { key = "VOLUME_UP" }
        P->>D: key(VOLUME_UP, down)
    else function
        P->>L: call press(dev)
        L->>D: dev.shell("cmd car_service inject-key 24")
    end
    D->>A: PluginKey or PluginShell
    A->>S: SendControl, or RunShell(serial, command)
    U->>P: mouse up
    P->>P: the same with release
```

### 2.4 Release by the app

The panel holds at most one pressed part: the one under the mouse at the press. It runs the release action of that part when one of these happens:

- the mouse button goes up, anywhere;
- the panel is drawn disabled: the mirror stopped, or a new mirror started;
- the window loses the focus;
- the plugins reload;
- the plugin of the part fails. Then only a short form runs, since the plugin's Lua no longer runs.

A `Custom` area holds its own parts. For it, the panel calls its `release_all` function, if it has one, in the same cases.

### 2.5 A command with an answer

`dev.exec` does not wait. The answer comes in a later frame, through the same messages as the other calls, and a queue that the panel reads at the start of each frame.

```mermaid
sequenceDiagram
    participant L as LuaPlugin
    participant D as MirrorPluginDevice
    participant A as MirrorUpdate
    participant S as MirrorHubUpdate (device loop)
    participant E as MirrorEffects
    participant I as ExecInbox
    participant P as ExtensionPanel

    L->>D: dev.exec(command, callback)
    D-->>L: ticket (the plugin keeps callback with it)
    D->>A: PluginExec{ticket, command}
    alt no mirror
        A->>E: ReportExec(NO_DEVICE)
    else
        A->>S: RunExec: the command joins the shell queue
        S->>S: runs it, 500 ms from its start
        S->>A: ShellDone{ticket, status, output}
        A->>E: ReportExec
    end
    E->>I: push
    P->>D: takeExecDone (next frame, panel open)
    D->>I: take
    P->>L: finishExec: callback(output) or callback(nil, reason)
```

A plugin that was reloaded has no callback for the ticket, and the answer is dropped.

## 3. Low-level design

This section gives the modules, the Lua API and the C++ interfaces.

### 3.1 Modules

| Module | Holds | Depends on |
|---|---|---|
| `iv_lua` | Lua 5.4, from its source, built as C. Fetched by CMake with a pinned hash | none |
| `iv_plugin_core` | The component tree, its layout and the geometry of each part. `Action`. `PluginDevice`. `Manifest` and its parser. The tables of key names and icon names | `iv_base`, `iv_tomlplusplus` |
| `iv_plugin_lua` | `LuaPlugin`: the state, the sandbox, the limits, the bindings that build the tree, the calls of functions | `iv_plugin_core`, `iv_lua` |
| `iv_plugin_ui` | `ExtensionPanel`: draws the cards, takes input, runs actions, draws `Custom` areas | `iv_plugin_core`, `iv_plugin_lua`, `iv_ui_kit`, Dear ImGui |
| `iv_plugin_host` | `PluginHost`: finds the plugins in folders, loads and reloads them. `PanelSettings`: reads and writes the section `plugins.panel` | `iv_plugin_core`, `iv_plugin_lua`, `iv_kvstorage` (it reads folders with `std::filesystem`, so it has no `iv_ports`) |
| `iv_scrcpy_app` | Adds `MirrorPluginDevice`, the plugin messages, `RunShell`, `RunExec`, `ExecInbox` | adds `iv_plugin_core` |
| `iv_scrcpy_ui` | `ScrcpyWidgetView` takes an `Overlay`, and has the toolbar button | adds nothing: `Overlay` is its own interface |
| `iv_scrcpy_mirror` | Adds the shell queue, in `MirrorHubUpdate` | none new |

`iv_plugin_core` is built on every target, as `iv_scrcpy_app` needs it. The Lua, host and UI modules are built only with `IV_BUILD_UI`, because Lua is fetched only then. A plugin whose manifest does not parse is in the list with an error, named by its folder.

No plugin module depends on a scrcpy module. A boundary test that must fail to compile checks it, as for logcat.

### 3.2 A plugin's files

```
plugins/aaos/
  plugin.toml
  panel.lua
  keys.lua        -- optional, by require("keys")
```

```toml
id = "aaos"                 # letters, digits and "-". Unique
name = "AAOS controls"      # the card's title
api = 1                     # the plugin API that it needs
entry = "panel.lua"         # optional. This is the default
```

### 3.3 The Lua API

These are the only globals, with the safe parts of the base library and the libraries `string`, `table`, `math` and `utf8`. `print` writes to the app's log, with the plugin's id.

**Components.** Each one is made from a table. A size is in UI units.

| Call | Fields | Draws |
|---|---|---|
| `ui.IconButton{...}` | `icon`, `text`, and an action: `key`, `shell`, or `onPressed`. `onReleased` is optional with each | A button as wide as its cell, and 56 high: the icon over the text, in capitals. A cell narrower than 48 is a load error: `panel.add` checks it at the width of the first card (268), and at draw time a button only shrinks. `key = "NAME"`: down on press, up on release |
| `ui.RotaryControl{...}` | `nudges` (4 or 8, default 8), `center`, `rotate`, `nudge`, `size` (default 160) | A round knob: a center button, a ring, and the nudge buttons around it, in the middle of its cell. See 3.4 |
| `ui.Slider{...}` | `min`, `max`, `step`, `value` (optional), `onChanged` (optional). See 3.4a | A row of three parts under the value: a `<` button, a track with a thumb, and a `>` button. As wide as its cell, and 44 high |
| `ui.GridLayout{...}` | `rows`, `cols`, `title` (optional) | Cells of equal width. The height of a row is the height of its highest cell. `grid:at(row, col, component)` fills a cell, from 0. An empty cell is empty space |
| `ui.Custom{...}` | `width`, `height`, `draw`, `release_all` (optional) | An area that `draw(ui, dev)` draws each frame, in the middle of its cell |
| `panel.add(component)` | | Adds a component to the card, under the one before |

**Actions.** A part takes one of these:

| Form | On press | On release | For `rotate` | For `nudge` |
|---|---|---|---|---|
| `{ key = "NAME" }` | key down | key up | down and up | down on press, up on release |
| `{ shell = "command" }` | runs the command | nothing | runs the command | runs it on press |
| a function | `f(dev, true)` | `f(dev, false)` | `f(dev, steps)`: +1 clockwise, −1 counter-clockwise | `f(dev, direction, pressed)` |
| `{ onPressed = f, onReleased = g }` | `f(dev)` | `g(dev)` | not allowed | `f(dev, direction)` on press, `g(dev, direction)` on release |

`IconButton` takes `onPressed` and `onReleased` as two fields, and each is a function `f(dev)`. Each one is optional. `onPressed` cannot be used with `key` or `shell`. `onReleased` can. The `center` of a `RotaryControl`, `nudge`, and each direction of `nudge` take the form `{ onPressed = f, onReleased = g }`. Each function is optional. The single function with a `pressed` flag stays for `center` and `nudge`.

`rotate` also takes `{ cw = action, ccw = action }`, and `nudge` takes `{ up = action, ... }`, one for each direction. The directions are `up`, `up-right`, `right`, `down-right`, `down`, `down-left`, `left`, `up-left`.

**The device.**

| Call | Does |
|---|---|
| `dev.key(code, action)` | `code`: a name such as `"VOLUME_UP"`, or a number. `action`: `"down"`, `"up"`, or `"press"` (down, then up). Default `"press"` |
| `dev.touch(action, x, y, finger)` | `action`: `"down"`, `"move"` or `"up"`. `x`, `y`: from 0 to 1 of the screen. `finger`: 0 to 9, default 0 |
| `dev.text(s)` | Types the UTF-8 text. Longer than 300 bytes: sent in pieces |
| `dev.shell(command)` | Runs the command on the device, after the commands before it. The output goes to the app's log |
| `dev.exec(command, callback)` | Runs the command as `dev.shell` does, and does not wait. Returns `true`. If 16 commands of the plugin wait for their answer, it returns `false, "busy"` and sends nothing. In a later frame, `callback(output)` runs with what the command wrote (cut at 64 KB), or `callback(nil, reason)`. The `reason` is `"timeout"` (the command ran more than 500 ms), `"no device"` (no mirror runs) or `"failed"` (the command did not start, or its connection broke). The 500 ms count from the moment that the command starts, not from the call: the commands before it in the queue run first. The callback runs while the panel is open, on the UI thread, and may call `dev`. An answer for a plugin that was reloaded is dropped |

A wrong argument is a Lua error, with the file and the line.

**Drawing in `Custom`.** Each call works in the area of the `Custom`, from its top left corner. `ui` here is the same table, with these calls too:

| Call | Does |
|---|---|
| `ui.line(x1, y1, x2, y2, style)` | A line |
| `ui.rect(x, y, w, h, style)` | A rectangle. `style.radius` rounds its corners |
| `ui.circle(x, y, r, style)` | A circle |
| `ui.arc(x, y, r, from, to, style)` | An arc, angles in radians, 0 at the right, clockwise |
| `ui.text(x, y, s, style)` | Text. `style.size`: `"small"`, `"normal"` or `"title"` |
| `ui.icon(x, y, name, style)` | A Lucide icon |
| `ui.hit(id, x, y, w, h)` | An area that takes the mouse. Returns `{ pressed, held, released, hovered }` for this frame |
| `ui.mouse()` | Three values: the mouse position `x`, `y` in the area, and the wheel steps of this frame. A `center` function of a `RotaryControl` gets `(dev, pressed)` on press and on release |

`style` is a table: `fill`, `stroke` (theme token names, and the ten mark colors), `width`.

### 3.4 RotaryControl

The knob has radius R = `size` / 2. The parts, from the center out:

| Part | Area | Input | Action |
|---|---|---|---|
| center | radius 0 to 0.3 R | press and release | `center` |
| ring | 0.3 R to 0.62 R | a click on the left half: one step counter-clockwise. On the right half: one step clockwise. The wheel anywhere on the knob: one step for each notch, down is clockwise | `rotate` |
| nudge | 0.62 R to R, cut in 4 sectors of 90°, or 8 of 45°, centered on each direction | press and release | `nudge` |

The ring shows two curved arrows. Each nudge sector shows a chevron, as in the reference web app. A pressed part shows the SELECTED color.

### 3.4a Slider

A `Slider` has a value that is kept in the component, in C++. The user changes it with the mouse. The script changes it with `slider:setValue(v)`, and reads it with `slider:getValue()`.

**The numbers.** `min`, `max` and `step` are required, and may be floats. A wrong set is a load error with the file and the line:

| Rule | Error |
|---|---|
| `min`, `max` and `step` are finite numbers, none with an absolute value of more than 1e9 | `Slider: min, max and step are numbers from -1e9 to 1e9` |
| `min` is less than `max` | `Slider: min must be less than max` |
| `step` is more than 0 and at most `max - min` | `Slider: step must be more than 0, and at most max - min` |

A last step that is a little more than `max - min`, from the error of floats, is allowed (a relative 1e-9).

**The values.** The values are `min`, `min + step`, `min + 2 * step`, and so on up to `max`. If the last step falls short of `max`, then `max` is a value too: for min 0, max 10 and step 4 the values are 0, 4, 8 and 10. `setValue` and the drag move a number to the nearest value. A value that is out of range goes to the nearest end. The sums are rounded to the digits of the slider, so a step of 0.1 gives 0.3 and not 0.30000000000000004.

**Whole or not.** If `min`, `max` and `step` are all whole numbers (`0`, `100`, `5`, and also `0.0`), the slider is whole: it shows `35`, and `getValue` and `onChanged` give a Lua integer. If one is not, it is a float slider: it shows the digits that the three numbers need (at least 1, at most 4), and the Lua value is a float. `setValue` takes an integer or a float in both. `setValue(12.0)` on a whole slider gives the integer 12.

**The calls.**

| Call | Does |
|---|---|
| `slider:setValue(v)` | `v` must be a finite number. It is made to fit, and kept. It gives the value that it kept. It does not call `onChanged` |
| `slider:getValue()` | The value now |
| `onChanged(dev, value)` | Called when the user changes the value, once for each new value, in the frame. A drag that stays on one value does not call it. A function of the plugin can call `dev` |

`value` starts as `min`, or as the `value` field, made to fit. These calls work at load too, on a slider that the script holds. A call on something that is not a slider (`grid:getValue()`) is a Lua error.

**Parts and input.** Under the value, the control row is 28 high. At each end is a square button (28 × 28), with 6 between a button and the track. The thumb is a circle of radius 7, and it stays inside the track.

| Part | Input | Result |
|---|---|---|
| `<` | press. Held: repeats | the value goes one step down. At `min`: nothing |
| `>` | press. Held: repeats | the value goes one step up. At `max`: nothing |
| track | press, and drag | the value follows the mouse: the x of the mouse is a fraction of the track between the centers of the thumb at both ends. The mouse can leave the track while the button is down: the value stops at `min` or `max` |

While the panel is disabled (no mirror), the buttons and the track do nothing, and `setValue` still works. A slider has no release action: the drag ends when the button goes up, or when the panel is disabled.

### 3.5 C++ interfaces

```cpp
namespace iv::plugin {

// The device, as plugins see it. Calls come on the UI thread and must return
// at once.
class PluginDevice {
 public:
  virtual ~PluginDevice() = default;
  virtual void key(KeyAction i_action, uint32_t i_code) = 0;
  // i_x and i_y are from 0 to 1. i_finger is from 0 to 9.
  virtual void touch(TouchAction i_action, float i_x, float i_y,
                     uint32_t i_finger) = 0;
  virtual void text(std::string i_utf8) = 0;
  virtual void shell(std::string i_command) = 0;
  // Runs a command and keeps what it writes. Gives a ticket at once. The answer
  // comes with that ticket from takeExecDone, in a later frame.
  virtual uint64_t exec(std::string i_command) = 0;
  virtual std::vector<ExecDone> takeExecDone() = 0;
};

// One plugin: its state, its tree, or its error.
class LuaPlugin {
 public:
  static std::unique_ptr<LuaPlugin> load(const Manifest& i_manifest,
                                         const std::filesystem::path& i_folder,
                                         const Limits& i_limits);
  const Manifest& manifest() const;
  const std::optional<base::Error>& error() const;  // set: the plugin is off
  const Component& root() const;                    // a column of panel.add
  // Runs a function action. An error turns the plugin off.
  void call(const FunctionRef& i_function, PluginDevice& o_device,
            const CallArgs& i_args);
  void drawCustom(const Custom& i_custom, CustomCanvas& o_canvas,
                  PluginDevice& o_device);
};

class PluginHost {
 public:
  // Built-in folders first. A plugin of a later folder replaces one with the
  // same id.
  explicit PluginHost(std::vector<std::filesystem::path> i_folders);
  void reload();
  std::span<const std::unique_ptr<LuaPlugin>> plugins() const;
};

// Draws the cards. Called on the UI thread, in the frame.
class ExtensionPanel {
 public:
  ExtensionPanel(PluginHost& o_host, PluginDevice& o_device);
  // Draws the floating window, kept inside i_bounds (the picture's area).
  // i_enabled: a mirror runs. Not enabled: grey, and a held part is released.
  void draw(const Rect& i_bounds, bool i_enabled, const ui::Look& i_look);
  void releaseAll();          // as if the mouse button went up
  Rect windowRect() const;    // as drawn last
};

}  // namespace iv::plugin
```

`ScrcpyWidgetView` takes an optional `Overlay`:

```cpp
namespace iv::scrcpy {
// A window that floats over the picture. Drawn after the picture, in the frame.
class Overlay {
 public:
  virtual ~Overlay() = default;
  // i_bounds: the area of the picture, which the window stays in.
  virtual void draw(const Rect& i_bounds, bool i_enabled, const ui::Look& i_look) = 0;
};
}
```

The app gives an adapter from `ExtensionPanel` to `Overlay`: `PanelOverlay` in `apps/integrated-common`, which owns the `PluginHost`, the `MirrorPluginDevice` and the panel, and is shared by the two integrated apps. `Overlay` has only `draw`. Without an `Overlay`, the toolbar has no panel button.

**The floating window.**

| Rule | Value |
|---|---|
| Size at first | 300 wide. As high as the area, less 16, or the height of the cards if less |
| Place at first | 8 from the top left of the area. Each start places it there again: the app does not keep it |
| Move | Drag of the title bar, which shows a grip icon (`grip-vertical`), the title "Plugins", the Grid and Single buttons, and Reload. The buttons do not move the window |
| Resize | Drag of the left side, the right side, the bottom side, or one of the two bottom corners. The side under the mouse stays under it. At least 240 × 160 |
| Stay inside | After each move, resize, or change of the area, the window is moved back inside the area, and made smaller if necessary |
| Too short for the cards | The cards scroll |
| Too narrow for a part | A knob or a `Custom` area that is wider than its cell starts at the left of the cell, not in the middle. The card cuts what goes past its border at the right. So a `Custom` area of 268 in a window narrower than 298 loses its right end, and its left end stays in the card |
| Input | Dear ImGui gives the mouse to the top window, so a press on the panel is not a touch on the picture |
| Flags | No collapse, no saved settings. It does not take the keyboard focus from the picture when the user presses a part |

### 3.5a Grid and Single

The panel lays out the cards in one of two modes. The mockup is [docs/ui-mockup/plugins-layout](../../ui-mockup/plugins-layout/index.html).

```cpp
namespace iv::plugin {

// iv_plugin_core: how the panel lays out the cards.
enum PanelMode : uint8_t {
  PANEL_MODE_GRID = 0,
  PANEL_MODE_SINGLE,
  PANEL_MODE_MAX,
};

struct PanelChoice {
  PanelMode mode = PANEL_MODE_GRID;
  std::string chosen;  // the id of the plugin that Single shows; empty: none
  // The ids of the plugins that Grid does not show, sorted, each once. Empty:
  // Grid shows all.
  std::vector<std::string> hidden;
};

// iv_plugin_core: the columns of Grid. No Dear ImGui.
struct ColumnRule {
  float least = 0.0F;  // the narrowest a column may be
  float gap = 0.0F;
};
struct Columns {
  uint32_t count = 1U;
  float width = 0.0F;  // of each one
  float gap = 0.0F;
};
class CardFlow {
 public:
  // As many columns as fit in i_width, each at least i_rule.least wide, with
  // the gap between them. At least one. They share the width.
  static Columns columnsFor(float i_width, const ColumnRule& i_rule);
  // Puts each card, in order, at the top of the shortest column. When two
  // columns are equally short, the left one.
  static Flowed flow(std::span<const float> i_heights, const Columns& i_columns);
};

// iv_plugin_host: the section plugins.panel. The only part of the app that
// knows its keys.
class PanelSettings {
 public:
  static constexpr int64_t VERSION = 1;
  static constexpr std::string_view SECTION = "plugins.panel";
  static constexpr std::string_view SECOND_SECTION = "plugins.panel-2";
  // None: Grid, no plugin chosen, none hidden.
  static PanelChoice read(const kvstorage::Store* i_store,
                          std::string_view i_section = SECTION);
  static void write(kvstorage::Store& o_store, const PanelChoice& i_choice,
                    std::string_view i_section = SECTION);
  // Whether the panel is open. None, or not a bool: closed.
  static bool readOpen(const kvstorage::Store* i_store,
                       std::string_view i_section = SECTION);
  static void writeOpen(kvstorage::Store& o_store, bool i_open,
                        std::string_view i_section = SECTION);
};

// iv_plugin_ui
class ExtensionPanel {
 public:
  // i_onChoice is called when the user changes the mode, the plugin, or the
  // plugins that Grid shows.
  ExtensionPanel(PluginHost& o_host, PluginDevice& o_device,
                 PanelChoice i_choice = {},
                 std::function<void(const PanelChoice&)> i_onChoice = {});
  // Where the card of the plugin is, as drawn last. None: not shown (Single
  // shows another, or Grid hides it).
  std::optional<Rect> cardRect(std::string_view i_id) const;
  // ... as before
};

}  // namespace iv::plugin
```

**Title bar.** It has the grip, "Plugins", then two buttons side by side, then Reload. The buttons have icons only: `layout-grid` (tooltip "Grid") and `square` (tooltip "Single"). Each is 26 wide and 22 high. The button of the mode that shows is SELECTED. The panel draws them as it draws Reload, so the title bar fits in a window 240 wide.

**Grid.**

| Rule | Value |
|---|---|
| Body | The panel width, less 8 at each side |
| Columns | `max(1, ⌊(body + 8) / (282 + 8)⌋)`. 282 is the 268 that plugins are written for, plus the border and the padding of a card |
| Column width | `(body − 8 × (columns − 1)) / columns`. One column is as wide as the body, as before |
| Strip | Under the title bar, as in Single: a `ui::Dropdown`, 8 from each side, as wide as the body. See "The Grid drop-down" |
| Cards | The plugins whose id is not in `PanelChoice::hidden`, in the order of the plugins |
| Place of a card | Each shown card, in order, goes to the top of the shortest column. When two columns are equally short, the left one |
| No card | With plugins, but all hidden: `ui::EmptyState` with "No plugin is shown." and the note "Check plugins in the list above." With no plugins at all: the drop-down says "No plugins", and the body is empty |
| Height of the cards | The height of the longest column. The scroll bar scrolls all columns together |

**Single.**

| Rule | Value |
|---|---|
| Drop-down | `ui::Dropdown`, under the title bar, 8 from each side, as wide as the body. Each option is the plugin's name, with its id as a chip. A plugin that failed has the note "failed". When the chosen plugin failed, the button has its `wrong` look. With no plugins, the list says "No plugins" |
| Card | Only the card of the chosen plugin, `min(body, 420)` wide, in the middle of the body. It scrolls under the drop-down, which stays |
| Chosen plugin | The id in `PanelChoice::chosen`. If no plugin has it (the first start, or the plugin went after Reload), the first plugin. That one is not written to the store until the user chooses |

**The Grid drop-down.** The mockup is [docs/ui-mockup/plugins-shown](../../ui-mockup/plugins-shown/index.html).

| Rule | Value |
|---|---|
| Button | The icon `eye`, the prefix "Shown:", then `all N` when no plugin is hidden, or `K of N`. N counts the plugins that the host has now; K those of them that are not hidden. An id in `hidden` with no plugin does not count |
| Options | One for each plugin, in the order of the plugins: a check box, the name, the note "failed" for a plugin that failed, and the id as a dimmed chip. An unchecked plugin has a dim name |
| A click on an option | Adds the id to `hidden`, or takes it out. The list stays open. A click outside the list, or Escape, closes it |
| Reload | `hidden` does not change |

`ui::Dropdown` gets two fields for this. They change nothing for the drop-downs that do not set them:

```cpp
namespace iv::ui {
struct DropdownOption {
  // ... as before
  // A check box before the label, as ui::Checkbox draws it. None: no box.
  std::optional<bool> checked = {};
};
struct DropdownSpec {
  // ... as before
  // A click on an option does not close the list. Dropdown::draw still gives
  // the option that was clicked.
  bool staysOpen = false;
};
}  // namespace iv::ui
```

**A change of mode, of plugin, or of what Grid shows.** The panel lets go of the part that is held, as Reload does, and scrolls to the top. It then calls `i_onChoice`. A plugin that is not shown still runs its tasks and its overlay. A `Custom` area that is not shown is not drawn.

**Open or closed.** `MirrorState::panelOpen` stays the one place that knows whether the panel is open. The section only keeps it between runs:

- At start, each app gives its runtime `PanelOverlay::startState(store, section)`: the `MirrorState` with `panelOpen` from `PanelSettings::readOpen`. `DesktopMirror` and `WebMirror` do it for each mirror of the integrated apps, with the section of that mirror. So the store is made before the runtime.
- `PanelOverlay` keeps the `OverlayFrame::panelOpen` of the last frame. When the value of a frame is not the same, it calls `PanelSettings::writeOpen`. The first frame only takes the value.
- Without a store, nothing is read or written, and the panel is closed at start.

**The section `plugins.panel`.** `PanelOverlay` takes an optional `kvstorage::Store*`. It reads the choice into the panel, and writes each change. Without a store (a screenshot run), the choice is not kept.

```toml
version = 1
mode = "grid"                      # "grid" or "single"; other text or none: "grid"
chosen = "aaos"                    # the id of the plugin that Single shows; none: the first plugin
hidden = ["pointer", "touch-lab"]  # the ids that Grid does not show; none: Grid shows all
open = true                        # whether the panel is open; none: closed
```

`hidden` and `open` are new keys. The version stays 1: a build that does not know them reads the section as before. In `hidden`, an item that is not a string is skipped, and the ids are sorted and made unique when read. An empty `hidden` removes the key.

The integrated apps (`integrated-desktop` and `integrated-web`) give `PanelOverlay` the store that they already have.

### 3.6 Changes in the scrcpy feature

| Part | Change |
|---|---|
| `Touch` (core) | Gets `pointerId`. The mouse's touch keeps −2. The control codec writes it |
| `MirrorState` | Gets `panelOpen`. Its value at start comes from the app: `open` of the panel's section (see "Open or closed" in 3.5a) |
| `MirrorMsg` | Gets `PanelToggled`, `PluginKey{action, code}`, `PluginTouch{action, x, y, finger}`, `PluginText{utf8}`, `PluginShell{command}`, `PluginExec{ticket, command}` |
| `MirrorCmd` | Gets `RunShell{serial, command}`, `RunExec{serial, command, ticket}` and `ReportExec{done}` |
| `MirrorUpdate` | A key, touch or text while a mirror runs: `SendControl`. A touch becomes pixels of the video size. With no mirror: dropped. `PluginShell` while a mirror runs: `RunShell` with the mirror's serial. `PluginExec` while a mirror runs: `RunExec` with the serial. With no mirror: `ReportExec` with `SHELL_STATUS_NO_DEVICE`. The event `ShellDone` is not about a mirror, so the ticket check does not drop it: it becomes `ReportExec` |
| `Mirror` (api) | Gets `shell(serial, command)` and `exec(serial, command, ticket)`. The answer of `exec` is the event `ShellDone{ticket, status, output}`. Its ticket is the call's, not a mirror's |
| `MirrorPluginDevice` (app) | Implements `PluginDevice` as messages. It maps the plugins' touch numbers (MOVE 1, UP 2) to Android's (UP 1, MOVE 2) by name. A touch is in pixels `min(size - 1, floor(fraction * size))`. `exec` gives the next ticket (from 1) and sends `PluginExec`. `takeExecDone` takes the answers from the `ExecInbox` and maps their status |
| `MirrorService`, `MirrorHubUpdate` | The service posts each command to the hub. The hub keeps a queue of the commands of each mirror, and runs the first one: it opens a shell channel to the adb server, reads the output to the end, and logs it. The destructor of the service leaves the hub, which drops the commands that wait and closes the one that runs. A command that runs longer than 30 s (`MirrorTimes::shellLimit`) is let go: its timer fires. `exec` puts a command in the same queue, so it keeps its place among the shell commands. It does not log the output: when the command ends, it keeps the first 64 KB and tells `ShellDone`. The limit comes with each command (500 ms in API 1), from the start of the command. A command that is still open then is cancelled, and the answer is `SHELL_STATUS_TIMEOUT` |
| `MirrorEffects` | `RunExec` calls `Mirror::exec`. `ReportExec` puts the answer in the `ExecInbox`. The inbox is shared with `MirrorPluginDevice` (through `PanelOverlay`), and both are on the UI thread |
| `ScrcpyWidgetView` | Draws the `Overlay` after the picture when `panelOpen`, with the area of the picture as its bounds. The picture keeps the whole area. A toolbar button (`panel-left`) after the keyboard button sends `PanelToggled` |
| Toolbar keys | The toolbar has no Back, Home and Recent apps buttons, and no divider before the keyboard button. `MirrorMsg` has no message of its own for these keys: the `navigation` plugin (section 4a) sends them through `PluginKey` |
| `WebScreen`, `BrowserVideo` | The video canvas gets holes for the ImGui windows over it, in place of hiding while a pop-up is open. See section 2.7 of the scrcpy [DESIGN.md](../scrcpy/DESIGN.md) |
| Web | No thread: the shell queue runs on the device loop, on the main thread |

### 3.7 Where the host finds plugins

| Target | Folders, in order |
|---|---|
| Desktop | `plugins` beside the program (the build copies `assets/plugins` there), then `plugins` in the settings folder (`SettingsFolder::root()`) |
| Web | `/plugins` in the page's data (preloaded from `assets/plugins`). Then `/user-plugins`: before `main`, the page fetches each folder that `window.ivPlugins` lists, as `<url>/plugin.toml` and the files that it names in `files`, and writes them there |

A web plugin from a host lists its files in `plugin.toml`, as `files = ["panel.lua", "keys.lua"]`, because a web server cannot list a folder.

### 3.8 The sandbox

- `luaL_newstate` is not used. The state has an allocator that counts the bytes. Past the limit, an allocation fails, and Lua raises a memory error.
- Only `base`, `string`, `table`, `math` and `utf8` open. Then `dofile`, `loadfile` and `load` are removed, so no file and no compiled code can load.
- `require` finds only `<name>.lua` in the plugin's own folder. A name with `/`, `\` or `..` is an error.
- A count hook, every 1000 instructions, stops a call past the limit with an error.
- Each call into Lua is a protected call. Its error turns the plugin off with the message and its traceback, as `file:line`.

### 3.9 Editor support

This subsection says how an editor checks a plugin as it is written.

- The editor uses [lua-language-server](https://luals.github.io) (LuaLS): in VS Code, the "Lua" extension by sumneko.
- `docs/features/plugin-platform/types/iv-plugin.lua` describes the API of section 3.3 with LuaLS annotations. It never runs.
- `docs/features/plugin-platform/types/iv-names.lua` lists the key names and the icon names that the app takes. `scripts/generate_plugin_types.py` makes it from the app's own tables. Run it after `generate_plugin_tables.py`.
- `.luarc.json` at the root of the repo sets Lua 5.4, turns off the libraries that a plugin does not have, and adds the two files. So the editor completes `ui.IconButton{`, its fields, the icon names and the key names, and marks a wrong field or name.
- An author outside the repo copies the `types` folder, and sets `workspace.library` to it in a `.luarc.json` of their own.
- LuaLS still offers `dofile`, `loadfile` and `load` of the base library. A plugin that calls them fails at load.

## 4. The AAOS plugin

This section gives the plugin that ships with the app. It is in `assets/plugins/aaos`. It uses `cmd car_service`, because AAOS takes the keys of a car's hardware through its car service. It is checked on the AAOS emulator: [INTENT.md](INTENT.md) section 7.

```lua
-- Keys as the car's hardware sends them, through the car service.
local function car_key(code)
  return { shell = "cmd car_service inject-key " .. code }
end

local NUDGE = {
  up = 280, down = 281, left = 282, right = 283,               -- SYSTEM_NAVIGATION_*
  ["up-left"] = 268, ["down-left"] = 269,                      -- DPAD_UP_LEFT, ...
  ["up-right"] = 270, ["down-right"] = 271,
}

local knob = ui.RotaryControl{
  nudges = 8,
  center = car_key(23),                                        -- DPAD_CENTER
  rotate = {
    cw  = { shell = "cmd car_service inject-rotary -c true" },
    ccw = { shell = "cmd car_service inject-rotary -c false" },
  },
  nudge = function(dev, direction, pressed)
    if pressed then dev.shell("cmd car_service inject-key " .. NUDGE[direction]) end
  end,
}

local keys = ui.GridLayout{ rows = 1, cols = 3 }
keys:at(0, 0, ui.IconButton{ icon = "layout-grid",  text = "Apps",   key = "ALL_APPS" })
keys:at(0, 1, ui.IconButton{ icon = "search",       text = "Search", key = "SEARCH" })
keys:at(0, 2, ui.IconButton{ icon = "chevron-left", text = "Back",   key = "BACK" })

local ccp = ui.GridLayout{ rows = 2, cols = 1, title = "CCP KNOB" }
ccp:at(0, 0, knob)
ccp:at(1, 0, keys)

local swhl = ui.GridLayout{ rows = 2, cols = 4, title = "SWHL" }
local BUTTONS = {
  { "phone",        "Call",  5 },   { "circle-check", "OK",    23 },
  { "rewind",       "Seek",  88 },  { "fast-forward", "Track", 87 },
  { "volume-2",     "Vol+",  24 },  { "volume-1",     "Vol-",  25 },
  { "mic",          "Voice", 231 }, { "volume-x",     "Mute",  164 },
}
for i, b in ipairs(BUTTONS) do
  local row, col = (i - 1) // 4, (i - 1) % 4
  swhl:at(row, col, ui.IconButton{ icon = b[1], text = b[2],
                                   shell = "cmd car_service inject-key " .. b[3] })
end

panel.add(ccp)
panel.add(swhl)
```

An example plugin, `docs/features/plugin-platform/examples/vendor-bytes`, shows a vendor's steering wheel that writes bytes to a device file with `adbDeviceChannel.shell("printf ... > /dev/...")`, as the reference web app does. It does not ship with the app.

## 4a. The Navigation plugin

This section gives the second plugin that ships with the app. It is in `assets/plugins/navigation`. It has the keys that every Android device has.

```toml
id = "navigation"
name = "Navigation"
api = 2
entry = "panel.lua"
files = ["panel.lua"]
```

```lua
-- Back, Home and Recent apps: the navigation keys of any Android device.
local keys = ui.GridLayout{ rows = 1, cols = 3 }
keys:at(0, 0, ui.IconButton{ icon = "chevron-left", text = "Back",    key = "BACK" })
keys:at(0, 1, ui.IconButton{ icon = "circle",       text = "Home",    key = "HOME" })
keys:at(0, 2, ui.IconButton{ icon = "square",       text = "Recents", key = "APP_SWITCH" })
panel.add(keys)
```

- The icons are the usual signs of the three keys on Android: a chevron, a circle and a square. The text is "Recents", not "Recent apps": a third of a 268 card is about 86 wide, and "RECENT APPS" in the card's capitals does not fit.
- The card has no title in its grid: the card's own title, "Navigation", is enough.
- The folders are read in sorted order, so the card comes after **AAOS controls** and before **Pointer**.

## 5. Tests

This section lists how each part is tested.

| Part | How |
|---|---|
| `Manifest` | Unit tests: each field, a missing id, a bad id, a newer `api`, `files` |
| Tree and layout | Unit tests with no Lua and no ImGui: a grid in a grid, empty cells, rows of mixed heights, a part wider than its cell, the area of each part |
| `SliderGeometry` | Unit tests with no Lua and no ImGui: each rule of `check`, whole and float sliders, the digits, the nearest step, `max` as a value, floats that do not drift, each end, the parts and the thumb |
| `RotaryControl` geometry | Unit tests: the part at points on each ring and each sector, for 4 and 8 nudges, and on the borders |
| `LuaPlugin` | Tests with scripts in strings: each component and each form of action (`onPressed`, `onReleased`), `dev.exec` with each status, the limit of 16 waiting commands, a wrong argument with its line, an unknown icon or key, `require` in the folder and out of it, each removed function, the memory limit, the instruction limit, an error in a function action |
| `ExtensionPanel` | Drawn in a hidden window, as `ScrcpyWidgetView` is: a click on each part, a press and a release (`onPressed` and `onReleased` of a button and of the knob), the answer of `dev.exec` that reaches its callback, one that is dropped after a reload, a release by each rule of 2.4, a disabled panel, a card with an error, a `Custom` area with `hit` |
| `PluginHost` | Tests with folders in a temporary folder: two folders, a replaced id, a broken plugin next to a good one, reload |
| `CardFlow` | Unit tests: the number of columns at each edge, the width of a column, the shortest column, the left column of two equal ones, no cards |
| `PanelSettings` | Tests with the memory backend: no store, an empty section, each mode, bad text, what is written reads back the same. `hidden`: none, a list, an item that is not a string, ids out of order and twice, an empty list that removes the key. `open`: none, true, false, not a bool. Each of the two sections |
| The Grid drop-down | `ExtensionPanel` tests: a click on an option hides its card and the list stays open, a second click shows it again, the first shown card at the top left, an id in `hidden` with no plugin, all hidden (no card, and a click in the body is no press), a hidden card has no `cardRect`, `i_onChoice` with the new list, Single still lists a hidden plugin, a reload keeps `hidden`, no plugins. The text of the button is checked by hand |
| `ui::Dropdown` | UI kit tests: with `checked` and `staysOpen`, a click on the box or on the label gives the option, the list stays open, and a click outside closes it |
| Open or closed | `PanelOverlay` tests with the memory backend: a frame with another `panelOpen` writes it, the first frame does not, the same value twice writes once. `PanelOverlay::startState` reads `open` of the section into `MirrorState::panelOpen`, which all four apps use. The start of a real app is checked by hand |
| The Navigation plugin | Loaded in a test: no error, one card with three key buttons (BACK, HOME, APP_SWITCH). A press on each sends key down, and the release key up |
| Grid and Single | `ExtensionPanel` tests: the columns of a wide panel and a press in one, a click on each mode button and on the shown one, the one card and its width in a wide and a narrow window, a choice in the drop-down, `i_onChoice`, a chosen id that is not there, a reload, no plugins. A held part cannot meet a change in a test: the mouse that holds it cannot click a button |
| `MirrorUpdate` | Tests of the plugin messages: with and without a mirror, a touch in fractions to pixels, `RunShell` and `RunExec` with the serial, the answer of a command with no mirror |
| `MirrorHubUpdate` | Pure steps with no reactor: the shell commands in their order, and a stop while one runs. `exec`: the output and the ticket, a timeout, the time that starts when the command starts, a long output that is cut |
| The AAOS plugin | Loaded in a test: no error, and the tree has the expected parts |
| A real device | By hand: key buttons on the test tablet (Back, Search, Vol+), and Back, Home and Recents of the Navigation card. The rotary and the car service: on the AAOS emulator. The checks go in [development.md](../../development.md) |
