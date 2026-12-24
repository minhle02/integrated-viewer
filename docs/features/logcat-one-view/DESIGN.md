# Logcat in one view: design

This document describes how the design meets [INTENT.md](INTENT.md). The words standalone app, integrated app, logcat view, device bar and feature have the meanings that INTENT.md gives.

## 1. Summary

This section gives the main idea of the design.

`logcat::AppView` is already the one view class of the logcat viewer. Both apps draw it. The two looks come from `AppViewOffers`, which lets the logcat top bar draw a device drop-down and a theme drop-down, or **New window** in their place. This design removes those choices. The top bar gets one layout.

The device bar, its dialog and its state move out of the integrated modules into new modules of their own, `device-bar/app` and `device-bar/ui`. The parts of the apps that join the device bar to the features move to `apps/common`. Then the standalone app is built as the integrated app is: a device bar runtime, the logcat runtime, a link between them, and the hand-over rule. The integrated app adds the rail, the pages and two more features.

| As is | To be |
|---|---|
| The logcat top bar has two layouts. `AppViewOffers::devices` and `themeChoice` choose between them. | One layout. The top bar has no device drop-down and no theme drop-down. `AppViewOffers` keeps two flags: `devices` and `newWindow`. |
| The device bar, the dialog of a change of device, and their state are in `integrated/app` and `integrated/ui`. | They are in the new modules `device-bar/app` and `device-bar/ui`, namespace `iv::devicebar`. Both apps use them. |
| The standalone app chooses its device with the drop-down of `StreamControls`. The drop-down is locked during a stream. | The device bar chooses the device. The hand-over gives it to the logcat runtime. A pick during a stream opens the dialog. |
| The standalone app keeps its theme in `TopBarMemory::theme`. | The theme is in the state of the device bar, in both apps. `ThemePicked` gives the command `KeepTheme`. |
| `IntegratedState` holds the page and all the state of the device bar. | `IntegratedState` holds the page only. The device bar has a runtime of its own in both apps. |
| `WidgetLink`, `LogcatLink`, `HandOver`, `IntegratedEffects` and `ForkStart` are in `apps/integrated-common`. | `FeatureLink` (the new name of `WidgetLink`), `LogcatLink`, `HandOver`, `DeviceBarEffects` (the new name of `IntegratedEffects`) and `ForkStart` are in `apps/common`. |
| The standalone apps cannot open a window. | They give their host a function that opens a window. They read `--fork` on the desktop and `#fork=` on the web. |

### 1.1 Philosophy

This subsection lists the principles that the design follows.

- One logcat view, with one layout, for every app.
- The app puts bars around the view. The view does not know the app.
- One place chooses the device: the device bar.
- The device bar knows links, not features.
- One device bar for all apps: the same state, the same dialog, the same hand-over.
- An app forks into a window of itself.
- Remove an option before you add one.

### 1.2 Decisions

This subsection lists the choices that the design makes, and why.

