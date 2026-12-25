# Logcat fork: design

This document describes how the design meets [INTENT.md](INTENT.md). The words page, rail, expand, fork, source window, fork window, source capture and join have the meanings that INTENT.md gives.

## 1. Summary

This section gives the main idea of the design.

The integrated app gets a small **shell**: the rail, the menu bar and the page shown. The logcat widget and the Logcat page are two views of **one** logcat runtime, so a switch of page is only a change of what the frame draws.

A fork sends no message between windows. The source window starts the fork window with a **fork ticket**: the serial, the path of the source capture and the quick filter, as text. Everything else happens in the fork window:

1. It asks the captures store whether the source capture is still written. A lock that the writer holds tells it.
2. If not, it opens the source capture as a file.
3. If so, it starts its own stream, with `logcat -T 1` as always. When the first line comes, its capture writer looks for that line in the source capture, byte for byte. It copies the source capture up to that line, then writes its own stream after it.

| As is | To be |
|---|---|
| The integrated window has no rail. Its logcat widget is for a quick look only. | A rail switches between the Integrated page and the Logcat page, the full logcat viewer. |
| The widget clears the filter list and does not write it. | The widget and the Logcat page share one logcat runtime: one log, one quick filter, one filter list. The widget shows a chip when filters are on. |
| `AppView` has its own device drop-down, theme choice and **Open files**. | `AppView` takes `AppViewOffers`. It has no device drop-down and no theme choice: the menu bar above it has them, in both apps (see [Logcat in one view](../logcat-one-view/DESIGN.md)). |
| A stream always starts an empty capture. | A stream can **join** a source capture: its capture starts with a copy of the source capture, up to the first line of the stream. |
| Nothing tells whether a capture is still written, except on the web. | `TempFileStore::isWritten` tells it, from a lock that the capture's writer holds. |
| An app cannot open a window of itself. | `Host::openWindow` opens one with a fork ticket: a new process on the desktop, a new tab on the web. |

### 1.1 Philosophy

This subsection lists the principles that the design follows.

- One runtime for each feature in a window. Views of it may be many.
- A page is a view. A switch of page changes no state of a feature.
- The shell knows pages, not features.
- No messages between windows. The fork ticket is the only thing passed.
- The source window does nothing for a fork.
- The capture writer joins the logs. The engine does not know about joins.
- The join compares bytes. It does not parse log lines.
- One piece of logcat knowledge only: the divider lines that start with `--------- `.
- A lost line is worse than a duplicate line. When unsure, keep both.
- Every port has a desktop and a web version, and a fake for tests.
- The logcat module owns what a fork carries. The app owns how a window starts.

### 1.2 Decisions

This subsection lists the choices that the design makes, and why.

