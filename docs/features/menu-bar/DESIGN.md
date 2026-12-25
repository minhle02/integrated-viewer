# Menu bar: design

This document describes how the design meets [INTENT.md](INTENT.md). The words menu bar, group, device group, look group, View panel, title, integrator, layout and mirror have the meanings that INTENT.md gives.

## 1. Summary

This section gives the main idea of the design.

The device bar modules become the menu bar modules, with new names and the same rules for the devices and the theme. The view of the bar gets three new parts: the title, which the app gives at the start; the inline prefixes; and the **View** button, which opens a panel that the page draws. The bar does not know what a page puts in the panel. The page sends what the user picks in the panel to its own runtime.

The Integrated page puts its layouts in the panel. The layout is in the state of the shell, with a pending layout for the dialog, as the device bar has a pending device. A layout is a row of a fixed table: the widget of each place of one grid. The apps make two mirrors at the start, with all their parts, and give each one a link. The second mirror is drawn only when the layout has it.

| As is | To be |
|---|---|
| `modules/device-bar`, namespace `iv::devicebar`: `DeviceBarState`, `DeviceBarUpdate`, `DeviceBarView`, and more. `apps::DeviceBarEffects`. | `modules/menu-bar`, namespace `iv::menubar`: `MenuBarState`, `MenuBarUpdate`, `MenuBarView`, and more. `apps::MenuBarEffects`. The rules do not change. |
| The bar draws the word **Device**, a drop-down with a phone icon, and a theme drop-down with a palette icon at the right end. | The bar draws the title at the left end. At the right end: the device drop-down with **Device:** in it, a divider, **View**, and the theme drop-down with **Theme:** in it. No icons. |
| There is no title. The window and the tab are named **Integrated Viewer**. | `--title` on the desktop, and `window.ivRemote.title` or `window.ivTitle` on the web, give the title. The window and the tab are named `<title> — Integrated Viewer`. |
| `Pages::bar` is a `std::function<void()>`. | `Pages::bar` gets the page that shows. The app gives the bar the `ViewPanel` of that page. |
| `IntegratedState` holds the page. `IntegratedCmd` is `NoCmd`. | `IntegratedState` also holds the layout, the pending layout, and the active widgets. `IntegratedCmd` has `StopWidgets` and `KeepLayout`. |
| `IntegratedView` draws the scrcpy widget at the top, and the terminal and the logcat widget under it. | `IntegratedView` draws the widgets of a `LayoutGrid`: one at the top, and under it two side by side or one with all the width. |
| Each app has one mirror: one sink, one `MirrorService`, one runtime, one screen and one link. | Each integrated app has two mirrors. Each mirror is one `DesktopMirror` or `WebMirror`, which holds all its parts, its plugin panel included. |
| `BrowserVideo.js` has one decoder and one canvas for the page. | It has one decoder and one canvas for each `BrowserVideo`. |
| `AutoStart` watches a fixed set of widgets. | `AutoStart::watch` changes the set when the layout changes. A widget that comes into the set waits and starts, as at the start of the app. |

### 1.1 Philosophy

This subsection lists the principles that the design follows.

- The bar holds the controls of the window. The page owns what is in its View panel.
- Each input goes to the runtime of the part that owns it.
- One rule for each kind of change: a change that stops something asks first.
- A layout is data: a row of one table.
- One mirror is one set of parts. Two mirrors are two sets.
- The title is input from the integrator. The app does not keep it and does not change it.
- Rename in a step of its own, before a change of behavior.

### 1.2 Decisions

This subsection lists the choices that the design makes, and why.