| Question | Choice | Why |
|---|---|---|
| Keep two layouts, and add **New window** to the standalone layout? | No. One layout. | With two layouts, each change of the top bar needs two checks. |
| Where do the device bar and its dialog go? | Into the new modules `device-bar/app` and `device-bar/ui`. | Both apps use them. The standalone app must not use the integrated modules. |
| Where is the device that waits for **Yes**? | In `DeviceBarState::pending`, as now in the integrated app. Not in `StreamState`. | One state machine for the dialog. The logcat app does not learn about the device bar. |
| How does the device bar know that a feature is active? | `DeviceBarState::active`, a `LinkSet` that `HandOver` sends, as now. | The device bar knows only links by number. |
| Where does the device bar get the devices? | From `DeviceBarSource`, on the app's `DeviceService`, beside the `StreamSource` of logcat. | The integrated app does this now. The device bar does not read the state of a feature. |
| The text of the dialog | The app gives it. The standalone app: **Changing device will stop the logcat. Are you sure?** The integrated app keeps its text. | Only the app knows which features it has. |
| What does **Yes** do? | `StopLinks{active}`. When the stream has stopped, the hand-over gives the new device to the logcat runtime. Logcat does not start again. | The integrated app does this now. `LogcatLink::lost` is always false. |
| An app with no `DeviceService` | The device bar shows the theme only. `AppViewOffers::devices` is false. | The web pages without adb and with a remote engine. |
| When is **New window** shown? | When `AppViewOffers::devices` and `AppViewOffers::newWindow` are both true. An app sets `newWindow` when its host can open a window. | No stream, no fork. The captures of a remote engine are on its host. |
| Who sends `DeviceChosen` to the logcat runtime? | `LogcatLink::choose`, from the hand-over. The stream controls have no chooser any more. `StreamJoinWanted` still chooses the device of a fork. | One place chooses. |
| The page of the integrated app | `IntegratedState` keeps `Page page` and `PagePicked` only. | The device bar's state leaves it. The page stays a state, because a fork and a picture start on a page. |
| Who draws the device bar in the integrated app? | The app, through a new `Pages::bar` function that `ShellView` calls above the page. | The shell keeps knowing pages, not devices. |
| The window around the standalone view | `apps::LogcatWindow::draw`: one full window with the device bar, `AppView::fill` under it, then the dialog. Both standalone apps call it. | The desktop and the web draw the same frame. |
| The name `WidgetLink` | `FeatureLink`. | The standalone app has no widgets. |
| The fork ticket, the captures and the join | No change. | Each app forks into itself. Both windows of a fork use one captures folder: the folder beside the program, or the origin of the page. |
| `--screenshot` of the standalone app | It keeps its words. The theme of the picture goes into the start state of the device bar. | The pictures show the device bar too. |
| Ctrl+F (⌘F) | No change: the logcat top bar takes it. | It belongs to the search field of the view. |

## 2. High-level design

This section shows how the data moves between the main parts.

### 2.1 Blocks

```mermaid
flowchart TB
  subgraph SA["window of iv_logcat_desktop / logcat.html"]
    SL["frame loop"]
    SB["device bar runtime<br/>DeviceBarState"]
    SR["logcat runtime<br/>AppState"]
    SH["HandOver + LogcatLink"]
    SW["LogcatWindow<br/>DeviceBarView, AppView::fill,<br/>ChangeDeviceDialog"]
  end
  subgraph IA["window of iv_integrated_desktop / integrated.html"]
    IL["frame loop"]
    IB["device bar runtime<br/>DeviceBarState"]
    IS["shell runtime<br/>IntegratedState: page"]
    IR["logcat, scrcpy and<br/>terminal runtimes"]
    IH["HandOver + three links"]
    IV["ShellView: rail, Pages::bar,<br/>page; ChangeDeviceDialog"]
  end
  DS["DeviceService"]
  SL --> SB & SR
  SL --> SH --> SR
  SH -- "LinksChanged" --> SB
  SL --> SW
  DS -- "DeviceBarSource" --> SB
  DS -- "StreamSource" --> SR
  IL --> IB & IS & IR
  IL --> IH --> IR
  IH -- "LinksChanged" --> IB
  IL --> IV
  DS -- "DeviceBarSource" --> IB
```

The two windows have the same parts. The integrated window adds the shell runtime, the rail, the pages and two more features.

### 2.2 A frame of the standalone app

```mermaid
sequenceDiagram
  participant FL as frame loop
  participant B as device bar runtime
  participant L as logcat runtime
  participant H as HandOver
  participant W as LogcatWindow
  FL->>B: step
  FL->>L: step
  FL->>H: run(B.state, [LogcatLink])
  H->>L: DeviceChosen{bar.chosen}<br/>(only when not active and another device)
  H->>B: LinksChanged{active}<br/>(only when it changed)
  FL->>W: draw(B.state, L.state)
  W->>W: DeviceBarView, AppView::fill, ChangeDeviceDialog
```

### 2.3 A change of device during a stream

