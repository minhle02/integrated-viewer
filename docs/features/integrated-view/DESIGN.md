# Integrated view: design

This document describes how the design meets [INTENT.md](INTENT.md). The words widget, menu bar, chosen device, active and standalone app have the meanings that INTENT.md gives.

## 1. Summary

This section gives the main idea of the design.

The integrated view is a fourth app that puts the three features in one window. It adds no engine, no protocol and no device code. Each feature keeps its own state, update, effects and sources, as in its standalone app. The new app holds three runtimes, one for each feature, and a fourth, small runtime of its own for the menu bar.

Each feature gets a second view, `<Feature>WidgetView`, beside the view of its standalone app: `ScrcpyWidgetView`, `TerminalWidgetView` and `LogcatWidgetView`. A widget view fills the space that the caller gives it, as `LogView` does today. It reads the same state and sends the same messages as the standalone view. It only draws less.

The menu bar is the only part that knows all three features. It does not send them its state. After each step, one rule gives the chosen device to each widget that can take it: the **hand-over**.

| As is | To be |
|---|---|
| Three standalone apps, each in its own window and each with its own device drop-down. | One more app, `iv_integrated_desktop` and `integrated.html`, that shows the three as widgets in one window, with one menu bar. |
| `MirrorView`, `TerminalView` and `AppView` take the whole window. | Each feature also has a widget view that fills the space given to it. The standalone views do not change for the user. |
| The quick filter is private to the logcat `TopBar`. | `QuickFilterBar`, a public part of `logcat/ui`, draws it. `TopBar` and `LogcatWidgetView` both use it. |
| The right-click menu of the log offers **Copy** and a bookmark. | `RowTableSpec` says whether to offer the bookmark. The logcat widget offers **Copy** only. |
| On the web, three pages, each with its own WebAssembly program. | One more page, with one program that holds the three features. |
| The scrcpy intent planned a side bar in TypeScript that shows the pages next to each other. | The window is composed in C++, on desktop and web alike. |

### 1.1 Philosophy

This subsection lists the principles that the design follows.

- A feature does not know the integrated view, or the other features.
- A widget view draws only. It reads the state and sends messages.
- A widget view fills the space it is given. It does not place itself in the window.
- The standalone apps keep their views. Shared drawing goes into private parts of the feature's UI module.
- Each feature keeps its own runtime, state, effects and sources.
- The menu bar holds the chosen device. A feature holds its own copy, as today.
- The menu bar talks to a feature only through a `FeatureLink`.
- One rule gives the chosen device to the widgets: the hand-over, after each step.
- The menu bar never changes a feature while that feature is active. It asks the user first, and stops it.
- The app makes each adb part once: one transport, one launcher, one device service, and one device loop with one mirror hub.
- One settings store for the whole app. Each feature keeps its own sections.
- The logcat widget does not change the filter list. It shares the list with the Logcat page, and shows a chip when filters are on.
- The app draws only when a widget has something new, or for input.

### 1.2 Decisions

This subsection lists the choices that the design makes, and why.