| Question | Choice | Why |
|---|---|---|
| Two runtimes on one engine, or one runtime with two views? | One runtime, two views. | The engine has one set of layers. Two runtimes would fight over them, or would filter again at each switch. |
| Where does the menu bar go? | Into the shell, above both pages. | Both pages use the chosen device. The Logcat page then needs no device drop-down. |
| How does a widget ask for a page? | It says so in its result, such as `LogcatWidgetResult::fullViewPressed`. The app sends `PagePicked` to the shell. | The widget does not know the shell, and the shell does not know logcat. |
| Who builds the fork ticket? | The logcat update, from its own state: `NewWindowPressed` gives the command `OpenWindow{ticket}`. | The logcat app knows the serial, the capture and the quick filter. |
| How does the fork window start? | `Host::openWindow(ticket)`. The desktop starts a process with `--fork <text>`. The web opens `integrated.html#fork=<text>` with `window.open`. | The way to make a window belongs to the platform. |
| When does the web open the tab? | In the frame of the click, before any copy. | A browser allows a pop-up only for a short time after a click. The fork window does the slow work. |
| How does the fork window know that the source still streams? | `TempFileStore::isWritten(file)`. The web tries `createSyncAccessHandle` on it: the writer's handle makes that fail. The desktop takes an OS lock on the capture with `flock` (POSIX) or `LockFileEx` (Windows). | Checked in Chrome: a second tab cannot get a sync access handle while another tab writes, but it can read the file with `getFile()`. |
| Where does the desktop lock go? | On the capture file itself, while its `TempFile` lives. On Windows, on one byte far past the end of the file. | No second file in the captures folder. A lock past the end does not stop readers. |
| Where does the new stream start? | `logcat -T 1`, as every stream. | A start by time depends on the device's clock and needs log parsing. |
| How is the join found? | The first line of the new stream that is not a divider (a line that starts with `--------- `, such as `--------- beginning of main` or `--------- switch to main`). The writer looks for it, from the end of the source capture, as whole bytes at the start of a line. | The source window streams the same device, so its capture has that line, or will soon. |
| How long does the writer wait for it? | Up to 2 s, looking again every 50 ms. Then it copies all whole lines of the source capture. | The source writes every 100 ms, so 2 s is plenty. A gap is possible only after that, and the status line says so. |
| What if the device is not ready in the fork window? | It opens the source capture as a file, and the status line says why. | The user still gets the log. |
| How does the fork window read the source capture? | Through the store of the captures, as a file of `VOLUME_ID_CAPTURES`. | Both windows use one captures folder: the same folder on the desktop, the same origin on the web. |
| What does the copy do to the engine? | Nothing new. The copy is written to the capture as a stream writes, so the engine follows it as it grows. | Rows show while the copy goes on. |
| A web page that reloads with `#fork=` | The app removes the fork from the address with `history.replaceState` once it has read it. | A reload must not fork again. |
| The theme choice | In the menu bar, not on the Logcat page. | The menu bar has the theme control for the whole window. |
| Keys ⌘1 and ⌘2 | The shell takes them before the pages. | One way for all pages, also those that come later. A browser can keep Ctrl+1 and Ctrl+2 for its own tabs: on the web the rail is the sure way. |

## 2. High-level design

This section shows how the data moves between the main parts.

### 2.1 Blocks

```mermaid
flowchart TB
  subgraph Window["one window of iv_integrated_desktop / iv_integrated_web"]
    Loop["frame loop"]
    Shell["shell runtime<br/>IntegratedState: page, menu bar"]
    SV["ShellView: rail, menu bar, page"]
    IR["integrated runtime<br/>IntegratedState"]
    LR["logcat runtime<br/>AppState"]
    SR["scrcpy runtime"]
    TR["terminal runtime"]
    IV["IntegratedPage<br/>(three widgets)"]
    AV["AppView<br/>(Logcat page)"]
  end
  subgraph Capture["logcat/capture"]
    CS["CaptureService"]
    IT["IngestUpdate + Join"]
  end
  Store["TempFileStore<br/>captures"]
  WS["Host::openWindow"]
  Loop --> Shell & IR & LR & SR & TR
  Loop --> SV
  SV --> IV & AV
  IV -- "LogcatWidgetView" --> LR
  AV --> LR
  LR -- "StartStream{serial, join}" --> CS
  CS --> IT
  IT -- "reads source, writes own capture" --> Store
  LR -- "OpenWindow{ticket}" --> WS
  WS -. "--fork / #fork=" .-> Window
```

### 2.2 Switch the page

```mermaid
sequenceDiagram
  actor User
  participant Rail as ShellView (rail)
  participant Shell as shell runtime
  participant FL as frame loop
  participant LR as logcat runtime
  User->>Rail: clicks Logcat (or ⌘2)
  Rail->>Shell: PagePicked{PAGE_LOGCAT}
  FL->>Shell: step
  Note over Shell: page = PAGE_LOGCAT
  FL->>LR: step (as every frame)
  FL->>Rail: draw: AppView(LR.state)
  Note over LR: no message, nothing read again
```

**Full view** in the widget is the same: `LogcatWidgetView` returns `fullViewPressed`, and the app sends `PagePicked{PAGE_LOGCAT}`. A click on the filters chip returns `filtersPressed`: the app also shows the tab of the filter list.