| Question | Choice | Why |
|---|---|---|
| Rename the device bar modules? | Yes: `device-bar` becomes `menu-bar`, `devicebar` becomes `menubar`, `DeviceBar…` becomes `MenuBar…`. `ChangeDeviceDialog`, `DevicePicked` and the other names about devices stay. | The bar is not only for devices any more. The names of the device rules still say what they do. |
| Where is the title kept? | Nowhere in a state. The app reads it at the start and gives it to `MenuBarView` in `MenuBarInput::title`, each frame. | It does not change while the app runs. No message changes it. |
| How is the title drawn? | `ui::SelectableText` with three new fields: `oneLine`, `strong` and `mark`. `oneLine` draws a field of one line, no wider than `width`, which scrolls while the user drags. `strong` uses Inter SemiBold at the size of the text. `mark` takes the color of a mark of the theme: `MARK_COLOR_BLUE`. | The kit has select, copy and the menu with **Copy** in `SelectableText`. A mark has one lightness in each theme and is readable on the bar. The accent of Graphite is grey. |
| A title that does not fit | The field is 360 points at most. A tooltip shows all of it when the text is wider than the field. | The intent. A cut with "…" would break the selection. |
| Where does the web read the title? | `platform::PageTitle::read()`: `window.ivRemote.title` if it is a string, else `window.ivTitle` if it is a string, else none. | One place for both pages. A page with a remote engine has `ivRemote` already. |
| The name of the window and the tab | `apps::WindowTitle::of(title, appName)`: `<title> — <appName>`, or `appName`. Both give it to `WindowSettings::title`. On the web, SDL sets `document.title` from it. | One rule, with a unit test. |
| The title of a fork window | The desktop apps add `--title <title>` to the words of the new process. On the web, the new tab is the same page, and the site's script sets the title again. | The ticket of the fork is for the log. It does not get a field for the window. |
| How does the bar know what the View panel shows? | `menubar::ViewPanel`: a function that draws the settings of the page in the open panel and returns true when the user chose, and the tooltip of an empty panel. `MenuBarInput::view` points to the panel of the page that shows, or is null. | The bar opens and closes the panel. The page draws it, and its function holds the dispatch of the page's runtime. |
| Which page gives which panel? | The Integrated page: `LayoutPicker::draw`. The Logcat page: no function, with the tooltip **The Logcat page has no view settings**. The standalone app: `view` is null, so there is no **View** button. | The intent. |
| How does the shell tell the app which page shows? | `Pages::bar` becomes `std::function<void(Page)>`. | `integrated/ui` stays free of `menu-bar/ui`. The app has the panels. |
| How is the right end placed? | `MenuBarView` measures the width of the device group, the divider, **View** and the theme drop-down, then puts the cursor at the right edge less that width. The title gets the room to the left of it, up to 360 points. | Dear ImGui draws from left to right. The groups are of known widths. |
| The reason when adb cannot be reached | It is in the device group, before the divider. It gets the room that is left after the title and the other controls, and is cut with "…". A tooltip shows all of it. | The groups at the right must not cover the title. |
| The **View** button and its panel | A new kit part, `ui::MenuButton`: a flat button with a chevron that opens a popup under it. The popup has the colors and the corners of the popups of the kit. It calls a function of the caller for its content. | The kit has no such button. A popup of the kit keeps one look. The UI gallery shows it. |
| The inline prefixes | `ui::DropdownSpec::prefix`: drawn in `TEXT_KIND_DIM` before the label, inside the button. `ThemeDropdownSpec::prefix` passes it on. The device and the theme drop-downs have no icon. | One look for both drop-downs. The UI gallery shows the prefix. |
| Where is the layout? | `IntegratedState::layout`, with `pending` for the dialog and `active`, the widgets that start or run. | The shell owns the pages. The layout is a choice of the shell. |
| What is a layout? | A row of `LAYOUTS`: the widget at the top, at the lower left and at the lower right, and its name. `lowerRight` is a `std::optional<Widget>`: with none, the lower left widget has all the width, and there is no side splitter. | All the layouts use one grid. A new layout is a new row. |
| In which order does the View panel show the layouts? | The order of `LAYOUTS`, two cards in a row. The two new layouts come after the two old ones, so the first row does not change. | The intent. A key, not the index, is kept, so the order is free. |
| Do the splitters keep their place across layouts? | Yes. `IntegratedViewMemory` keeps one `topHeight` and one `lowerLeftWidth` (now `terminalWidth`) for all the layouts. A layout with one lower widget does not read or change `lowerLeftWidth`. | The intent. The user sets a splitter once. |
| How does the shell know the active widgets? | The app sends `WidgetsActive{set}` when the active set of the menu bar changes. The links are in the order of `Widget`, so the bits are the same. | The hand-over finds that set already. The shell does not read the bar. |
| What does a pick of a layout do? | It finds the widgets that the new layout does not have and that are active, apart from the logcat widget. None: the layout changes, and `KeepLayout` keeps it. Some: `pending` holds the pick, and the dialog shows. | The intent. The logcat stream goes on in the Logcat page. |
| What does **Yes** do? | It finds those widgets again, gives `StopWidgets{them}` and `KeepLayout`, and changes the layout at once. | The stopped mirror is not drawn any more. Its service stops it in the background. |
| Who draws the dialog? | `integrated::ChangeLayoutDialog`, with the question that `apps::LayoutQuestion` makes from the widgets that stop. A mirror is named as the View panel names it, **Mirror 1** or **Mirror 2**, then "on" and its display: `scrcpy::DisplayLabel::ofMirror` gives "HWC display 1 (Display 2)" when the device names the display, else "Display 2". `MirrorParts` uses `DisplayLabel::of` for its drop-down. | The shell does not know displays. |
| Where is the layout kept between runs? | `apps::LayoutSettings`, section `integrated.layout`, key `layout`, version 1. The values are `mirror-terminal-logcat`, `two-mirrors-terminal`, `two-mirrors` and `two-mirrors-logcat`. A value that is not known gives the first layout. | As `ThemeSettings`. A name survives a change of the order of the table. |
| When are the parts of the second mirror made? | At the start, with the first. | The links and their order stay fixed. `MirrorService` has no thread of its own, and the mirror hub does work only while a mirror runs. The sink keeps no picture until it decodes one. |
| Does the second mirror have the plugin panel? | Yes. Each mirror has its own `PanelOverlay`, with all the plugins: its own `PluginHost`, its own Lua state and its own device. The panel of the second mirror keeps its choice in the section `plugins.panel-2`; the first keeps it in `plugins.panel`, as the standalone app does. | The intent: the two mirrors are the same, except for the rules that choose their display. A plugin sends its keys and touches to its own mirror, so it works on the display of that mirror. |
| Two plugin panels in one window | `ExtensionPanel` names its Dear ImGui window `##iv-plugins-<address>`, in place of `##iv-plugins`. | Dear ImGui names a window that is not a child by its name only. With one name, the two panels would draw into one window. |
| Can a mirror have no display? | Yes. `MirrorState::displayId` becomes `std::optional<uint32_t>`. Empty: no display is chosen. The drop-down then says **Choose a display**. | The intent: the second mirror takes none when no display is free. |
| How does a mirror know that a device is new to it? | `MirrorState::displayOf`: the serial of the device that `displayId` is for. A device that goes away clears `chosen` and the list, as now, but keeps `displayId` and `displayOf`. `DeviceChosen` with the serial of `displayOf` keeps the display. Another serial is a new device. | The rule "the same device goes back to its last display" needs to know the last device. |
| What does a new device give? | `MirrorState::takesBuiltIn`. True for the first mirror: display 0 at once, and the built-in display when the list comes and does not have it, as now. False for the second mirror: no display. `SecondDisplay` then gives it one. | The first mirror works as now. |
| When may a list change the display? | Only when the display came by default: `MirrorState::displayKept` is false. A pick by the user, a pick of `SecondDisplay`, and a mirror that ran set it to true. A kept display stays, also when the list does not have it. | A pick stays. A display that is not there yet can come later. |
| Which display does the second mirror take? | `apps::SecondDisplay::run`, after the hand-over: while the second mirror has a list of displays and no display, it sends `DisplayChosen` with the first display of the list that the first mirror does not show. If there is none, it sends nothing. | Two runtimes take part, so the rule is in the app layer. It acts only while no display is chosen, so a pick by the user stays. |
| When can a mirror start? | `MirrorUpdate::canStart(state)`: a display is chosen, and the list is not known yet or has it. **Start** is off otherwise, with the tooltip **Choose a display first** or **This display is not on the device now**. `StartPressed` does nothing then. | A start on a display that the device does not have would fail at the device. Before the list is known, the first mirror starts on display 0, as now. |
| When does `AutoStart` start a mirror? | Only when its link is startable. `FeatureLink::startable()` is true by default. `ScrcpyLink::startable()` is true when a display is chosen and the list is known and has it. | The wait starts the mirror on the display that the rules chose. |
| A display that comes late | While a widget waits and its link is not startable, `AutoStart` calls `FeatureLink::refresh()` every 2 seconds. `ScrcpyLink::refresh()` sends `DisplaysAsked`, which reads the list again and keeps the display. `FeatureLink::refresh()` does nothing by default. | A cluster display can come seconds after the device. The wait already has a time limit. |
| Does a mirror that comes with a layout start by itself? | Yes. `AutoStart::watch` gives each widget that comes into the set a wait, as at the start of the app. The wait ends after 30 seconds. `AutoStart::widgetsOf(layout)` gives the set: the widgets of the layout, apart from the logcat widget. | The user picked a layout with a mirror in it. |
| Two mirrors that start at once | One mirror of the process at a time pushes the server file and starts its server, until the server takes the video channel. The queue of server starts in `MirrorHubUpdate` does this: a second start waits in it. | The server file has one place on the device. A push while the other server reads the file would break that server. |
| Two videos on the web | `BrowserVideo.js` keeps a `Map` from each `BrowserVideo` to its decoder, codec, key state and canvas. Each canvas has the id `iv-video-<n>`: the constructor of `BrowserVideo` takes the lowest number that is free. Each video has its own plugins' canvas, `iv-overlay-<n>`, made after the video's canvas at the first draw. `BrowserOverlay::draw` names the video, and `BrowserOverlayPainter` holds the video of its mirror. `place` and `hide` name their video, and move its plugins' canvas too. A `BrowserVideo` that goes removes both of its canvases. `WebScreen` does not change. The app hides the canvas of a mirror that the page or the layout does not show. | Each mirror has its own decoder and its own place. The first mirror is made first. |
| The threads of the web page | The second mirror adds no thread. The device loop and the decoders run on the main thread, and one `MirrorHub` serves both mirrors. | The pool is fixed before `main()`, so a thread that the page does not need is a waste. |
| The text of the change-device dialog | No change: "Changing device will stop the scrcpy, shell, and logcat. Are you sure?" `StopLinks` stops both mirrors. | The text names the features, and both mirrors are scrcpy. |
| A picture of a layout | The desktop app reads `--layout KEY` with `--screenshot`. The usage text lists the four keys. | A picture of each layout, with no settings. |
| Can a pick of a layout stop the terminal? | Yes, now: **Two mirrors** and **Two mirrors, logcat** do not have it. `stopping` does not change: it finds the terminal as it finds a mirror. `LayoutQuestion` names it **the terminal**, as now. | The terminal has no place to go, as the mirrors. |
| The keys ⌘1 and ⌘2 | No change. The View panel is a popup, so they do nothing while it is open. | `ShellView::pageKeys` already skips them while a popup is open. |