| Question | Choice | Why |
|---|---|---|
| Compose in C++, or show the three pages next to each other in HTML? | C++, in one window. | One program, one set of fonts and one adb connection. The pages could not share a device. The desktop gets the same window. |
| Give the widget views a rectangle? | No. The caller opens a child area of the right size. The widget fills it. | Dear ImGui then clips, scrolls and gives the focus for each widget. `LogView` already works this way. |
| One view with a "compact" flag, or a second view? | A second view, `<Feature>WidgetView`. | The standalone view stays as it is. The widget view has no branches for the other case. |
| Where does the shared drawing go? | Into a private header of each feature's UI module, such as `MirrorParts.h`. | Both views use it. Nothing outside the module sees it. |
| Does the menu bar have its own device list? | Yes, from its own `DeviceListener` on the shared device service. | It must show the devices while no feature has them yet. The service tells all its listeners from one thread. |
| How does the chosen device reach the features? | The hand-over: after each step, each widget that is not active, has the device ready in its own list, and has another device gets `DeviceChosen`. | Each feature takes a device only when its own list has it, and not while it is active. The rule waits for both, and never sends a message that the feature drops. So it cannot loop. |
| A new device while a widget is active? | A dialog asks. **Yes** stops the active widgets. The hand-over then gives the device to each one as it stops. | A feature cannot change its device while it is active. The user decides, as the reference web app does not ask. |
| How does the menu bar know that a widget is active? | The app tells it with `LinksChanged` after each step, when the set of active widgets changes. | The update of the menu bar stays pure, with no link to the features. |
| What do **Root** and **Unroot** do to the other widgets? | Nothing special. The mirror and the stream stop with an error, as they do when the device goes away. The mirror then starts again by itself, as after any loss of the device (section 2.5). | The logcat widget never starts by itself. |
| Who starts the scrcpy widget and the terminal widget by themselves? | `AutoStart`, in `apps/integrated-common`. It runs after the hand-over in each frame, with the time as a parameter. | It sees the links only, as the hand-over does, and a test can give it a clock. |
| How does it tell a loss from a stop by the user? | `FeatureLink::lost`: the feature ended with an error that the user did not ask for. The scrcpy state is `MirrorStopped` with an error. The terminal state is `ShellEnded` with an error, not an exit code. | The two features already make this difference for their own banners and notes. |
| Why wait for the device to go and come back? | After a loss, `AutoStart` starts only when the device was not ready, and is ready again. | A mirror that ends while the device stays connected would end again at once, and loop. |
| Theme | The saved pick, else the system's. The menu bar has the theme drop-down. `ThemePicked` sets the name in `MenuBarState::theme`, and `KeepTheme` saves it. | The scrcpy viewer and the terminal have no theme choice, and the logcat widget has none. One choice in the shell gives the same `look.theme` to all of them. `MenuBarView::themeOf` makes the theme from the name and the system. See the [themes design](../themes/DESIGN.md). |
| The filter list of the logcat viewer | The integrated app keeps it, as the standalone app does. The widget and the Logcat page share one logcat runtime, so they share one list. | The list is made on the Logcat page. When filters are on, the widget shows a chip, so a list that hides lines can be seen. See the [logcat-fork design](../logcat-fork/DESIGN.md). |
| The sizes of the widgets | Kept in the view's memory, and not saved. | Saving them is a small feature of its own. |
| Does the menu bar choose a device by itself? | Yes, when exactly one device is ready and none is chosen, and no widget is active. | The logcat stream already does this. Without it in the bar, logcat alone would be ready while the bar is empty. |
| Status lines | The logcat widget keeps `StatusLine`. The other two have none. | Their errors already show in their own area: the banner over the picture, and the note in the screen. |

## 2. High-level design

This section shows how the data moves between the main parts.

### 2.1 Blocks

```mermaid
flowchart TB
  subgraph App["iv_integrated_desktop / iv_integrated_web"]
    Loop["frame loop"]
    IV["IntegratedView"]
    DB["MenuBarView + ChangeDeviceDialog"]
    IR["menu bar runtime<br/>MenuBarState"]
    Links["ScrcpyLink, TerminalLink, LogcatLink<br/>(FeatureLink)"]
  end
  subgraph Features
    SR["scrcpy runtime<br/>MirrorState"]
    TR["terminal runtime<br/>TerminalState"]
    LR["logcat runtime<br/>AppState"]
    SW["ScrcpyWidgetView"]
    TW["TerminalWidgetView"]
    LW["LogcatWidgetView"]
  end
  subgraph Shared["made once"]
    DS["DeviceService"]
    DL["ProgramLoop, MirrorHub"]
    ST["kvstorage Store"]
  end
  Loop --> IR & SR & TR & LR
  Loop --> IV & DB
  IV --> SW & TW & LW
  Loop -- "hand-over, LinksChanged" --> Links
  Links -- "DeviceChosen, Stop" --> SR & TR & LR
  IR -- "StopLinks, RetryDevices" --> Links
  DS --> IR & SR & TR & LR
  DL --> SR & TR
  ST --> TR & LR
```

The frame loop steps the runtimes, runs the hand-over, then draws. The links are the only code that knows both the menu bar and the features. The menu bar and its runtime are the same in the logcat apps (see [Logcat in one view](../logcat-one-view/DESIGN.md)).

### 2.2 Choose a device while nothing runs