### 2.3 Fork while the source streams

```mermaid
sequenceDiagram
  actor User
  participant A as source window<br/>logcat runtime
  participant H as Host (source)
  participant B as fork window<br/>start-up
  participant BS as fork window<br/>TempFileStore
  participant BL as fork window<br/>logcat runtime
  participant CS as CaptureService<br/>+ IngestUpdate
  participant D as device
  User->>A: New window
  A->>H: OpenWindow{ticket}
  H->>B: new process --fork text<br/>(web: window.open #fork=text)
  Note over A: goes on streaming,<br/>does nothing else
  B->>B: ForkTicket::decode(text)
  B->>BS: isWritten(source)
  BS-->>B: true
  B->>BL: page = Logcat, quick filter,<br/>ForkArrived{ticket, streaming}
  Note over BL: join = source,<br/>wait for the device in the list
  BL->>CS: StartStream{serial, ticket, join = source}
  CS->>D: logcat -v threadtime -T 1
  D-->>CS: first lines
  Note over CS: first line that is not a divider = L
  loop every 50 ms, up to 2 s
    CS->>BS: read the end of the source
    Note over CS: look for L at a line start
  end
  CS->>BS: copy source [0, offset of L) into own capture
  CS->>BS: append L and the lines held since
  CS-->>BL: StreamChanged{RUNNING, JOINING},<br/>then StreamChanged{RUNNING, JOINED}
  D-->>CS: more lines, written as always
```

### 2.4 Fork after the source stopped

```mermaid
sequenceDiagram
  participant B as fork window start-up
  participant BS as TempFileStore
  participant BL as logcat runtime
  B->>BS: isWritten(source)
  BS-->>B: false
  B->>BL: ForkArrived{ticket, streaming = false}
  BL->>BL: FilesChosen{source}, FilesOpenPressed
  Note over BL: the capture opens as a file.<br/>No stream starts.
```

### 2.5 The join, inside the capture writer

```mermaid
flowchart TB
  A["stream opened (-T 1)"] --> B["hold lines in memory"]
  B --> C{"first line that is<br/>not a divider?"}
  C -- "not yet" --> B
  C -- "L" --> D{"L at a line start<br/>in the source?"}
  D -- "yes, at offset k" --> E["copy source [0, k)"]
  D -- "no" --> F{"2 s gone?"}
  F -- "no, wait 50 ms" --> D
  F -- "yes" --> G["copy all whole lines of the source<br/>gap = true"]
  E & G --> H["write the held lines"]
  H --> I["stream as always"]
```

The copy goes in pieces of 1 MB. After each piece, the writer reports that the capture grew, as it does for streamed lines. So the engine shows rows while the copy goes on.

The copy is always made whole, also when the user presses **Stop** before or during it, and also when the device cannot be opened. The copy is the log that the user asked for. Only the wait for the device's first line ends early: the copy then has all whole lines of the source capture, and nothing follows it.

The writer looks for L from the end of the source, because the source's newest lines are there. It looks only at what it has not read yet, plus the length of L, at each try. The source may still grow while the writer copies. The copy ends at the offset of L, so later lines of the source are not copied: the new stream has them.

## 3. Low-level design

This section shows the classes and the modules.

### 3.1 Modules

```mermaid
flowchart LR
  subgraph new or changed
    IA["integrated/app<br/>+ Page, PagePicked"]
    IU["integrated/ui<br/>+ ShellView, Rail"]
    UK["ui-kit<br/>+ RailItem"]
    LA["logcat/app<br/>+ ForkTicket, NewWindowPressed, ForkArrived"]
    LU["logcat/ui<br/>AppViewOffers, widget chip and buttons"]
    LC["logcat/capture<br/>+ Join"]
    P["ports<br/>TempFileStore::isWritten"]
    PL["platform<br/>locks, ProcessStarter, BrowserWindow"]
    AC["apps/common<br/>+ ForkStart"]
  end
  AD["apps/integrated-desktop<br/>apps/logcat-desktop"]
  AW["apps/integrated-web<br/>apps/logcat-web"]
  IU --> IA
  LU --> LA
  LA --> P
  LC --> P
  PL --> P
  AD & AW --> AC & IU & LU & LC & PL
```