## 2. High-level design

This section shows how the data moves between the main parts.

### 2.1 Blocks

```mermaid
flowchart TB
  subgraph IA["window of iv_integrated_desktop / integrated.html"]
    L["frame loop"]
    B["menu bar runtime<br/>MenuBarState"]
    S["shell runtime<br/>IntegratedState: page, layout,<br/>pending, active"]
    M1["mirror 1<br/>DesktopMirror / WebMirror"]
    M2["mirror 2<br/>DesktopMirror / WebMirror"]
    T["terminal runtime"]
    G["logcat runtime"]
    H["HandOver + four links"]
    SD["SecondDisplay"]
    A["AutoStart"]
    V["ShellView: rail, Pages::bar(page), page"]
    MB["MenuBarView: title, device group,<br/>View + ViewPanel, theme"]
    LP["LayoutPicker"]
    IV["IntegratedView: LayoutGrid"]
    D["ChangeDeviceDialog, ChangeLayoutDialog"]
  end
  L --> B & S & M1 & M2 & T & G
  L --> H --> M1 & M2 & T & G
  H -- "LinksChanged" --> B
  L -- "WidgetsActive" --> S
  L --> SD --> M2
  L --> A --> M1 & M2 & T
  L --> V --> MB --> LP
  LP -- "LayoutPicked" --> S
  V --> IV
  L --> D
```

The standalone app has the menu bar runtime, the logcat runtime and `LogcatWindow`. Its `MenuBarView` gets no `ViewPanel`.

### 2.2 The title at the start

```mermaid
sequenceDiagram
  participant I as integrator
  participant M as main
  participant P as PageTitle (web)
  participant W as WindowTitle
  participant B as MenuBarView
  alt desktop
    I->>M: --title "AAOS-48213"
  else web
    I->>P: window.ivRemote.title or window.ivTitle
    M->>P: read()
  end
  M->>W: of(title, "Integrated Viewer")
  W-->>M: "AAOS-48213 — Integrated Viewer"
  M->>M: WindowSettings::title<br/>(the web: document.title)
  loop each frame
    M->>B: draw({state, devices, title, view})
  end
```

### 2.3 A pick in the View panel

```mermaid
sequenceDiagram
  actor User
  participant MB as MenuBarView
  participant VP as ViewPanel of the Integrated page
  participant LP as LayoutPicker
  participant S as shell runtime
  participant E as ShellEffects
  User->>MB: View
  MB->>MB: open the popup "view-panel"
  MB->>VP: draw(look)
  VP->>LP: draw(layout, look, shell dispatch)
  User->>LP: a click on "Two mirrors, terminal"
  LP->>S: LayoutPicked{LAYOUT_TWO_MIRRORS_TERMINAL}
  LP-->>MB: true
  MB->>MB: close the popup
  Note over S: the logcat widget goes, but it never asks:<br/>layout = two mirrors
  S->>E: KeepLayout
  E->>E: LayoutSettings::write
  Note over S: next frame: the app sees the new layout
  S-->>S: AutoStart::watch(+ mirror 2)
```