```mermaid
sequenceDiagram
  actor User
  participant Bar as MenuBarView
  participant IR as menu bar runtime
  participant FL as frame loop
  participant L as each FeatureLink
  participant F as each feature runtime
  User->>Bar: picks SM-X133
  Bar->>IR: DevicePicked{serial}
  Note over IR: no widget active:<br/>chosen = serial
  FL->>IR: step
  FL->>L: handOver(chosen)
  L->>F: DeviceChosen{serial}<br/>(not active, ready in its list, other device)
  FL->>F: step
  Note over F: chosen = serial,<br/>Start can work
```

If a feature has not yet heard of the device from the device service, the hand-over skips it. It hands over in a later frame, when the feature's list has the device. The `DevicesChanged` of that feature wakes the loop for that frame.

### 2.3 Change the device while widgets run

```mermaid
sequenceDiagram
  actor User
  participant Bar as MenuBarView
  participant Dlg as ChangeDeviceDialog
  participant IR as menu bar runtime
  participant FL as frame loop
  participant L as each FeatureLink
  participant F as each feature runtime
  User->>Bar: picks emulator-5554
  Bar->>IR: DevicePicked{serial}
  Note over IR: active is not empty:<br/>pending = serial
  FL->>Dlg: draw (pending is set)
  User->>Dlg: Yes
  Dlg->>IR: ChangeConfirmed
  IR-->>FL: StopLinks{active}
  Note over IR: chosen = pending,<br/>pending = none
  FL->>L: stop()
  L->>F: StopPressed / StreamStopPressed
  F-->>F: stopping, then stopped
  FL->>L: handOver(chosen), after each step
  L->>F: DeviceChosen{serial}, once F is not active
  FL->>IR: LinksChanged{active = none}
```

**No** sends `ChangeCancelled`, and the runtime only clears `pending`. If the pending device leaves the list, `DevicesChanged` clears `pending`, and the dialog closes.

### 2.4 The logcat widget

```mermaid
sequenceDiagram
  actor User
  participant W as LogcatWidgetView
  participant Q as QuickFilterBar
  participant LR as logcat runtime
  participant E as engine
  User->>W: Start
  W->>LR: ToStream{StreamStartPressed}
  LR->>E: stream of the chosen device
  User->>Q: types "libc" in Tag
  Q->>LR: ToFilters{QuickEdited}
  Note over Q: 0.5 s with no typing
  Q->>LR: ToFilters{QuickApplyPressed}
  LR->>E: SetLayer{LAYER_QUICK}
  E-->>LR: rows
  User->>W: selects rows, right-click, Copy
  W->>LR: ToLog{RowsCopyPressed{range}}
  LR-->>W: StatusLine: "Copied 3 lines"
```

These are the messages of the logcat viewer. The widget adds none.

### 2.5 Start by itself

```mermaid
stateDiagram-v2
  [*] --> Waiting: app starts (30 s)
  Active --> Waiting: lost, a device that went away (30 s)
  Active --> Idle: stopped by the user, or exit
  Waiting --> Active: the device is ready, and the widget has it
  Waiting --> Idle: 30 s are over, or the user started the widget, or chose another device
  Idle --> [*]
```

For each widget of the scrcpy and the terminal, `AutoStart` keeps one wait. In each frame, after the hand-over:

1. If the link is active, the wait ends. The serial of the device is kept, in case this is the last frame of the session.
2. If the link was active in the last frame and is not now, and `lost()` is true, a wait starts for that serial, with a deadline of 30 s. If `lost()` is false, nothing starts: the user stopped it.
3. A wait that is over its deadline ends.
4. After a loss, the wait first sees the device not ready. Then, when it is ready again, `AutoStart` sends `DevicePicked` if the menu bar let go of it while no widget is active. Then the hand-over gives the device to the feature, and `start()` sends the feature its **Start** message.
5. At the start of the app, the wait is for `chosen` of the menu bar instead of a serial.

The 30 seconds need no timer. A device that comes or goes wakes the frame loop, and the deadline is read then. The widget shows no note while it waits.

### 2.6 The web page

`integrated.html` is beside `logcat.html`, `scrcpy.html` and `terminal.html` in the web build. It loads the same `host.js`, the same service worker for cross-origin isolation, the same `XzDecoder.js`, and `iv_integrated_web.js`. The program holds what the three pages hold:

- the fonts, the plugins and the scrcpy server file, loaded before `main`.
- a local engine for logcat, with its pool and its OPFS cache store. The page has no remote engine.
- one `BrowserTransport`, one device service, and one `ProgramLoop` with one `MirrorHub`. The loop runs on the main thread. The mirror, the shell and the log stream are separate streams through `window.ivAdbHost`.
- `BrowserVideo` for the picture. The canvas lies over the area of the scrcpy widget.

The threads that start before `main` are those of the logcat engine, the file worker, and spare Workers for plugin helpers. The mirrors, the shell and the log streams need none, because the device loop and the decoders run on the main thread. The build sets the number after a count on the running page.

### 2.7 Buttons that a site adds

The rail draws these buttons. The site's script keeps them. The two sides meet at a small object, `window.ivNav`, in `apps/integrated-web/NavButtons.js`. `integrated.html` loads it as a plain script, before `host.js` and before the program. So `host.js` can add buttons while it loads.

```mermaid
flowchart LR
    Site["site script<br/>ivNav.addButton"] --> Nav["window.ivNav<br/>(NavButtons.js)"]
    Nav -- "watch: changed" --> BN["BrowserNav"]
    BN -- "wake" --> Win["Window::waker"]
    Win --> Tick["next frame"]
    Tick -- "buttons()" --> BN
    Tick --> Shell["ShellView / Rail"]
    Shell -- "pressed index" --> Tick
    Tick -- "press(id)" --> BN
    BN --> Nav
    Nav --> Click["onClick of the site"]
```

- `ivNav` keeps the buttons in the order added, each with a number. It has a version number that goes up on each change. The viewer reads it through `list()`, `version()`, `watch()` and `press()`. The site uses `addButton()` only.
- `BrowserNav` (platform, web only) asks `watch` to call it on each change. It then wakes the window. It reads the list only when the version has changed.
- `apps::RailButtons::of` turns each site button into an `integrated::RailButton`: the icon as text (Lucide's glyph, or `circle-help` if the name is not Lucide's) and the title.
- `ShellView::draw` takes the rail buttons and gives back the index of the one that was pressed. It does nothing else with a press, and it sends no message. The page is not an `IntegratedState` part, because a site button has no effect on the state of the window.
- The web app keeps the number of the pressed button. It runs `BrowserNav::press` after the frame, not during it, because the site's function can do anything.
- `RailItem` cuts a title that is wider than the item and adds dots.

Rail buttons that do not fit in the height of the window are cut off. A site is to add only a few.

## 3. Low-level design

This section shows the classes and the modules.

### 3.1 Modules

```mermaid
flowchart LR
  subgraph new
    IA["integrated/app"]
    IU["integrated/ui"]
    BA["menu-bar/app"]
    BU["menu-bar/ui"]
    AC["apps/common<br/>apps/integrated-common"]
    AD["apps/integrated-desktop"]
    AW["apps/integrated-web"]
  end
  SU["scrcpy/ui"]
  TU["terminal/ui"]
  LU["logcat/ui"]
  SA["scrcpy/app"]
  TA["terminal/app"]
  LA["logcat/app"]
  P["ports"]
  K["ui-kit"]
  BA --> P
  BU --> BA & K
  IU --> IA & K
  AC --> BA & BU
  AD & AW --> AC & IU & SU & TU & LU & SA & TA & LA
```

- `menu-bar/app` knows `ports::Device` and nothing of the features. `integrated/app` holds the page only.
- `menu-bar/ui` draws the menu bar and the dialog. `integrated/ui` lays out the window. It takes the bar, the pages and the three widgets as functions to call, so it does not know the features either.
- Only the apps know the features. `FeatureLink`, `LogcatLink`, `HandOver` and `MenuBarEffects` are in `apps/common`, which the logcat apps also use. `ScrcpyLink`, `TerminalLink` and `AutoStart` are in `apps/integrated-common`.

### 3.2 Classes