- `integrated/app` and `integrated/ui` still do not know the features. The shell knows pages by number only.
- `ForkTicket` is in `logcat/app`, because it holds logcat things: the capture and the quick filter.
- The apps know how to start a window. The rest does not. The integrated apps and the logcat apps each fork into themselves (see [Logcat in one view](../logcat-one-view/DESIGN.md)).

### 3.2 Classes

```mermaid
classDiagram
  class IntegratedState {
    Page page
  }
  class IntegratedUpdate {
    +apply(state, msg) Step
  }
  class ShellView {
    +draw(state, look, dispatch, pages, buttons)
  }
  class Rail {
    +draw(page, look, dispatch)
  }
  class RailItem {
    +draw(spec, look)$ bool
  }
  class ForkTicket {
    string serial
    string capture
    Predicate quick
    +encode() string
    +decode(text)$ optional~ForkTicket~
  }
  class Host {
    <<interface>>
    +chooseFiles(done)
    +setClipboard(text)
    +openWindow(text) bool
  }
  class DesktopHost {
    OpenWindow function
  }
  class WebHost {
    OpenWindow function
  }
  class ProcessStarter {
    +start(program, words) expected
  }
  class BrowserWindow {
    +openPage(fragment)$ bool
    +takeFragment(key)$ optional~string~
  }
  class ForkStart {
    +read(text)$ optional~ForkTicket~
    +bar(ticket)$ MenuBarState
    +check(ticket, captures, pool, post, logcat)$
  }
  class TempFileStore {
    <<interface>>
    +create() TempFile
    +isWritten(file) expected~bool~
  }
  class DiskTempFileStore
  class OpfsTempFileStore
  class CaptureService {
    +start(StartStream)
  }
  class IngestUpdate {
    +apply(state, msg)$ Step
  }
  class JoinFinder {
    +isDivider(line)$ bool
    +firstLine(lines)$ span
    +lastAt(line, piece, offset)$ optional~uint64~
  }
  class AppViewOffers {
    bool devices
    bool newWindow
  }
  IntegratedUpdate ..> IntegratedState
  ShellView --> Rail
  Rail --> RailItem
  ShellView ..> Pages : bar, page
  Host <|.. DesktopHost
  Host <|.. WebHost
  DesktopHost ..> ProcessStarter : desktop app
  WebHost ..> BrowserWindow : web app
  ForkStart ..> TempFileStore
  TempFileStore <|.. DiskTempFileStore
  TempFileStore <|.. OpfsTempFileStore
  CaptureService ..> IngestUpdate : posts through the Router
  IngestUpdate --> JoinFinder
  IngestUpdate ..> TempFileStore : reads source, in a task
  AppView ..> AppViewOffers
```

### 3.3 Changes to the logcat app