```mermaid
sequenceDiagram
  actor User
  participant V as DeviceBarView
  participant D as ChangeDeviceDialog
  participant B as device bar runtime
  participant E as DeviceBarEffects
  participant LL as LogcatLink
  participant L as logcat runtime
  participant H as HandOver
  User->>V: picks device B (stream of A runs)
  V->>B: DevicePicked{B}
  Note over B: active has logcat:<br/>pending = B
  D-->>User: Changing device will stop the logcat.<br/>Are you sure? From A to B.
  User->>D: Yes
  D->>B: ChangeConfirmed
  Note over B: chosen = B, pending = none
  B->>E: StopLinks{active}
  E->>LL: stop()
  LL->>L: StreamStopPressed
  Note over L: the stream stops,<br/>the log stays shown
  H->>B: LinksChanged{none}
  H->>L: DeviceChosen{B}
  Note over L: chosen = B.<br/>Start streams from B.
```

### 2.4 New window in the standalone app

```mermaid
sequenceDiagram
  actor User
  participant L as logcat runtime (source)
  participant H as DesktopHost / WebHost
  participant F as fork window start-up
  participant B as device bar runtime (fork)
  participant FL as logcat runtime (fork)
  User->>L: New window
  L->>H: OpenWindow{ticket}
  H->>F: iv_logcat_desktop --adb ... --fork text<br/>(web: logcat.html#fork=text)
  F->>F: ForkStart::read(text)
  F->>B: start state: ForkStart::bar(ticket)<br/>chosen = serial of the ticket
  F->>FL: ForkStart::check: ForkArrived or ForkFailed
  Note over FL: as in the logcat fork design, 2.3 and 2.4
```

The join, the copy and the capture lock are those of the [logcat fork design](../logcat-fork/DESIGN.md). Nothing in them changes.

## 3. Low-level design

This section shows the classes and the modules.

### 3.1 Modules

```mermaid
flowchart LR
  subgraph new
    DA["device-bar/app<br/>DeviceBarState, Msg, Cmd,<br/>DeviceBarUpdate, DeviceBarSource"]
    DU["device-bar/ui<br/>DeviceBarView, ChangeDeviceDialog"]
  end
  subgraph changed
    IA["integrated/app<br/>IntegratedState: page"]
    IU["integrated/ui<br/>ShellView, Rail, IntegratedView"]
    LU["logcat/ui<br/>TopBar, StreamControls, AppView"]
    AC["apps/common<br/>+ FeatureLink, LogcatLink, HandOver,<br/>DeviceBarEffects, ForkStart, LogcatWindow"]
    AI["apps/integrated-common<br/>ScrcpyLink, TerminalLink,<br/>AutoStart, RailButtons"]
  end
  UK["ui-kit"]
  LA["logcat/app"]
  P["ports"]
  DA --> P
  DU --> DA & UK
  IU --> IA & UK
  LU --> LA & UK
  AC --> DA & DU & LA & LU
  AI --> AC & IA & IU
  SD["apps/logcat-desktop<br/>apps/logcat-web"] --> AC
  ID["apps/integrated-desktop<br/>apps/integrated-web"] --> AI
```

- `device-bar/app` knows devices and links by number. It does not know a feature.
- `integrated/ui` does not use `device-bar/ui`. The app draws the device bar in `Pages::bar`.
- `logcat/ui` does not know the device bar.

### 3.2 Classes