```mermaid
classDiagram
  class MenuBarState {
    vector~Device~ devices
    optional~Error~ devicesError
    optional~string~ chosen
    optional~string~ pending
    LinkSet active
    optional~string~ theme
  }
  class MenuBarUpdate {
    +apply(state, msg) Step
    +canChange(state) bool
  }
  class MenuBarSource {
    DeviceListener
    +poll(dispatch)
  }
  class FeatureLink {
    <<interface>>
    +active() bool
    +chosen() optional~string~
    +hasReady(serial) bool
    +choose(serial)
    +stop()
    +lost() bool
    +start()
  }
  class AutoStart {
    +run(state, links, dispatch, now)
  }
  class ScrcpyLink
  class TerminalLink
  class LogcatLink
  class IntegratedView {
    +draw(look, memory, widgets)
  }
  class MenuBarView {
    +draw(input, look, dispatch)
    +themeOf(name, dark)$ ThemeId
  }
  class ChangeDeviceDialog {
    +draw(state, question, look, dispatch)
  }
  class ScrcpyWidgetView {
    +draw(MirrorState, look, dispatch)
  }
  class TerminalWidgetView {
    +draw(TerminalState, look, dispatch)
  }
  class LogcatWidgetView {
    +draw(AppState, look, memory, dispatch) LogcatWidgetResult
  }
  class QuickFilterBar {
    +draw(input, look, memory, dispatch) optional~double~
  }
  AutoStart ..> FeatureLink : start, lost
  FeatureLink <|.. ScrcpyLink
  FeatureLink <|.. TerminalLink
  FeatureLink <|.. LogcatLink
  MenuBarUpdate ..> MenuBarState
  MenuBarSource ..> MenuBarState : DevicesChanged
  MenuBarView ..> MenuBarState
  ChangeDeviceDialog ..> MenuBarState
  IntegratedView ..> ScrcpyWidgetView : calls
  IntegratedView ..> TerminalWidgetView : calls
  IntegratedView ..> LogcatWidgetView : calls
  LogcatWidgetView --> QuickFilterBar
  TopBar --> QuickFilterBar
```

### 3.3 The widget views

Each widget view is in the UI module of its feature, beside the standalone view.

| Widget view | Draws | Leaves out |
|---|---|---|
| `ScrcpyWidgetView` | The toolbar (display drop-down, **Start**/**Stop**, swipe, keyboard, plugins), the picture and its input, the banner, the placeholder, the plugin panel. | The device drop-down, the status line. |
| `TerminalWidgetView` | The toolbar (**Start**/**Stop**, **Root**, **Unroot**, `as root` or `as shell`), the screen, the quick bar, the quick commands dialog. | The device drop-down, the status line. |
| `LogcatWidgetView` | One toolbar row (**Start**/**Stop**/**Retry**, `QuickFilterBar`), `LogView` with a menu of **Copy** only, `StatusLine`. | Everything else of `AppView`. |

The shared parts move out of the anonymous namespace of the standalone view into a private header of the module: `MirrorParts.h` in `scrcpy/ui/src`, `TerminalParts.h` in `terminal/ui/src`. The placeholder text is a parameter, because the widget says "Choose a device in the bar above".

`QuickFilterBar` takes the four fields, their case buttons, their drop-downs and the level buttons out of `TopBar.cpp`. Its memory is the part of `TopBarMemory` that the quick filter uses. `TopBar` keeps the search field, which shares the drop-down memory, so the drop-down memory stays one value that `TopBar` passes on.

`RowTableSpec` and `LogViewInput` get `offerBookmark`, true by default. With false, `RowMenu` shows **Copy** only.

Each widget toolbar starts with a dim title (**Scrcpy**, **Terminal**, **Logcat**). The idle notes are "Press Start to show the screen of X." and "Choose a device in the bar above." The scrcpy widget keeps the standalone text **No mirror**.

The drop-down code of the quick filter and of the search field is a public class, `RecentDropDown`, with the `SuggestMemory` value (open, selected, keyboard). `TopBarMemory` holds a `QuickFilterMemory` (case buttons, time of the last typing) and a `SuggestMemory`. `QuickFilterInput` carries `room`, the width that `TopBar` or the widget gives it. `LogcatWidgetMemory` is `{quick, suggest, log}`.

`LogViewInput` has `offerFiles`, true by default. The widget sets it to false: with nothing open, `LogView` says **No log** and offers no **Open files** button. `StreamControls::actionButton` is public, so the widget toolbar uses the same **Start**/**Stop**/**Retry** button.

`HandOver` is a class with the static function `HandOver::run`. `TerminalLink::active` counts a restart of adbd as busy. The dialog of a device change adds a dim line "From X to Y.". `ClipboardHost` is a `logcat::Host` that has the clipboard and gives no files. The status line of the logcat widget is the stock `StatusLine`, with `StatusLineOffers{.devices = true, .files = false}`: while idle it says **Not streaming** and the number of ready devices.