- `AppMsg` gets `NewWindowPressed`, `NewWindowFailed{base::Error why}`, `ForkArrived{ForkTicket ticket, bool streaming}` and `ForkFailed{base::Error why}`. `ForkFailed` comes when the source capture cannot be checked, for example because it is gone. The status line says why, and nothing opens.
- `AppUpdate::canFork(state)` is true when a stream is shown and its capture has a path: a stream that runs or that has stopped. **New window** is off without it.
- `Cmd` gets `OpenWindow{std::string ticket}`. `LogcatEffects` gives it to `Host::openWindow`, which returns false by default. If it returns false, for example when the browser blocks the pop-up, `LogcatEffects` sends `NewWindowFailed`.
- `AppState` gets `std::optional<std::string> forkNote`: what the status line says about the fork, such as why a window did not open, or that the capture opened as a file. A new load clears it.
- `FiltersMsg` gets `QuickSet{Predicate quick}`: it sets all fields of the quick filter at once, applies them, and records them as recent values. `ForkArrived` sends it.
- `StreamMsg` gets `StreamJoinWanted{serial, file}`, and `StreamState` gets `std::optional<ports::FileRef> join` and `JoinState joinState`. `StreamJoinWanted` chooses the device and keeps the join until the device is ready; the first `StartStream` takes it. If the device list has no ready device of that serial, or the devices cannot be reached, the stream gives `StreamJoinDropped{file, why}` as its out, and the app opens the capture as a file.
- `StartStream` gets `std::optional<ports::FileRef> join`. The wire of the remote streamer gets the same field, `join_path`, at the end of its table.
- `StreamChanged` gets `JoinState join`: `NONE`, `JOINING`, `JOINED` or `GAP`. A stream with a join reports `JOINING` from its first change, then one more change when the copy is done. The wire gets the same field, at the end of its table. The status line shows **Joining the log of the other window** while the join is `JOINING`, and the warning while it is `GAP`.
- `AppViewMemory::offersDevices` becomes `AppViewOffers`. `devices` shows **Start**, **Stop** and pause, and `newWindow` shows **New window**. `AppView` has no device drop-down and no theme choice: the menu bar has them.
- `LogcatWidgetView` gets **Full view**, **New window** and the filters chip, right after **Start**. They are not at the right end, because the quick filter fields do not shrink below a width, and in a narrow widget they go past the right edge. `LogcatWidgetResult` gets `fullViewPressed` and `filtersPressed`.
- The integrated apps no longer clear the filter list and no longer set `keepList` to false. This comes with the shell, so that the list can be seen when it hides lines.

### 3.4 Changes to the shell

The shell has a small runtime of its own. `IntegratedState` holds `Page page`, and `IntegratedMsg` is `PagePicked{Page}`. It has no commands, so it runs with `mvu::NoEffects`. The menu bar has its own runtime, the same in the integrated apps and the logcat apps.

`IntegratedView` keeps the three widgets and the splitters, and draws in the area that it is given. It loses the menu bar and the dialog. `ShellView` draws the rail, then the bar that the app gives (`Pages::bar`), then the page that the app gives for `IntegratedState::page`. The app draws the dialog of a device change after the shell. `ShellView` takes the keys ⌘1 and ⌘2 before it draws the page, unless a dialog is open. The rail items are `ui::RailItem`, a new component of the UI kit, 60 px wide in a rail of 68 px, so that the name "Integrated" fits.

`AppView::fill` draws the logcat viewer in the current area. The logcat apps draw it in `LogcatWindow`, under the same menu bar.

The integrated apps have hosts, so that **Open files** works on the Logcat page: `DesktopHost` (in `apps/integrated-desktop`) with the disk volumes on the desktop, and `WebHost` (in `apps/logcat-web`) with the files picked in the browser on the web. The logcat apps use the same hosts. **Save** writes a capture to a file that the user names on the desktop, and gives it as a download on the web, as the logcat apps do. Each host takes an optional function that opens a window. On the web, the picture of the mirror is a video element over the canvas: the app hides it while the Logcat page is shown.

A fork window starts its shell on the Logcat page, and its menu bar with the serial of the ticket as the chosen device (`ForkStart::bar`). Until the first device list comes, the menu bar keeps a chosen device that it does not know yet. After that, the normal rules apply: the joined stream is active, so the bar keeps the device.

### 3.5 The lock of a capture

| Target | Writer | `isWritten(file)` |
|---|---|---|
| macOS, Linux | The `TempFile` of a capture holds `flock(LOCK_EX)` on its own descriptor until it closes. | Opens the file to read, tries `flock(LOCK_EX \| LOCK_NB)`. `EWOULDBLOCK` means written. Then it unlocks and closes. |
| Windows | The `TempFile` holds `LockFileEx` on one byte at offset 2^62. | Opens the file with read and write sharing, tries `LockFileEx` with `LOCKFILE_FAIL_IMMEDIATELY` on that byte. |
| Web | The `TempFile` holds a sync access handle, as today. | Tries `createSyncAccessHandle`. `NoModificationAllowedError` (Chrome) or `InvalidStateError` (Safari) means written. Otherwise it closes the handle at once. |