```mermaid
classDiagram
  class DeviceBarState {
    vector~Device~ devices
    optional~Error~ devicesError
    optional~string~ chosen
    optional~string~ pending
    LinkSet active
    optional~string~ theme
  }
  class DeviceBarUpdate {
    +apply(state, msg)$ Step
    +canChange(state)$ bool
    +isReady(state, serial)$ bool
  }
  class DeviceBarSource {
    +poll(dispatch)
  }
  class DeviceBarView {
    +draw(input, look, dispatch)$
    +themeOf(name, systemPrefersDark)$ ThemeId
  }
  class ChangeDeviceDialog {
    +draw(state, question, look, dispatch)$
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
  class LogcatLink
  class ScrcpyLink
  class TerminalLink
  class HandOver {
    +run(bar, links, dispatch)$
  }
  class DeviceBarEffects {
    +run(cmd, dispatch)
  }
  class ForkStart {
    +read(text)$ optional~ForkTicket~
    +bar(ticket)$ DeviceBarState
    +check(ticket, captures, pool, post, logcat)$
  }
  class LogcatWindow {
    +draw(bar, logcat, look, memory, dispatches)$ AppViewResult
  }
  class AppViewOffers {
    bool devices
    bool newWindow
  }
  class AppView {
    +fill(state, look, memory, dispatch)$ AppViewResult
  }
  class IntegratedState {
    Page page
  }
  class ShellView {
    +draw(state, look, dispatch, pages, buttons)$
  }
  class Pages {
    function bar
    function integrated
    function logcat
  }
  DeviceBarUpdate ..> DeviceBarState
  DeviceBarSource ..> DeviceBarUpdate : DevicesChanged
  DeviceBarView ..> DeviceBarState
  ChangeDeviceDialog ..> DeviceBarState
  FeatureLink <|.. LogcatLink
  FeatureLink <|.. ScrcpyLink
  FeatureLink <|.. TerminalLink
  HandOver --> FeatureLink
  DeviceBarEffects --> FeatureLink
  LogcatWindow ..> DeviceBarView
  LogcatWindow ..> AppView
  LogcatWindow ..> ChangeDeviceDialog
  AppView ..> AppViewOffers
  ShellView ..> Pages
  ShellView ..> IntegratedState
```

### 3.3 Changes to the logcat view

- `DeviceControls` goes. `AppViewOffers` becomes `{bool devices; bool newWindow;}`.
- `TopBar` draws its three groups only. It loses `themeGroup`, `TopBarMemory::theme` and `TopBarInput::themeChoice`. The second group is drawn when `devices` is true.
- `StreamControls` loses `chooser`, `labelOf` and `noteOf`. It draws **Start**, **Stop** or **Retry** and the pause button in the first row. It draws **New window** in the second row when `newWindow` is true.
- `AppView::draw`, the form over the whole window, goes. `LogcatWindow` opens the window. `AppView::fill` stays.
- The UI kit gets `ui::FullWindow::begin` and `end`: a window over the main viewport, with no padding, no border and no decoration. `ShellView` and `LogcatWindow` use it. It replaces the copies in `AppView::draw` and in `ShellView`.
- `StatusLine` and `LogView` take `devices` as a `bool`, as they do now through `DEVICE_CONTROLS_NONE`.
- `StreamState::chosen`, `DeviceChosen` and the choice of the only ready device in `StreamUpdate` stay. The hand-over and the fork use them. The logcat widget also uses them.

### 3.4 Changes to the integrated app

- `IntegratedState` keeps `page`. `IntegratedMsg` keeps `PagePicked`. `IntegratedUpdate` gives no commands.
- The rest of the old `IntegratedState`, `IntegratedMsg`, `IntegratedCmd` and `IntegratedUpdate` moves to `DeviceBarState`, `DeviceBarMsg`, `DeviceBarCmd` and `DeviceBarUpdate`. `WidgetsChanged` becomes `LinksChanged`, and `StopWidgets` becomes `StopLinks`.
- `Widget` and `WIDGET_MAX` stay in `integrated/app`: they give the order of the three links and the bits of `LinkSet`. `WidgetSet` becomes `devicebar::LinkSet`.
- `ShellView` calls `Pages::bar` where it now calls `DeviceBar::draw`. It does not draw the dialog: the app draws `ChangeDeviceDialog` after `ShellView::draw`. `ShellView::themeOf` moves to `DeviceBarView::themeOf`.
- `AutoStart` reads `DeviceBarState::active` in place of `IntegratedState::active`.
- `ForkStart::shell` goes. The integrated app starts its shell runtime with `PAGE_LOGCAT` when it has a ticket, and its device bar runtime with `ForkStart::bar(ticket)`.

### 3.5 Changes to the standalone apps