`DesktopScreen.cpp` and `WebScreen.cpp` are compiled from the scrcpy app folders. `WebScreen` takes the name of the Dear ImGui window that holds the picture: `scrcpy` or `integrated`. The mode `--screenshot` draws the idle window only and starts nothing.

## 4. Pseudocode

This section shows the main interfaces.

### 4.1 State, messages and commands of the menu bar

```cpp
// In menu-bar/app. A link is a number that the app gives to each feature.
inline constexpr size_t MAX_LINKS = 8;
using LinkSet = std::bitset<MAX_LINKS>;

struct MenuBarState {
  std::vector<ports::Device> devices;
  std::optional<base::Error> devicesError;
  std::optional<std::string> chosen;   // what the menu bar shows
  std::optional<std::string> pending;  // the dialog is open for it
  LinkSet active;                      // as the app last told it
  std::optional<std::string> theme;    // see the themes design
};

// From the view.
struct DevicePicked { std::string serial; };
struct ChangeConfirmed {};
struct ChangeCancelled {};
struct DevicesRetryPressed {};
// From the source and the app.
struct DevicesChanged { ports::DeviceSnapshot snapshot; };
struct LinksChanged { LinkSet active; };
using MenuBarMsg = std::variant<DevicePicked, ChangeConfirmed, ChangeCancelled,
                                  DevicesRetryPressed, ThemePicked, DevicesChanged,
                                  LinksChanged>;

// For the effects.
struct StopLinks { LinkSet which; };
struct RetryDevices {};
using MenuBarCmd = std::variant<StopLinks, RetryDevices, KeepTheme>;
```

### 4.2 Update

```cpp
Step apply(MenuBarState s, const MenuBarMsg& m) {
  return visit(m,
    [&](const DevicePicked& p) {
      if (!isReady(s, p.serial) || s.chosen == p.serial) return Step{s, {}};
      if (s.active.none()) { s.chosen = p.serial; return Step{s, {}}; }
      s.pending = p.serial;  // the dialog asks
      return Step{s, {}};
    },
    [&](const ChangeConfirmed&) {
      if (!s.pending) return Step{s, {}};
      s.chosen = std::exchange(s.pending, std::nullopt);
      return Step{s, {StopLinks{s.active}}};  // the hand-over does the rest
    },
    [&](const ChangeCancelled&) { s.pending.reset(); return Step{s, {}}; },
    [&](const DevicesRetryPressed&) { return Step{s, {RetryDevices{}}}; },
    [&](const DevicesChanged& c) {
      s.devices = c.snapshot.devices;
      s.devicesError = c.snapshot.error;
      if (s.pending && !isReady(s, *s.pending)) s.pending.reset();
      // As each feature does: a device that is gone stays only while it is used.
      if (s.chosen && s.active.none() && !isReady(s, *s.chosen) && !s.devicesError)
        s.chosen.reset();
      // As the logcat stream does: the only ready device is chosen.
      if (!s.chosen && s.active.none() && !s.devicesError && readyCount(s) == 1)
        s.chosen = onlyReady(s);
      return Step{s, {}};
    },
    [&](const LinksChanged& w) { s.active = w.active; return Step{s, {}}; });
}
```

### 4.3 The links and the hand-over

```cpp
// In apps/common. One for each feature.
class FeatureLink {
 public:
  virtual ~FeatureLink() = default;
  virtual bool active() const = 0;
  virtual std::optional<std::string> chosen() const = 0;
  virtual bool hasReady(const std::string& serial) const = 0;  // in its own list
  virtual void choose(const std::string& serial) = 0;          // sends DeviceChosen
  virtual void stop() = 0;                                     // sends its Stop
};

class LogcatLink final : public FeatureLink {
  bool active() const override { return StreamUpdate::isActive(m_runtime.state().stream); }
  void choose(const std::string& serial) override {
    m_runtime.dispatch(logcat::ToStream{logcat::DeviceChosen{serial}});
  }
  void stop() override { m_runtime.dispatch(logcat::ToStream{logcat::StreamStopPressed{}}); }
  // ...
};

// After the runtimes step, before the view draws.
void HandOver::run(const MenuBarState& s, std::span<FeatureLink* const> links,
                   const Dispatch<MenuBarMsg>& bar) {
  LinkSet active;
  for (size_t i = 0; i < links.size(); ++i) {
    FeatureLink& link = *links[i];
    active[i] = link.active();
    if (s.chosen && !link.active() && link.hasReady(*s.chosen) && link.chosen() != s.chosen)
      link.choose(*s.chosen);  // the feature takes it at its next step
  }
  if (active != s.active) bar.send(LinksChanged{active});
}
```