A missing file is an error: the fork window says that the source capture is gone, and opens nothing.

The Explorer can use the same check later, to show a capture of another window as "in use". This feature does not change the Explorer.

## 4. Pseudocode

This section shows the main interfaces.

### 4.1 The shell

```cpp
// In integrated/app.
enum Page : uint8_t { PAGE_INTEGRATED = 0, PAGE_LOGCAT, PAGE_MAX };

struct IntegratedState { Page page = PAGE_INTEGRATED; };
struct PagePicked { Page page; };
using IntegratedMsg = std::variant<PagePicked>;
using IntegratedCmd = mvu::NoCmd;

Step IntegratedUpdate::apply(IntegratedState s, const IntegratedMsg& m) {
  return visit(m, [&](const PagePicked& p) { s.page = p.page; return Step{s, {}}; });
}

// In integrated/ui.
struct Pages {  // the app gives these; each fills the current child area
  std::function<void()> bar, integrated, logcat;
};

void ShellView::draw(const IntegratedState& shell, const ui::Look& look,
                     const Dispatch<IntegratedMsg>& send, const Pages& pages, ...) {
  takePageKeys(send);              // ⌘1, ⌘2, unless a dialog is open
  ui::FullWindow::begin("shell");
  Rail::draw(shell.page, look, send);
  ImGui::SameLine(0, 0);
  child("page", {0, 0}, [&] {
    pages.bar();                   // the app draws MenuBarView here
    (shell.page == PAGE_LOGCAT ? pages.logcat : pages.integrated)();
  });
  ui::FullWindow::end();
}
// Then the app: ChangeDeviceDialog::draw(bar.state(), question, look, bar.dispatcher());
```

### 4.2 The fork ticket

```cpp
// In logcat/app. Text of the form "v=1&serial=...&capture=...&tag=..." with
// percent-encoded values: the same text in a command line and in a URL.
struct ForkTicket {
  std::string serial;
  std::filesystem::path capture;  // a file of VOLUME_ID_CAPTURES
  Predicate quick;          // levels, pid, tid, tag, message and their case
  std::string encode() const;
  static std::optional<ForkTicket> decode(std::string_view text);  // nothing if not version 1
};

// AppUpdate, for the two new messages.
[&](const NewWindowPressed&) {
  if (!canFork(s)) return Step{s, {}};  // a capture is shown
  return Step{s, {OpenWindow{ForkTicket{s.stream.serial, s.stream.file.path,
                                        s.filters.quick}.encode()}}};
},
[&](const ForkArrived& f) {
  toFilters(QuickSet{f.ticket.quick});
  const ports::FileRef source{ports::VOLUME_ID_CAPTURES, f.ticket.capture};
  if (!f.streaming) return openAsFile(source, "the other window had stopped its stream");
  toStream(StreamJoinWanted{f.ticket.serial, source});  // StartStream when the device is ready
},
```

### 4.3 The start of a window

```cpp
// The ticket: `--fork <text>` on the desktop. On the web, the text after
// "#fork=", which BrowserWindow::takeFragment takes out of the address with
// history.replaceState. A bad ticket starts a plain window, and the log says why.
const auto ticket = text ? apps::ForkStart::read(*text) : std::nullopt;
mvu::Runtime<MenuBarUpdate> bar(apps::ForkStart::bar(ticket), ...);
mvu::Runtime<IntegratedUpdate> shell({.page = ticket ? PAGE_LOGCAT : PAGE_INTEGRATED}, ...);

// After AppStarted. isWritten may wait for the disk or the browser, so it runs
// on the pool, and the answer is sent on the window's thread.
if (ticket) {
  apps::ForkStart::check(*ticket, captures, pool, window.poster(),
                         logcatRuntime.dispatcher());  // ForkArrived or ForkFailed
}

// Desktop: a new process of this program, with the same adb.
DesktopHost host(screen, [&](const std::string& text) {
  return starter.start(*ExecutablePath::file(), {"--adb", adb, "--fork", text}).has_value();
});

// Web: a new tab of this page, in the frame of the click.
WebHost host(choose, window, [](const std::string& text) {
  return BrowserWindow::openPage("fork=" + text);  // window.open; null when blocked
});
```