- Each standalone app makes a `DeviceBarSource`, a `DeviceBarEffects` with one link, `LogcatLink`, and a runtime of `DeviceBarUpdate`. With no `DeviceService`, it makes no source and no link, and the device bar shows the theme only.
- Each frame: step the device bar runtime, step the logcat runtime, run `HandOver`, then draw `LogcatWindow`.
- The theme comes from `DeviceBarState::theme`. At the start, `apps::ThemeSettings::read` gives it. `DeviceBarEffects` writes it on `KeepTheme`.
- `iv_logcat_desktop` gets the option `--fork TEXT`. Its `DesktopHost` gets an open-window function that starts the program again with `ProcessStarter`, with the same `--adb`.
- `logcat.html` reads `#fork=` with `BrowserWindow::takeFragment`. With `LocalWiring` and a streamer, its `WebHost` gets an open-window function that calls `BrowserWindow::openPage`. With `RemoteWiring`, or with no streamer, it gets none.
- `AppViewOffers::newWindow` is true when the host has an open-window function.

## 4. Pseudocode

This section shows the main interfaces.

### 4.1 The device bar

```cpp
// In device-bar/app, namespace iv::devicebar.
constexpr size_t MAX_LINKS = 8U;
using LinkSet = std::bitset<MAX_LINKS>;  // one bit for each link, in the app's order

struct DeviceBarState {
  std::vector<ports::Device> devices;
  std::optional<base::Error> devicesError;  // why they cannot be known
  std::optional<std::string> chosen;        // what the bar shows
  std::optional<std::string> pending;       // the dialog is open for it
  LinkSet active;                           // as HandOver last told it
  std::optional<std::string> theme;         // a theme name; empty: the system's
};

// From the view: DevicePicked{serial}, ChangeConfirmed, ChangeCancelled,
// DevicesRetryPressed, ThemePicked{name}.
// From the source: DevicesChanged{snapshot}. From HandOver: LinksChanged{active}.
using DeviceBarMsg = std::variant<DevicePicked, ChangeConfirmed, ChangeCancelled,
                                  DevicesRetryPressed, ThemePicked,
                                  DevicesChanged, LinksChanged>;
// StopLinks{LinkSet which}, RetryDevices, KeepTheme{name}.
using DeviceBarCmd = std::variant<StopLinks, RetryDevices, KeepTheme>;

// The rules of today's IntegratedUpdate, unchanged:
//  - a pick of a ready device: chosen at once if no link is active, else pending.
//  - ChangeConfirmed: chosen = pending, and StopLinks{active}.
//  - DevicesChanged: drops a pending device that is not ready; drops a chosen
//    device that is gone while no link is active; chooses the only ready device.
Step<DeviceBarState, DeviceBarCmd> DeviceBarUpdate::apply(DeviceBarState, const DeviceBarMsg&);
```

### 4.2 The views of the device bar

```cpp
// In device-bar/ui.
struct DeviceBarInput {
  const DeviceBarState& state;
  bool devices = true;  // false: the theme drop-down only
};

class DeviceBarView {
 public:
  // A toolbar the width of the current area: "Device", the drop-down, Retry
  // and the reason when adb cannot be reached, and the theme at the right end.
  static void draw(const DeviceBarInput& in, const ui::Look& look,
                   const mvu::Dispatch<DeviceBarMsg>& send);
  static ui::ThemeId themeOf(const std::optional<std::string>& name,
                             bool systemPrefersDark);
};

class ChangeDeviceDialog {
 public:
  // Open while state.pending has a device. i_question is the app's text, such
  // as "Changing device will stop the logcat. Are you sure?".
  static void draw(const DeviceBarState& state, std::string_view question,
                   const ui::Look& look, const mvu::Dispatch<DeviceBarMsg>& send);
};
```

### 4.3 The logcat top bar

```cpp
// In logcat/ui.
struct AppViewOffers {
  bool devices = false;    // Start, Stop or Retry, and pause
  bool newWindow = false;  // New window under them, if devices
};

std::optional<double> TopBar::draw(const TopBarInput& in, ...) {
  ui::Toolbar::begin("top", look, 2U);
  fileGroup(in, look, out);                    // Open files; Save under it
  if (in.devices) {
    ui::Toolbar::divider(look, 2U);
    if (StreamControls::draw({in.stream, in.following, in.newWindow, in.canFork},
                             look, out.stream)) {
      out.app.send(NewWindowPressed{});
    }
  }
  ui::Toolbar::divider(look, 2U);
  const auto pause = filterGroup(ImGui::GetContentRegionAvail().x - ui::SPACING_8,
                                 in, look, memory, out);
  ui::Toolbar::end();
  return pause;
}
```