Each message that the hand-over sends is one that the feature takes. So the hand-over does not send it again in the next frame, and the loop does not spin.

### 4.4 The views

```cpp
// In integrated/ui. The window, and where each widget goes.
struct IntegratedViewMemory {
  ui::SplitterMemory topSplitter, sideSplitter;
  float topHeight = 0.52F;   // of the body, as a share
  float terminalWidth = 0.46F;
};

struct Widgets {  // the app gives these; each fills the current child area
  std::function<void()> scrcpy, terminal, logcat;
};

// ShellView draws the menu bar above it (see the logcat fork design).
void IntegratedView::draw(const ui::Look& look, IntegratedViewMemory& m,
                          const Widgets& w) {
  child("scrcpy", {0, topHeightPx(m)}, w.scrcpy);
  splitter(STACKED, m.topSplitter, m.topHeight);
  child("terminal", {terminalWidthPx(m), 0}, w.terminal);
  ImGui::SameLine(0, 0);
  splitter(SIDE_BY_SIDE, m.sideSplitter, m.terminalWidth);
  ImGui::SameLine(0, 0);
  child("logcat", {0, 0}, w.logcat);
}

// In menu-bar/ui.
struct MenuBarInput { const MenuBarState& state; bool devices = true; };  // false: theme only
void MenuBarView::draw(const MenuBarInput& in, const ui::Look& look,
                         const mvu::Dispatch<MenuBarMsg>& send);
// Open while state.pending is set. The app gives the question.
void ChangeDeviceDialog::draw(const MenuBarState& state, std::string_view question,
                              const ui::Look& look, const mvu::Dispatch<MenuBarMsg>& send);

// In logcat/ui.
struct LogcatWidgetMemory {
  QuickFilterMemory quick;
  RowTableMemory log;
};

LogcatWidgetResult LogcatWidgetView::draw(const AppState& s, const ui::Look& look,
                                          LogcatWidgetMemory& m,
                                          const mvu::Dispatch<AppMsg>& send) {
  ui::Toolbar::begin("logcat-bar", look);
  startStopButton(s.stream, look, toStream(send));  // Start, Stop or Retry
  ui::Toolbar::divider(look);
  result.redrawAfter = QuickFilterBar::draw({s.filters}, look, m.quick, toFilters(send));
  ui::Toolbar::end();
  child("log", {0, avail().y - ui::STATUS_BAR_HEIGHT}, [&] {
    result.animating = LogView::draw({s.log, s.files, s.filters, s.bookmarks, s.stream,
                                      .offersDevices = true, .offerBookmark = false},
                                     look, m.log, toLog(send), toFiles(send),
                                     toBookmarks(send));
  });
  StatusLine::draw(s, {.devices = true, .files = false}, look);
  return result;
}
```

### 4.5 Desktop wiring