### 4.4 The join

```cpp
// In logcat/capture. Pure, for the tests.
class JoinFinder {
  static bool isDivider(std::span<const std::byte> line);     // "--------- ..."
  static std::span<const std::byte> firstLine(std::span<const std::byte> lines);
  // The last offset where `line` starts a line in `piece`, which is the part of
  // the capture from `offset`.
  static std::optional<uint64_t> lastAt(std::span<const std::byte> line,
                                        std::span<const std::byte> piece,
                                        uint64_t offset);
};

```

`IngestUpdate` joins in its phases, on the device loop. The file work is done by tasks of the file worker, in `JoinCopy`:

| Phase | What happens | Next |
|---|---|---|
| `HOLDING` | The lines of the device are held. Dividers are skipped. | The first line L comes: `LOOKING`. The device ends first: `COPYING`, all whole lines. |
| `LOOKING` | A look task finds L in the other capture, from where the last look ended. The device is read between looks. | L found, the device ends, or 2 s pass: `COPYING`. Else another look after 50 ms. |
| `COPYING` | A copy task copies the other capture up to L, or all its whole lines. | `IngestJoined`: `JOIN_STATE_JOINED`, or `JOIN_STATE_GAP` if L was not found. The held lines from L are written, and the stream goes on. |

The dividers before L are dropped: the other capture has them. A stream that cannot open its log copies all of the other capture, and then ends.

## 5. Tests

This section lists what the automatic tests check.

- `IntegratedUpdate`: `PagePicked` sets the page. In a driven `ShellView`, the rail and the keys ⌘1 and ⌘2 pick the pages, and the keys do nothing while the dialog is open.
- `ForkStart`: a fork starts on the Logcat page with the device of its ticket. A capture still written gives `ForkArrived` with `streaming` true, one written no more gives false, and a capture that is gone gives `ForkFailed`.
- The two views share one runtime: a quick filter typed in the widget shows in the `AppView` top bar, and the other way. A switch of page sends no request to the engine.
- `ForkTicket`: encode, then decode, gives the same ticket, also with `&`, `=`, `%`, spaces and Korean in the fields. A ticket of another version, or with no serial or no capture, decodes to nothing.
- `AppUpdate`: **New window** with a running or stopped stream gives `OpenWindow`. With files or no log it gives nothing. `ForkArrived` with `streaming` false opens the capture as a file. With `streaming` true it starts the stream with `join` once the device is ready, and opens the file if the device is not ready.
- `JoinFinder`: finds L at a line start only, at offset 0 too, and the last of two copies. It does not find L inside another line. It skips dividers.
- `CaptureService` with a fake device and a growing fake source: the capture is the source up to L, then L and the stream, with no line twice. A source that never gets L gives the whole source, then the stream, and `JOIN_STATE_GAP`. A **Stop** at once, and a device that cannot be opened, still give the whole source.
- `isWritten`: true while a `TempFile` of the store is open, false after it closes, an error for a missing file. On the desktop also from a second process. The web is checked by hand.
- `ProcessStarter`: starts a program with the right words, also with `&`, `%`, spaces and Korean, in a test with a shell script. A program that is not there is an error.
- Each app draws the Logcat page in a hidden window with `--screenshot`.

The by-hand checks for this feature go into [development.md](../../development.md), under the integrated view: a fork while streaming, a fork after **Stop**, a fork with the source window closed at once after, two forks of one window, and the web with the pop-up blocker on.