### 4.4 The window of the standalone app

```cpp
// In apps/common. Both standalone apps call it once a frame.
struct LogcatWindowInput {
  const devicebar::DeviceBarState& bar;
  const logcat::AppState& logcat;
  bool devices = false;
};

logcat::AppViewResult LogcatWindow::draw(const LogcatWindowInput& in, const ui::Look& look,
                                         logcat::AppViewMemory& memory,
                                         const mvu::Dispatch<devicebar::DeviceBarMsg>& bar,
                                         const mvu::Dispatch<logcat::AppMsg>& logcat) {
  ui::FullWindow::begin("logcat");  // over the main viewport, no padding
  devicebar::DeviceBarView::draw({in.bar, in.devices}, look, bar);
  const auto result = logcat::AppView::fill(in.logcat, look, memory, logcat);
  ui::FullWindow::end();
  devicebar::ChangeDeviceDialog::draw(
      in.bar, "Changing device will stop the logcat. Are you sure?", look, bar);
  return result;
}

// The frame of iv_logcat_desktop. logcat.html does the same in WebApp::tick.
const auto draw = [&] {
  barRuntime.step();
  logcatRuntime.step();
  if (logcatLink) {
    apps::HandOver::run(barRuntime.state(), links, barRuntime.dispatcher());
  }
  const ui::ThemeId theme = devicebar::DeviceBarView::themeOf(
      barRuntime.state().theme, screen.systemPrefersDark());
  ui::Theme::apply(theme);
  after = apps::LogcatWindow::draw({barRuntime.state(), logcatRuntime.state(), devices != nullptr},
                                   {theme, *fonts}, memory,
                                   barRuntime.dispatcher(), logcatRuntime.dispatcher());
};
```

### 4.5 The fork start

```cpp
// In apps/common.
class ForkStart {
 public:
  static std::optional<logcat::ForkTicket> read(std::string_view text);
  // The device bar of a fork window: the device of the ticket, kept until the
  // first list of devices says whether it is ready.
  static devicebar::DeviceBarState bar(const std::optional<logcat::ForkTicket>& ticket);
  static void check(const logcat::ForkTicket& ticket, ports::TempFileStore& captures,
                    ports::Executor& pool, const WindowTask::Post& post,
                    const mvu::Dispatch<logcat::AppMsg>& logcat);
};
```

## 5. Tests

This section lists what the automatic tests check.

- `DeviceBarUpdate`: the tests of today's `IntegratedUpdate` for the device bar, with `LinkSet` in place of `WidgetSet`. A pick with no active link chooses at once. A pick with an active link opens the dialog. **Yes** chooses and stops the active links. **No** changes nothing. A pending device that goes away closes the dialog.
- `IntegratedUpdate`: `PagePicked` sets the page, and nothing else is in it.
- `HandOver` with one `LogcatLink`: after **Yes**, the logcat runtime gets the new device only when its stream has stopped. It never gets `StreamStartPressed`.
- `ChangeDeviceDialog`, driven: it shows the question that the app gives, and **From A to B.** Esc and a click outside send `ChangeCancelled`.
- `DeviceBarView`, driven: with `devices` false it draws the theme drop-down only.
- `TopBar` and `StreamControls`, driven: no device drop-down and no theme drop-down. **New window** shows only when `devices` and `newWindow` are true, and is off when `canFork` is false.
- `LogcatWindow`, driven, in the standalone form: a pick of a device during a stream opens the dialog, **Yes** stops the stream, and **Start** then streams from the new device.
- `ForkStart::bar`: a ticket gives its serial as the chosen device. No ticket gives an empty state.
- The options of `iv_logcat_desktop`: `--fork TEXT` is read, with and without `--adb`.
- Each standalone app draws its window with `--screenshot`, with the device bar. The pictures of the integrated Logcat page do not change.

The by-hand checks for this feature go into [development.md](../../development.md), under the standalone app: a change of device during a stream, **No**, a fork while streaming, a fork after **Stop**, and on the web, a page with a remote engine, which shows the theme only.