### 2.4 Back to one mirror while the second mirror runs

```mermaid
sequenceDiagram
  actor User
  participant LP as LayoutPicker
  participant S as shell runtime
  participant D as ChangeLayoutDialog
  participant E as ShellEffects
  participant L2 as link of mirror 2
  User->>LP: "Mirror, terminal, logcat"
  LP->>S: LayoutPicked{LAYOUT_MIRROR_TERMINAL_LOGCAT}
  Note over S: mirror 2 goes, and it is active:<br/>pending = the pick
  D-->>User: Changing the layout will stop Mirror 2 on<br/>HWC display 1 (Display 2). Are you sure?
  User->>D: Yes
  D->>S: LayoutConfirmed
  Note over S: layout = pending, pending = none
  S->>E: StopWidgets{mirror 2}, KeepLayout
  E->>L2: stop()
  E->>E: LayoutSettings::write
```

### 2.5 The second mirror chooses a free display

```mermaid
sequenceDiagram
  participant H as HandOver
  participant M2 as mirror 2 runtime
  participant SD as SecondDisplay
  participant A as AutoStart
  H->>M2: DeviceChosen{serial}
  Note over M2: no display, and the display list is asked for
  M2-->>M2: DisplaysListed: 0, 2
  SD->>M2: DisplayChosen{2}<br/>(mirror 1 shows 0)
  Note over A: next frame: the link is startable
  A->>M2: StartPressed
  Note over M2,A: With the list 0 only: SecondDisplay sends nothing, and the link<br/>is not startable. AutoStart refreshes every 2 s: a display that<br/>comes is taken. Else the wait ends after 30 s, and the user<br/>picks a display, then presses Start.
```

### 2.6 The same device comes back, and its display comes late

```mermaid
sequenceDiagram
  participant D as device
  participant M as a mirror runtime
  participant A as AutoStart
  Note over M: mirror on display 2 of S, then the device goes
  M-->>M: MirrorStopped with an error, chosen = none,<br/>displayId = 2, displayOf = S, displayKept
  D-->>M: S is ready again
  Note over M: HandOver: DeviceChosen{S} = displayOf:<br/>displayId stays 2
  M-->>M: DisplaysListed: 0 (no 2 yet)
  Note over A: the link is not startable
  loop every 2 s, while the wait lasts
    A->>M: refresh(): DisplaysAsked
    M-->>M: DisplaysListed
  end
  M-->>M: DisplaysListed: 0, 2
  A->>M: StartPressed (startable now)
```

If display 2 does not come within 30 seconds, the wait ends. **Start** stays off, and the user picks another display.

## 3. Low-level design

This section shows the classes and the modules.

### 3.1 Modules

```mermaid
flowchart LR
  subgraph renamed
    MA["menu-bar/app<br/>MenuBarState, Msg, Cmd,<br/>MenuBarUpdate, MenuBarSource"]
    MU["menu-bar/ui<br/>MenuBarView, ViewPanel,<br/>ChangeDeviceDialog"]
  end
  subgraph changed
    IA["integrated/app<br/>IntegratedState: page, layout,<br/>LAYOUTS"]
    IU["integrated/ui<br/>ShellView, IntegratedView,<br/>LayoutPicker, ChangeLayoutDialog"]
    UK["ui-kit<br/>SelectableText, Dropdown,<br/>ThemeDropdown, + MenuButton"]
    PL["platform<br/>PageTitle, BrowserVideo"]
    AC["apps/common<br/>MenuBarEffects, WindowTitle,<br/>FeatureLink, LogcatWindow"]
    AI["apps/integrated-common<br/>ShellEffects, LayoutSettings,<br/>SecondDisplay, AutoStart, ScrcpyLink"]
  end
  MU --> MA & UK
  IU --> IA & UK
  AC --> MA & MU
  AI --> AC & IA & IU
  ID["apps/integrated-desktop: DesktopMirror<br/>apps/integrated-web: WebMirror"] --> AI & PL
  SA["apps/logcat-desktop<br/>apps/logcat-web"] --> AC & PL
```

- `menu-bar/ui` does not know a page or a layout. It knows a `ViewPanel`.
- `integrated/ui` does not use `menu-bar/ui`. The app joins them in `Pages::bar`.
- `integrated/app` does not use `menu-bar/app`. Its `WidgetSet` has a bit for each `Widget`.

### 3.2 Classes