```cpp
int32_t run(const Options& options) {
  // Once for the whole app.
  auto window = ui::Window::create({.title = "Integrated Viewer", .width = 1600, .height = 1000});
  platform::SocketTransport transport(AdbLocator::serverPort());
  platform::ProcessServerLauncher launcher(AdbLocator::find(options.adb, ...), ADB_START_PATIENCE);
  auto loop = platform::ProgramLoop::make();  // the device loop, with its pools
  device::AdbDeviceService devices((*loop)->router(), transport, launcher, {});
  scrcpy::MirrorHub hub((*loop)->router(), readServer());
  platform::DiskKvBackend backend(SettingsFolder::of("default"));
  kvstorage::Store store = kvstorage::Store::open(backend);

  // Scrcpy, as in apps/scrcpy-desktop. Each mirror joins the hub.
  MirrorService mirror(hub, sink, wake);
  scrcpy::Runtime scrcpyRuntime(MirrorState{}, mirrorEffects, {mirrorSource}, wake);
  // Terminal, as in apps/terminal-desktop.
  terminal::Runtime terminalRuntime(QuickSettings::read(&store), terminalEffects, {terminalSource}, wake);
  // Logcat, as in apps/logcat-desktop, with no file picker.
  logcat::Runtime logcatRuntime(logcat::AppSettings::read(&store), logcatEffects, {engineSource, streamSource}, wake);
  // The menu bar, and the shell with its page.
  MenuBarSource barSource(devices, wake);
  MenuBarRuntime bar(ForkStart::bar(ticket) + saved theme, barEffects, {barSource}, wake);
  IntegratedRuntime shell(IntegratedState{}, noEffects, {}, wake);
  // After the last feature joins the router, so that the loop stops first.
  const auto running = (*loop)->start();

  ScrcpyLink scrcpyLink(scrcpyRuntime);
  TerminalLink terminalLink(terminalRuntime);
  LogcatLink logcatLink(logcatRuntime);
  std::array<FeatureLink*, WIDGET_MAX> links{&scrcpyLink, &terminalLink, &logcatLink};
  MenuBarEffects barEffects(links, &devices, &store);  // StopLinks, RetryDevices, KeepTheme

  const auto draw = [&] {
    scrcpyRuntime.step(); terminalRuntime.step(); logcatRuntime.step();
    bar.step(); shell.step();
    HandOver::run(bar.state(), links, bar.dispatcher());
    autoStart.run(bar.state(), links, bar.dispatcher(), now());
    look.theme = MenuBarView::themeOf(bar.state().theme, window->systemPrefersDark());
    ShellView::draw(shell.state(), look, shell.dispatcher(), {
      .bar        = [&] { MenuBarView::draw({bar.state()}, look, bar.dispatcher()); },
      .integrated = [&] { IntegratedView::draw(look, memory, {
          .scrcpy   = [&] { scrcpyView.draw(scrcpyRuntime.state(), look, scrcpyRuntime.dispatcher()); },
          .terminal = [&] { terminalView.draw(terminalRuntime.state(), look, terminalRuntime.dispatcher()); },
          .logcat   = [&] { after = LogcatWidgetView::draw(logcatRuntime.state(), look,
                                                           logcatMemory, logcatRuntime.dispatcher()); },
        }); },
      .logcat     = [&] { AppView::fill(...); },
    });
    ChangeDeviceDialog::draw(bar.state(), CHANGE_QUESTION, look, bar.dispatcher());
  };
  while (window->frame(draw)) {
    store.tick(now());
    scheduleNextFrame(after, store);  // as apps/logcat-desktop does
  }
  store.flush();
}
```

The web app holds the same parts in a `WebApp` class, as `apps/scrcpy-web` and `apps/logcat-web` do, with the browser's transport, video and file store.

## 5. Tests

This section lists what the automatic tests check.

- `MenuBarUpdate`: a pick with no active widget sets the device; a pick with an active widget opens the dialog; **Yes** stops the active widgets and sets the device; **No** changes nothing; the pending device that goes away closes the dialog; the chosen device that goes away stays while a widget is active. With exactly one ready device and none chosen, the bar chooses it; with two, it does not; a second device does not change the choice.
- The hand-over, with fake links: it sends `DeviceChosen` only to a widget that is not active, that has the device ready, and that has another device; it sends nothing in the next frame; it sends `LinksChanged` only on a change.
- `LogcatWidgetView`, driven by mouse and key events: the menu of a right-click has **Copy** only; Ctrl+C or Cmd+C copies; the quick filter applies after a pause in typing.
- The logcat widget, driven by mouse events: with one filter of the list applied, the widget shows the chip, and a click on it gives `filtersPressed`. The stream does not stop.
- The standalone views draw as before: their pictures in a hidden window do not change.
- Each app draws its states in a hidden window, as the standalone apps do with `--screenshot`.
- `ShellView`, driven by mouse events: a press on a rail button gives its index and does not change the page; a title that is too wide still gives one item.
- `RailButtons`: a Lucide name gives that icon; an unknown or empty name, or a different case, gives the `circle-help` icon.
- `BrowserNav`, under Node with the real `NavButtons.js`: the list follows the site's calls, in order; a change wakes the page; a press runs that button's function only; a press of a removed button does nothing; a function that throws does not leave the page; a wrong spec throws a `TypeError`; `parse` skips a record that is not whole.