```mermaid
classDiagram
  class MenuBarInput {
    const MenuBarState& state
    bool devices
    string_view title
    const ViewPanel* view
  }
  class ViewPanel {
    +draw(look) bool
    string_view offReason
  }
  class MenuBarView {
    +draw(input, look, dispatch)$
    +themeOf(name, systemPrefersDark)$ ThemeId
  }
  class IntegratedState {
    Page page
    Layout layout
    optional~Layout~ pending
    WidgetSet active
  }
  class LayoutGrid {
    Widget top
    Widget lowerLeft
    optional~Widget~ lowerRight
    string_view name
    string_view key
  }
  class IntegratedUpdate {
    +apply(state, msg)$ Step
    +widgetsOf(layout)$ WidgetSet
    +stopping(state, layout)$ WidgetSet
  }
  class LayoutPicker {
    +draw(layout, look, dispatch)$ bool
  }
  class ChangeLayoutDialog {
    +draw(state, question, look, dispatch)$
  }
  class IntegratedView {
    +draw(look, memory, grid, widgets)$
  }
  class ShellEffects {
    +run(cmd, dispatch)
  }
  class SecondDisplay {
    +run(first, second, dispatch)$
  }
  class AutoStart {
    +watch(widgets, now)
    +run(state, links, bar, now)
  }
  class FeatureLink {
    <<interface>>
    +active() bool
    +startable() bool
    +refresh()
    +start()
    +stop()
  }
  class ScrcpyLink {
    +ScrcpyLink(runtime)
    +startable() bool
    +refresh()
  }
  class DesktopMirror {
    PictureSlot slot
    unique_ptr~OpenH264Sink~ sink
    MirrorService service
    ExecInbox inbox
    MirrorEffects effects
    MirrorSource source
    Runtime~MirrorUpdate~ runtime
    DesktopScreen screen
    PanelOverlay overlay
    ScrcpyWidgetView view
  }
  class WebMirror {
    unique_ptr~BrowserVideo~ video
    MirrorService service
    Runtime~MirrorUpdate~ runtime
    WebScreen screen
    PanelOverlay overlay
    ScrcpyWidgetView view
  }
  MenuBarView ..> MenuBarInput
  MenuBarInput --> ViewPanel
  LayoutPicker ..> IntegratedState
  IntegratedUpdate ..> LayoutGrid
  ShellEffects ..> FeatureLink
  ScrcpyLink --|> FeatureLink
  AutoStart ..> FeatureLink
  SecondDisplay ..> DesktopMirror
  SecondDisplay ..> WebMirror
```

### 3.3 The widgets and the links

| `Widget` | Link | In the layouts | Started by itself |
|---|---|---|---|
| `WIDGET_SCRCPY` | `ScrcpyLink` of mirror 1 | all | yes |
| `WIDGET_TERMINAL` | `TerminalLink` | **Mirror, terminal, logcat**, **Two mirrors, terminal** | yes |
| `WIDGET_LOGCAT` | `LogcatLink` | **Mirror, terminal, logcat**, **Two mirrors, logcat** | no |
| `WIDGET_SCRCPY_2` | `ScrcpyLink` of mirror 2 | **Two mirrors, terminal**, **Two mirrors**, **Two mirrors, logcat** | yes |

`WIDGET_MAX` becomes 4. `menubar::MAX_LINKS` is 8, so the set of links still fits.

### 3.4 Changes to existing parts

- `ShellView`: `Pages::bar` is `std::function<void(Page)>`. It is called with `i_state.page`.
- `IntegratedView::draw` takes a `const LayoutGrid&` and a `std::array<std::function<void()>, WIDGET_MAX>`. The child area of each widget is named after the widget: `scrcpy`, `terminal`, `logcat`, `scrcpy-2`, so that each keeps what Dear ImGui keeps for it. With no `lowerRight`, the lower left widget has all the width under the top splitter, and the side splitter is not drawn. `IntegratedViewMemory::terminalWidth` becomes `lowerLeftWidth`: it is the share of the lower left widget in each layout, not only of the terminal.
- `LayoutPicker` draws two cards in a row. A card with no lower right widget draws one lower block with all the width.
- `AlignPicker`, `AutoStart::widgetsOf` and the hide of the web canvases use `IntegratedUpdate::widgetsOf`, so they need no change. `AlignPicker` shows two rows in each layout with the second mirror.
- `LogcatWindow::draw` takes the title, and gives `MenuBarView` no `ViewPanel`.
- `ui::MenuButton` is new.
- `scrcpy::DisplayLabel` is new and public: the words of `MirrorParts::label`, and the name of the display of a mirror.
- `scrcpy::MirrorHubUpdate`: the push and the start of the server of each mirror take turns in the process, in the queue `starts`. Each mirror has its own `MirrorService`, which joins the one `MirrorHub` of the program.
- `platform::BrowserVideo` takes its number in its constructor. `place` and `hide` name their video.
- `platform::BrowserOverlay::draw` takes the video. Each video has its own plugins' canvas. `BrowserOverlayPainter` takes the video of its mirror; with none, it draws nothing.
- `plugin::PanelSettings` reads and writes a section that the caller names, `SECTION` by default. `SECOND_SECTION` is `plugins.panel-2`. `scrcpy::PanelOverlay` takes the section.
- `plugin::ExtensionPanel` gives each panel a window name of its own.
- `scrcpy::MirrorState::displayId` is optional. `displayOf`, `displayKept` and `takesBuiltIn` are new. `MirrorMsg` gets `DisplaysAsked`. `MirrorParts` shows **Choose a display**, and turns **Start** off when `MirrorUpdate::canStart` is false, with the reason. `MirrorUpdate::displaySize` reads it only while there is video, so it has one then. The plugins do not read it.
- `ui::SelectableTextSpec` gets `oneLine`, `strong` and `mark`. `ui::DropdownSpec` and `ui::ThemeDropdownSpec` get `prefix`. `ThemeDropdown` loses its icon.
- `IvRemote.ts` gets `title?: string`. A new declaration gives `Window` the field `ivTitle?: string`. The integrator guides say how to set the title.
- The desktop apps read `--title TEXT`. Their usage text says so. The options of the integrated desktop app move from `Main.cpp` to `IntegratedOptions`, so that a test can read them.
- `ui::TextSpec` gets `width`: one line no wider than it. The reason when adb cannot be reached uses it.
- The docs of the integrated view, the logcat fork, the logcat in one view and the themes get the new names of the classes.

## 4. Pseudocode

This section gives the main interfaces as short sketches.

### 4.1 The menu bar

```cpp
namespace iv::menubar {

// What a page puts in the View panel.
struct ViewPanel {
  // Draws the settings of the page in the open panel, and sends what the user
  // does to the page's own runtime. True: the user chose, and the panel
  // closes. Empty: the page has no view settings, and View is off.
  std::function<bool(const ui::Look&)> draw;
  // The tooltip of View when draw is empty.
  std::string_view offReason;
};

struct MenuBarInput {
  const MenuBarState& state;
  // Without a way to the devices, the bar has no device group.
  bool devices = true;
  // At the left end. Empty: none.
  std::string_view title;
  // The panel of the page that shows. Null: the app has no View button.
  const ViewPanel* view = nullptr;
};

// The bar across the top of the current area: the title at the left end; at
// the right end the device group, a divider, View and the theme drop-down.
class MenuBarView {
 public:
  static void draw(const MenuBarInput& i_input, const ui::Look& i_look,
                   const mvu::Dispatch<MenuBarMsg>& i_dispatch);
  static ui::ThemeId themeOf(const std::optional<std::string>& i_name,
                             bool i_systemPrefersDark);
};

}  // namespace iv::menubar
```

```cpp
void MenuBarView::draw(input, look, dispatch) {
  ui::Toolbar::begin("menu-bar", look);
  const float right = widthOfRightEnd(input, look);  // devices, divider, View, theme
  const float room = available() - right - ui::SPACING_16;
  if (!input.title.empty()) {
    ui::SelectableText::draw({.id = "title", .text = input.title,
                              .width = std::min(TITLE_WIDEST, room),
                              .oneLine = true, .strong = true,
                              .mark = ui::MARK_COLOR_BLUE}, look);
  }
  moveToRightEnd(right);
  if (input.devices) {
    deviceGroup(input.state, look, dispatch);          // "Device:" inside
    ui::Toolbar::divider(look);
  }
  if (input.view != nullptr) {
    viewButton(*input.view, look);                     // opens "view-panel"
  }
  themeControl(input.state, look, dispatch);           // "Theme:" inside
  ui::Toolbar::end();
}

void viewButton(const ViewPanel& panel, const ui::Look& look) {
  const bool off = !panel.draw;
  ui::MenuButton::draw({.id = "view", .label = "View", .disabled = off,
                        .tooltip = off ? panel.offReason : std::string_view{}},
                       look, [&] { return panel.draw(look); });
}
```

```cpp
namespace iv::ui {

struct MenuButtonSpec {
  const char* id = "menu";
  std::string_view label = {};
  bool disabled = false;
  std::string_view tooltip = {};
};

// A flat button with a chevron, as a menu of a bar has it. A click opens a
// popup under it, by its right edge, in the colors of a popup. A click outside
// or Esc closes it.
class MenuButton {
 public:
  // i_content draws what is in the popup, each frame while it is open. When it
  // returns true, the popup closes. Whether the popup is open after this frame.
  static bool draw(const MenuButtonSpec& i_spec, const Look& i_look,
                   const std::function<bool()>& i_content);
};

}  // namespace iv::ui
```

### 4.2 The layouts

```cpp
namespace iv::integrated {

enum Widget : uint8_t {
  WIDGET_SCRCPY = 0,
  WIDGET_TERMINAL,
  WIDGET_LOGCAT,
  WIDGET_SCRCPY_2,  // the second mirror
  WIDGET_MAX,
};
using WidgetSet = std::bitset<WIDGET_MAX>;

enum Layout : uint8_t {
  LAYOUT_MIRROR_TERMINAL_LOGCAT = 0,
  LAYOUT_TWO_MIRRORS_TERMINAL,
  LAYOUT_TWO_MIRRORS,
  LAYOUT_TWO_MIRRORS_LOGCAT,
  LAYOUT_MAX,
};

// One widget across the top. Under it, two side by side, or the lower left
// one with all the width when there is no lower right one.
struct LayoutGrid {
  Widget top;
  Widget lowerLeft;
  std::optional<Widget> lowerRight;
  std::string_view name;  // as the View panel shows it
  std::string_view key;   // as the settings keep it
};

inline constexpr std::array<LayoutGrid, LAYOUT_MAX> LAYOUTS = {{
    {WIDGET_SCRCPY, WIDGET_TERMINAL, WIDGET_LOGCAT,
     "Mirror, terminal, logcat", "mirror-terminal-logcat"},
    {WIDGET_SCRCPY, WIDGET_TERMINAL, WIDGET_SCRCPY_2,
     "Two mirrors, terminal", "two-mirrors-terminal"},
    {WIDGET_SCRCPY, WIDGET_SCRCPY_2, std::nullopt,
     "Two mirrors", "two-mirrors"},
    {WIDGET_SCRCPY, WIDGET_SCRCPY_2, WIDGET_LOGCAT,
     "Two mirrors, logcat", "two-mirrors-logcat"},
}};

struct IntegratedState {
  Page page = PAGE_INTEGRATED;
  Layout layout = LAYOUT_MIRROR_TERMINAL_LOGCAT;
  std::optional<Layout> pending;  // the dialog asks about it
  WidgetSet active;               // as the app last told it
};

// Messages.
struct PagePicked { Page page; };
struct LayoutPicked { Layout layout; };   // from the View panel
struct LayoutConfirmed {};
struct LayoutCancelled {};
struct WidgetsActive { WidgetSet active; };  // from the app

// Commands.
struct StopWidgets { WidgetSet which; };
struct KeepLayout { Layout layout; };

}  // namespace iv::integrated
```

```cpp
WidgetSet IntegratedUpdate::widgetsOf(const Layout i_layout) {
  const LayoutGrid& grid = LAYOUTS[i_layout];
  WidgetSet widgets = WidgetSet().set(grid.top).set(grid.lowerLeft);
  if (grid.lowerRight) widgets.set(*grid.lowerRight);
  return widgets;
}

// What a change to i_layout stops: what it takes away and is active. The
// stream of the logcat widget goes on in the Logcat page.
WidgetSet IntegratedUpdate::stopping(const State& i_state, const Layout i_layout) {
  WidgetSet gone = widgetsOf(i_state.layout) & ~widgetsOf(i_layout);
  gone.reset(WIDGET_LOGCAT);
  return gone & i_state.active;
}

// apply
on(LayoutPicked picked) {
  if (picked.layout == state.layout) return;
  if (stopping(state, picked.layout).none()) {
    state.layout = picked.layout;
    out(KeepLayout{state.layout});
  } else {
    state.pending = picked.layout;
  }
}
on(LayoutConfirmed) {
  if (!state.pending) return;
  const WidgetSet stop = stopping(state, *state.pending);
  state.layout = *std::exchange(state.pending, std::nullopt);
  if (stop.any()) out(StopWidgets{stop});
  out(KeepLayout{state.layout});
}
on(LayoutCancelled) { state.pending.reset(); }
on(WidgetsActive changed) { state.active = changed.active; }
```

```cpp
// The section "Integrated layout" of the View panel: a picture of each layout,
// with the one now marked. True when the user picked one.
bool LayoutPicker::draw(const Layout i_layout, const ui::Look& i_look,
                        const mvu::Dispatch<IntegratedMsg>& i_dispatch) {
  ui::Text::draw({.text = "Integrated layout", .kind = ui::TEXT_KIND_HEADER}, i_look);
  bool picked = false;
  for (size_t index = 0; index < LAYOUT_MAX; ++index) {
    // A small grid: a block for each widget, with its icon and its name, and
    // under it the name of the layout, with a check if it is the one now.
    if (card(LAYOUTS[index], index == i_layout, i_look)) {
      i_dispatch.send(LayoutPicked{static_cast<Layout>(index)});
      picked = true;
    }
    // Two cards in a row.
    if (index % 2 == 0) {
      ImGui::SameLine(0.0F, ui::SPACING_8);
    } else {
      ImGui::Dummy({0.0F, ui::SPACING_8 - ImGui::GetStyle().ItemSpacing.y});
    }
  }
  return picked;
}
```

### 4.3 The frame of the integrated app

```cpp
const std::array<menubar::ViewPanel, PAGE_MAX> panels{{
    {.draw = [&](const ui::Look& i_look) {
       return LayoutPicker::draw(shell.state().layout, i_look, shell.dispatcher());
     }},
    {.offReason = "The Logcat page has no view settings"},
}};
const Pages pages{
    .bar = [&](const Page i_page) {
      menubar::MenuBarView::draw(
          {bar.state(), true, title, &panels[i_page]}, look, bar.dispatcher());
    },
    .integrated = [&] {
      IntegratedView::draw(look, memory, LAYOUTS[shell.state().layout], widgets);
    },
    .logcat = [&] { pageAfter = logcat::AppView::fill(...); }};

draw = [&] {
  first.runtime.step(); second.runtime.step(); terminal.step(); logcat.step();
  bar.step(); shell.step();
  apps::HandOver::run(bar.state(), links, bar.dispatcher());
  // The links are in the order of Widget, so the bits are the same.
  const WidgetSet active(bar.state().active.to_ulong());
  if (active != shell.state().active) {
    shell.dispatch(WidgetsActive{active});  // taken at the next step
  }
  if (shell.state().layout != watched) {
    watched = shell.state().layout;
    // The mirrors and the terminal start by themselves; the logcat widget
    // does not.
    autoStart.watch(AutoStart::widgetsOf(watched), Clock::now());
  }
  secondDisplay.run(first.runtime.state(), second.runtime.state(),
                    second.runtime.dispatcher());
  autoStart.run(bar.state(), links, bar.dispatcher(), Clock::now());
  ShellView::draw(shell.state(), look, shell.dispatcher(), pages);
  menubar::ChangeDeviceDialog::draw(bar.state(), CHANGE_QUESTION, look, bar.dispatcher());
  // LayoutQuestion::of(stopping(state, *pending), first state, second state)
  ChangeLayoutDialog::draw(shell.state(), question, look, shell.dispatcher());
};
```

### 4.4 The second display and the start

```cpp
// Gives the second mirror a display that the first mirror does not show,
// while the second mirror has none. With no such display, it gives none.
class SecondDisplay {
 public:
  static void run(const scrcpy::MirrorState& i_first,
                  const scrcpy::MirrorState& i_second,
                  const mvu::Dispatch<scrcpy::MirrorMsg>& i_dispatch) {
    if (i_second.displayId || i_second.displays.empty()) return;
    for (const scrcpy::Display& display : i_second.displays) {
      if (display.id != i_first.displayId) {
        i_dispatch.send(scrcpy::DisplayChosen{display.id});
        return;
      }
    }
  }
};

// MirrorState
// The logical id of the display picked. Empty: none.
std::optional<uint32_t> displayId = 0U;
// The device that displayId is for. The same device again keeps the display.
std::optional<std::string> displayOf;
// The display was picked, by the user or by the app, or a mirror ran on it:
// a list does not change it. False: it came by default.
bool displayKept = false;
// A new device gives display 0, and a list without it gives the built-in
// display. False: a new device gives no display.
bool takesBuiltIn = true;

// The second mirror starts with
scrcpy::MirrorState{.displayId = std::nullopt, .takesBuiltIn = false};

// MirrorUpdate
deviceChosen(serial) {
  if (state.displayOf != serial) {             // a new device
    state.displayId = state.takesBuiltIn ? std::optional(0U) : std::nullopt;
    state.displayOf = serial;
    state.displayKept = false;
  }
  askForDisplays(state);                        // keeps the display now
}
displaysListed(list) {
  state.displays = list;
  if (!state.displayKept && state.takesBuiltIn && !has(list, state.displayId)) {
    state.displayId = list.front().id;          // the built-in display
  }
}
displaysAsked() { askForDisplays(state); }      // from refresh()
bool MirrorUpdate::canStart(const State& i_state) {
  return i_state.displayId &&
         (i_state.displays.empty() || has(i_state.displays, *i_state.displayId));
}

// FeatureLink
// Whether a start now would start as the app means it. AutoStart waits until
// it is true. True by default.
virtual bool startable() const { return true; }

// ScrcpyLink, for the second mirror
bool ScrcpyLink::startable() const {
  const scrcpy::MirrorState& state = m_runtime.state();
  return !state.displays.empty() && scrcpy::MirrorUpdate::canStart(state);
}
void ScrcpyLink::refresh() { m_runtime.dispatch(scrcpy::DisplaysAsked{}); }

// FeatureLink
// Asks the feature again for what it needs to start. AutoStart calls it every
// 2 seconds while the feature waits and is not startable. Nothing by default.
virtual void refresh() {}

// AutoStart
// The widgets that this watches from now on. Each one that comes into the set
// waits for i_patience from i_now, as at the start of the app. Each one that
// leaves it stops waiting.
void AutoStart::watch(LinkSet i_widgets, Clock::time_point i_now);
```

### 4.5 The title

```cpp
namespace iv::platform {
// The title that the site gives the page, for the menu bar and the tab. Web
// only, main thread only.
class PageTitle {
 public:
  // window.ivRemote.title if it is a string, else window.ivTitle if it is a
  // string. Empty: neither.
  static std::optional<std::string> read();
};
}  // namespace iv::platform

namespace iv::apps {
class WindowTitle {
 public:
  // "<title> — <app>", or "<app>" with no title or an empty one.
  static std::string of(const std::optional<std::string>& i_title,
                        std::string_view i_app);
};
}  // namespace iv::apps
```

```ts
// IvRemote.ts
export interface IvRemote {
  // ...
  /** Shown at the left of the menu bar and in the title of the tab. */
  title?: string;
}

declare global {
  interface Window {
    ivRemote?: IvRemote;
    /** The title of a page with no remote engine. */
    ivTitle?: string;
  }
}
```

## 5. Tests

This section lists what the automatic tests check.

- `MenuBarUpdate`: the tests of `DeviceBarUpdate`, with the new names.
- `IntegratedUpdate`:
  - A pick of a layout that stops nothing changes the layout and gives `KeepLayout`.
  - A pick that takes away an active mirror sets `pending` and gives nothing. **Yes** changes the layout and gives `StopWidgets` with that mirror and `KeepLayout`. **No** changes nothing.
  - A pick that takes away the logcat widget while its stream runs changes the layout at once.
  - A pick of **Two mirrors** while the terminal runs sets `pending`. **Yes** gives `StopWidgets` with the terminal.
  - `widgetsOf` gives the widgets of each of the four layouts. **Two mirrors** has two.
  - A pick of the layout now does nothing. `WidgetsActive` sets `active`.
- `LayoutQuestion`: a mirror is named "Mirror 1" or "Mirror 2", then "on" and its display, with the name that the device gives the display if there is one. With no display: "Mirror 2" alone. More than one widget: "A, B and C".
- `BrowserVideo` (web): each video has its own canvas, named in the order that the videos are made. A video that goes removes its canvas, and a new one takes the free number. A reset of one does not close the decoder of the other.
- `BrowserOverlay` (web): each video has its own plugins' canvas, named as its video, that takes the place of that video and hides with it. A video that goes removes its plugins' canvas.
- `ExtensionPanel`: two panels draw in their own windows, and a key of each goes to the device of that panel.
- `PanelSettings`: the second section keeps a choice of its own.
- `LayoutSettings`: each of the four keys gives its layout. A key that is not known, or no store, gives the first layout. A write then a read gives the same layout.
- `MirrorUpdate`:
  - A new device gives display 0 with `takesBuiltIn`, and none without it. A list without display 0 gives the built-in display with `takesBuiltIn`, and nothing without it.
  - A device that goes away and comes back keeps its display, also when the first list does not have it. Another device does not.
  - A display that the user picked stays when a list comes.
  - `canStart` is false with no display, and with a list that does not have the display. `StartPressed` then does nothing. Before any list, display 0 can start, as now.
  - `DisplaysAsked` reads the list again and keeps the display.
- `SecondDisplay`: with displays 0 and 2, and the first mirror on 0, it sends `DisplayChosen{2}`. With display 0 only, it sends nothing. With a display chosen, also the first mirror's, it sends nothing.
- `ScrcpyLink`: `startable` only with a list that has the display. `refresh` sends `DisplaysAsked`.
- `AutoStart`: a link that is not startable gets `refresh` every 2 seconds while it waits, and none after the wait.
- `AutoStart`: `widgetsOf` gives the widgets of a layout without the logcat widget. `watch` with a new widget starts it when its device is ready and its link is startable, within the patience. A widget that leaves the set does not start. A link that is not startable waits.
- `WindowTitle`: with and without a title, and with an empty one.
- `PageTitle` (web): `ivRemote.title` comes before `ivTitle`. A value that is not a string gives none.
- `MenuBarView`, driven:
  - With a title, the title is at the left, and a drag selects a part of it that ⌘C copies.
  - The device group, the divider, **View** and the theme drop-down end at the right edge.
  - With no `ViewPanel`, there is no **View**. With a `ViewPanel` with no function, **View** is off. With a function, a click opens the panel, and a return of true closes it.
- `ui::MenuButton`, driven: a click opens the popup, a click outside and Esc close it, and a return of true closes it. Off, a click does nothing, and the tooltip shows.
- `LayoutPicker` and `ChangeLayoutDialog`, driven: the cards are in two rows of two, in the order of `LAYOUTS`. A click on each picture sends `LayoutPicked` with its layout. The dialog shows the question, and **Yes**, **No** and Esc send their messages.
- `IntegratedView`: each layout draws the child areas of its widgets, and no other. In **Two mirrors**, the area of the second mirror has the full width of the window, and the side splitter is not there. The share of the lower left widget stays when the layout goes to **Two mirrors** and back.
- The options of both desktop apps: `--title TEXT` is read, with the other options.
- The options of the integrated desktop app: `--layout KEY` takes each of the four keys.
- Each app draws its window with `--screenshot`, with and without `--title`. The integrated app also draws each layout. These are checked by hand: the integrated app reaches adb.

The by-hand checks for this feature go into [development.md](../../development.md), under the integrated view and the standalone app: the title and its copy, a long title, each layout with a car that has two displays, the dialog on the way back, the layout kept between runs, and on the web, both titles and two mirrors at the same time.
