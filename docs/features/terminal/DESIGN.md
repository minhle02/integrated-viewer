# Terminal: design

This document describes how the design meets [INTENT.md](INTENT.md). The words shell, pty, screen, scrollback, quick command, group, tab, quick bar and root have the meanings that INTENT.md gives.

## 1. Summary

This section gives the main idea of the design.

A **shell service** runs beside the app, as the mirror service does for scrcpy. It opens the device's shell on a pty through the ADB server, reads what the shell writes on a thread of its own, and puts the bytes in a **feed**. The **emulator** takes the bytes from the feed on the UI thread, once for each frame, and keeps the screen and the scrollback. The emulator is the C library libvterm, with a small C++ class around it. The view draws the cells of the emulator with Dear ImGui. Keys go the other way: the view asks the emulator for the bytes of a key, and the app gives them to the shell service.

The app holds the state of the shell and the quick commands, as data. The screen is not in the state, because it is large and changes with each byte. The emulator holds it, as `Screen` holds the picture in scrcpy.

| As is | To be |
|---|---|
| The tool has a log viewer and a screen viewer. | A third app gives the shell of a device. |
| `DeviceLink::run` runs a command with no pty and no input. | A new port, `ShellLink`, opens a shell on a pty, with input, a size and an exit code. It also restarts the device's ADB daemon. |
| `iv_adb` knows `shell:` only. | It also knows `shell,v2,…,pty:`, `root:`, `unroot:` and the `wait-for-any-…` services, and it encodes the packets of shell protocol 2. |
| The reference web app uses xterm.js. | libvterm 0.3.3, in C, for desktop and web. The view draws its cells. |
| The reference web app keeps quick commands in `localStorage` as JSON. | `kvstorage` keeps them in the section `terminal.quick`, on each target. |

### 1.1 Philosophy

This subsection lists the principles that the design follows.

- The terminal, scrcpy and logcat do not know each other.
- The app holds the state of a shell. The shell service holds the connection.
- The emulator holds the screen. The state holds no cell.
- Only the UI thread touches the emulator.
- Output never goes through a message. It goes through the feed.
- The emulator gives the bytes of a key. The view does not encode keys.
- A call from the app never waits.
- Never drop output. Slow down the reader instead.
- Feed a limited number of bytes each frame. The window must answer during a flood.
- The view draws only for output, input or the blink of the cursor.
- Every connection goes through the ADB server.
- One shell is one connection to the device.
- A thread that waits for the device is the service's own. The service takes no worker of a pool.
- Quick commands are data in the state. `kvstorage` keeps them; the features do not know TOML.
- A missing capability is a null port, never a port that fails.

### 1.2 Decisions

This subsection lists the main choices and the reason for each one.

| Question | Answer | Reason |
|---|---|---|
| Which terminal emulator? | libvterm 0.3.3, MIT license, built from its source by the build | It is the emulator of Neovim. It is about 5,800 lines of C99, and it compiles with no warning with Clang and with Emscripten, to about 76 KB of objects. It has the screen, the scrollback callbacks, the alternate screen, 256 colors and the encoding of keys. A parser of our own is months of work for the same result. |
| How does the build get it? | `FetchContent` of `libvterm-0.3.3.tar.gz`, with its SHA-256 `09156f43…7226e0`, as for Lua | The archive already has the generated `.inc` files. So the build needs no Perl. |
| Which shell service? | `shell,v2,TERM=xterm-256color,pty:` | Shell protocol 2 has packets for input, output, the window size and the exit code. Checked on the car emulator (Android 15): `stty size` gives the size sent, `$TERM` is `xterm-256color`, and the exit code arrives. |
| What if a device has no `shell_v2`? | The start fails with an error. There is no plain `shell:` | Only devices older than Android 7 lack it, and the project uses none. A plain shell cannot follow the size of the window and gives no exit code. |
| How does the service learn of `shell_v2`? | `host-serial:<serial>:features`, once for each start | It is one short request to the ADB server. |
| Where does the emulator run? | On the UI thread, in the frame, before the view draws | libvterm is not thread-safe. The view needs the cells in each frame. No lock and no copy of the screen are needed. |
| How much does a frame feed? | At most 128 KiB. If more is waiting, the frame wakes the window again | libvterm takes about 27 MB/s in a release build, with colored lines of text. So 128 KiB is about 5 ms, and a flood still leaves the window free to answer. A file of 10 MB takes about 80 frames, which is 1.3 s at 60 Hz. |
| What if the UI falls behind? | The feed holds at most 4 MiB. The reader thread waits while it is full | No output is lost. The ADB server then holds the rest, and the device's shell waits. |
| How does the scrollback keep memory low? | A line in the scrollback is its text in UTF-8 and a list of style runs, not cells | A libvterm cell is about 40 bytes. A line of 120 columns is then about 4.8 KB as cells, and about 150 bytes as text and runs. So 10,000 lines take about 2 MB. |
| Do lines reflow when the width changes? | No. A line keeps the width that it had. A narrower screen cuts it | Reflow needs the line breaks that the shell wrote, and libvterm 0.3 does not keep them in the scrollback. |
| How do output and app notes keep their order? | The feed holds both: bytes from the shell, and notes from the app, such as "The shell ended" | The order in the feed is the order on the screen. |
| How does a quick command reach the shell? | As typed bytes: each line of the command and `\r` | The user decided this: a click types and presses Enter. It is not a bracketed paste, so the shell runs each line. |
| How does Root work? | As `adb root` does: `root:`, read the answer, then `host-serial:<serial>:wait-for-any-disconnect` and `wait-for-any-device` | Both wait services are in the ADB server. Checked on the car emulator: `wait-for-any-device` answers at once for a device that is there, and `wait-for-any-disconnect` waits. |
| How long does Root wait? | At most 5 s for the device to go, and 15 s for it to come back | If the device does not go, the daemon did not restart. The service then goes on at once. |
| How does the app know the user of the shell? | `id -u`, run once after each start, apart from the shell | The answer is `0` for root. The shell's own prompt is not reliable. |
| Which keys copy and paste? | Cmd+C and Cmd+V on macOS. Ctrl+C with a selection, Ctrl+V, Ctrl+Shift+C and Ctrl+Shift+V elsewhere | Each system's convention. On macOS, Ctrl+C always goes to the shell. |
| How does the web paste? | Through the browser's paste event, as the text fields do. The right-click menu has no **Paste** on the web | A browser gives the clipboard only in a paste event. |
| How are group colors kept? | As the name of a user color, such as `blue` or `blue-lighter` | The same 40 user colors as logcat filters, the same in every theme. See [user colors](../user-colors/INTENT.md). |
| Which ANSI colors? | The 16 colors of the screen come from the Graphite tokens and the marks. The other 240 are xterm's | The terminal looks like the rest of the app, in both themes. |
| Does the shell have threads of its own? | No. `ShellUpdate` runs the shell and the restarts on the device loop. See [I/O loop](../io-loop/DESIGN.md) | A shell waits for the device nearly all the time. A thread that only waits is a waste. |
| How many threads does the web app need for the shell? | None. On the web, the device loop is the main thread | The page holds more than one app. Their threads add up. |

## 2. High-level design

This section shows the parts and the data between them.

### 2.1 Blocks

Solid arrows are calls. Dotted arrows are events or bytes.

```mermaid
flowchart TB
    subgraph Apps["apps/terminal-desktop and apps/terminal-web"]
        Main["Main: builds and wires"]
    end

    subgraph UI["terminal/ui"]
        View["TerminalView<br/>toolbar, screen area, quick bar, status"]
        ScreenView["ScreenView<br/>draws cells, selection, keys"]
        Dialog["QuickDialog<br/>manage quick commands"]
    end

    subgraph App["terminal/app"]
        Update["TerminalUpdate<br/>state, messages, commands"]
        Effects["TerminalEffects"]
        Source["TerminalSource"]
        Settings["QuickSettings"]
    end

    subgraph Svc["terminal/session"]
        Service["ShellService<br/>implements Shell"]
        ShellUpdate["ShellUpdate<br/>on the device loop"]
    end

    subgraph Core["terminal/core"]
        Emu["Emulator<br/>libvterm, scrollback, selection"]
        Feed["Feed<br/>bytes and notes, thread-safe"]
        Quick["QuickCommands<br/>groups, edits"]
    end

    subgraph Plat["Platform"]
        Loop["device loop<br/>io::Router, ports::Reactor"]
        Devices["AdbDeviceService"]
        Adb["iv_adb<br/>ShellPacket"]
        Store["kvstorage::Store"]
    end

    Main --> View & Update & Service & Emu & Feed
    View --> ScreenView & Dialog
    ScreenView -->|take bytes, draw cells| Emu
    ScreenView -->|take up to 128 KiB| Feed
    View -->|messages| Update
    Update --> Quick
    Update -->|commands| Effects
    Effects --> Service & Feed & Store
    Service -.->|output bytes| Feed
    Service -.->|events| Source
    Source -.-> Update
    Service -->|messages| ShellUpdate
    ShellUpdate -->|channels to the adb server| Loop
    ShellUpdate & Devices --> Adb
    Settings --> Store
```

| Part | Owns | Responsible for | Never |
|---|---|---|---|
| `TerminalView` | which pop-up is open, the fields of the dialog | drawing the toolbar, the quick bar and the status, turning input into messages | holds the phase apart from the state |
| `ScreenView` | the selection while a drag runs, the blink | feeding the emulator, drawing its cells, turning keys into bytes through the emulator | sends bytes to the service itself |
| `Emulator` | libvterm, the scrollback, the selection | the screen, the encoding of keys and paste | knows ADB or ImGui |
| `Feed` | the bytes and notes that wait | handing them from the device loop to the UI thread, in order. It says when it is full, and when it has room again | parses bytes |
| `TerminalUpdate` | devices, phase, size, user, quick commands, open tabs | the state machine of a shell, quick command edits | waits, opens a connection |
| `ShellService` | the `ShellUpdate` of the device loop | open, write, resize, stop, root, unroot, as messages to the loop; the news and the output, from the loop | waits; decides what the user sees |
| `ShellUpdate` | the channels and timers of one shell, and of the restarts of the daemon | the steps of a shell and of a restart, from the events of the loop | does I/O itself; knows the app |

### 2.2 Start

The user presses **Start**. The steps after `start` run on the device loop.

```mermaid
sequenceDiagram
    actor U as User
    participant A as TerminalUpdate
    participant E as TerminalEffects
    participant S as ShellService<br/>+ ShellUpdate
    participant L as adb server
    participant D as Device
    participant F as Feed
    participant V as ScreenView

    U->>A: StartPressed
    A->>E: StartShell(serial, cols, rows, ticket)
    E->>F: reset(ticket)
    E->>S: start(request)
    S->>L: host-serial:<serial>:features
    L-->>S: shell_v2, …
    S->>L: host:transport:<serial>, then shell,v2,TERM=xterm-256color,pty:
    S->>D: window size packet (rows x cols)
    S-->>A: Started(ticket)
    S->>L: on a second channel: shell:id -u
    S-->>A: UserKnown(ticket, root or shell)
    loop each stdout packet
        D-->>S: bytes
        S->>F: push(ticket, bytes)
    end
    loop each frame
        V->>F: take(at most 128 KiB)
        V->>V: Emulator::feed(bytes)
        V->>V: draw the cells
    end
```

- `reset(ticket)` clears the emulator at the next frame, and drops bytes of an older ticket that are still in the feed.
- If the device has no `shell_v2`, the service sends `Ended` with the error "This device has no shell protocol 2 (Android 7 or later)", and opens nothing.
- When the shell exits, the service reads the exit packet and sends `Ended(ticket, exit code)`. The app puts the note "The shell ended (exit code 0)" in the feed, after the last bytes.
- When the feed is full, the loop stops reading the shell. When the UI takes from the feed and it has room again, the loop reads again. No output is lost.
- If the adb server does not answer in 10 s, the start fails. The device watch starts the adb server, not the shell.

### 2.3 A key

The screen has the focus. The user presses the up arrow, then types `ls`.

```mermaid
sequenceDiagram
    actor U as User
    participant V as ScreenView
    participant M as Emulator
    participant A as TerminalUpdate
    participant S as ShellService
    participant D as Device

    U->>V: Up arrow
    V->>M: key(UP, no modifiers)
    M-->>V: ESC [ A, or ESC O A in application cursor mode
    V->>A: Typed(bytes)
    A->>S: write(bytes)
    S->>D: stdin packet, from the device loop
    U->>V: types "ls"
    V->>M: text("ls")
    M-->>V: "ls"
    V->>A: Typed("ls")
    A->>S: write("ls")
    D-->>S: echo "ls"
    Note over V: The echo comes back through the feed, as in section 2.2.
```

- `ScreenView` also scrolls the view to the bottom and clears the selection when it sends a key.
- Copy and paste keys do not go to the emulator. Paste goes through `Emulator::paste`, which adds the marks of bracketed paste when the shell asked for them.
- libvterm also writes answers to the shell's questions, such as the position of the cursor. `ScreenView` sends them as `Typed`, the same way.

### 2.4 Resize

`ScreenView` measures the area in cells at each frame: the width of the area divided by the width of one cell of the font, and the same for the height.

```mermaid
sequenceDiagram
    participant V as ScreenView
    participant M as Emulator
    participant A as TerminalUpdate
    participant S as ShellService
    participant D as Device

    V->>V: area is 132 x 40 cells, was 120 x 40
    V->>M: resize(132, 40)
    V->>A: ScreenSized(132, 40)
    A->>S: resize(132, 40)
    S->>D: window size packet "40x132,0x0"
    D-->>S: the program draws again
```

- A drag of the window edge sends many sizes. The service sends only the newest size, at most once each 50 ms. A timer of the loop keeps the gap.
- Keys and sizes that come before the shell is open wait in the state of `ShellUpdate`. They go when it opens.
- The emulator changes its size at once, so the next frame draws at the new size before the device answers.
- A size that changes while the shell starts is kept in the state. When the shell has started, the app sends the size of now, because the shell was opened with the size of the request.

### 2.5 A quick command

```mermaid
sequenceDiagram
    actor U as User
    participant V as TerminalView
    participant A as TerminalUpdate
    participant S as ShellService

    U->>V: clicks "command 1" in group 1
    V->>A: QuickPressed(group id, command id)
    A->>A: phase is Running? find the command
    A->>S: write("echo one\rls\r")
    A-->>V: focusScreen = true
```

- A line break in the command becomes `\r`. A `\r` is added at the end.
- While no shell runs, the view draws the button grey, and the update drops the message.
- The edits of the dialog are messages too (section 4.1). Each edit that changes the groups or the open tabs gives a `SaveQuick` command.

### 2.6 Root

The user presses **Root** while a shell runs.

```mermaid
sequenceDiagram
    actor U as User
    participant A as TerminalUpdate
    participant S as ShellService<br/>+ ShellUpdate
    participant L as adb server
    participant D as Device
    participant F as Feed

    U->>A: RootPressed
    A->>S: restartAdbd(serial, ROOT, ticket)
    A->>F: note("Restarting adbd as root…")
    S->>L: host:transport:<serial>, then root:
    L->>D: root:
    D-->>S: "restarting adbd as root"
    S-->>A: AdbdAnswer(ticket, text, restarting)
    A->>F: note("restarting adbd as root"), note("Waiting for <serial>…")
    S->>L: host-serial:<serial>:wait-for-any-disconnect (5 s)
    D--xS: the shell connection ends
    S->>L: host-serial:<serial>:wait-for-any-device (15 s)
    S-->>A: AdbdBack(ticket)
    A->>A: a shell ran before: start again
    A->>F: note("The device is back. A new shell started.")
    A->>S: start(serial, cols, rows, new ticket)
    Note over F: The new prompt comes after the note. The old text stays.
```

- The device loop runs it, beside the shell. Restarts run one at a time. While one runs, the end of the old shell is not an error: the app expects it, and shows no error.
- An answer that does not start with `restarting` is shown as a note, and nothing else happens. Examples are "adbd is already running as root" and "adbd cannot run as root in production builds".
- A new shell after Root does not reset the feed. The text of the old shell stays.
- **Unroot** is the same with `unroot:` and the note "Restarting adbd as shell…".

### 2.7 The web app

The web app is the desktop app with other ports, as for scrcpy.

- `BrowserReactor` takes the place of the sockets of the device loop. All the services of section 1.2 are services of the ADB server, so the host of the page needs no change.
- The screen is drawn by ImGui in the canvas. Nothing of the terminal is in HTML.
- The browser keeps some keys and never gives them to the page, such as Ctrl+W, Ctrl+T and Ctrl+N. They do not reach the shell on the web.
- Paste comes from the browser's paste event, as for text fields.
- `terminal.html` sets `PTHREAD_POOL_SIZE=6`.

## 3. Low-level design

This section gives the modules, their interfaces and their rules.

### 3.1 Modules

| Module | Holds | Depends on |
|---|---|---|
| `iv_adb` | Adds `ServiceName::shellPty`, `features`, `root`, `unroot`, `waitForDisconnect`, `waitForDevice`, and `ShellPacket`, which encodes and decodes the packets of shell protocol 2 | `iv_base` |
| `iv_ports` | Adds `ShellLink`, `ShellChannel`, `ShellSpec`, `AdbdUser` | `iv_base` |
| `iv_device` | `AdbDeviceLink` also implements `ShellLink` | `iv_adb`, `iv_ports` |
| `libvterm` | The C library, as a static library | none |
| `iv_terminal_core` | `Emulator`, `Scrollback`, `Selection`, `Feed`, `Palette`, `QuickCommands` | `iv_base`, `libvterm`, `iv_table_model` (for the mark colors and the user colors) |
| `iv_terminal_api` | `Shell`, `ShellRequest`, `ShellEvent`. Header only | `iv_terminal_core`, `iv_ports` |
| `iv_terminal_session` | `ShellService`, `ShellUpdate` | `iv_adb`, `iv_io`, `iv_terminal_api`, `iv_terminal_core`, `iv_ports` |
| `iv_terminal_app` | `TerminalUpdate`, `TerminalEffects`, `TerminalSource`, `QuickSettings` | `iv_terminal_api`, `iv_terminal_core`, `iv_mvu`, `iv_ports`, `iv_kvstorage` |
| `iv_terminal_ui` | `TerminalView`, `ScreenView`, `QuickDialog`, `KeyMap` | `iv_terminal_app`, `iv_ui_kit`, Dear ImGui |
| `apps/terminal-desktop` | `Main` | all of the above, `iv_ui_window`, `iv_platform`, `iv_device` |
| `apps/terminal-web` | `Main`, `terminal.html` | the same, with `BrowserTransport` |

```mermaid
flowchart TB
    APPS["apps/terminal-*"]
    TUI["iv_terminal_ui"]
    TAPP["iv_terminal_app"]
    TSES["iv_terminal_session"]
    TAPI["iv_terminal_api"]
    TCORE["iv_terminal_core"]
    VT["libvterm"]
    KIT["iv_ui_kit"]
    WIN["iv_ui_window"]
    MVU["iv_mvu"]
    KV["iv_kvstorage"]
    PORTS["iv_ports"]
    DEV["iv_device"]
    PLAT["iv_platform"]
    ADB["iv_adb"]

    APPS --> TUI & TSES & WIN & DEV & PLAT
    TUI --> TAPP & KIT
    TAPP --> TAPI & TCORE & MVU & PORTS & KV
    TSES --> TAPI & PORTS
    TAPI --> TCORE
    TCORE --> VT
    DEV --> ADB & PORTS
    PLAT --> ADB & PORTS
```

No `iv_terminal_*` module depends on an `iv_logcat_*` or an `iv_scrcpy_*` module, and the reverse. The desktop app does not link `iv_apps_common`, which links the logcat app. It loads its fonts through `ui::Fonts` with the bytes of the files that it needs. As for logcat, a test that must fail to compile checks that the app does not include `iv_terminal_session`.

### 3.2 Ports

This subsection gives the new port. scrcpy does not need a shell on a pty, so it is a port apart from `DeviceLink`. `AdbDeviceLink` implements both.

```mermaid
classDiagram
    direction TB
    class ShellLink {
        <<interface ports>>
        features(serial) set~string~
        openShell(serial, ShellSpec) ShellChannel
        run(serial, command) LiveSource
        restartAdbd(serial, AdbdUser) string
        waitForDisconnect(serial, timeout) bool
        waitForDevice(serial, timeout) bool
    }
    class ShellChannel {
        <<interface ports>>
        read(buffer, timeout) ShellRead
        write(bytes, timeout)
        resize(cols, rows)
        cancel()
    }
    class ShellSpec {
        <<struct>>
        term
        cols
        rows
    }
    class ShellRead {
        <<struct>>
        size
        exitCode
        ended
        timedOut
    }
    ShellLink ..> ShellChannel : openShell
    ShellLink ..> ShellSpec
    ShellChannel ..> ShellRead
    ShellLink <|.. AdbDeviceLink
    DeviceLink <|.. AdbDeviceLink
```

```cpp
namespace iv::ports {

// What a shell is opened with.
struct ShellSpec {
  std::string term = "xterm-256color";
  uint16_t cols = 80U;
  uint16_t rows = 24U;
};

// One read of a shell: bytes, or how it ended.
struct ShellRead {
  size_t size = 0U;                 // bytes put in the buffer
  std::optional<uint8_t> exitCode;  // the shell exited
  bool ended = false;               // the connection is gone
  bool timedOut = false;
  std::optional<base::Error> error; // why a read or a packet failed
};

// The input and output of one shell on a pty. One thread may write while
// another reads. cancel ends both and the shell.
class ShellChannel {
 public:
  virtual ~ShellChannel() = default;
  virtual ShellRead read(std::span<std::byte> o_buffer,
                         std::chrono::milliseconds i_timeout) = 0;
  virtual std::expected<void, base::Error> write(
      std::span<const std::byte> i_bytes, std::chrono::milliseconds i_timeout) = 0;
  virtual std::expected<void, base::Error> resize(uint16_t i_cols, uint16_t i_rows) = 0;
  virtual void cancel() = 0;
};

enum AdbdUser : uint8_t { ADBD_USER_ROOT = 0, ADBD_USER_SHELL, ADBD_USER_MAX };

// The shell of a device, and its ADB daemon. Any thread may call it. Each call
// may take seconds, so none is for the UI thread.
class ShellLink {
 public:
  virtual ~ShellLink() = default;
  virtual std::expected<std::set<std::string>, base::Error> features(
      const std::string& i_serial) = 0;
  virtual std::expected<std::unique_ptr<ShellChannel>, base::Error> openShell(
      const std::string& i_serial, const ShellSpec& i_spec) = 0;
  // A command with no pty, as DeviceLink::run.
  virtual std::expected<std::unique_ptr<LiveSource>, base::Error> run(
      const std::string& i_serial, const std::string& i_command) = 0;
  // "root:" or "unroot:". Gives the daemon's answer, such as
  // "restarting adbd as root".
  virtual std::expected<std::string, base::Error> restartAdbd(
      const std::string& i_serial, AdbdUser i_user) = 0;
  // False if the time ran out.
  virtual std::expected<bool, base::Error> waitForDisconnect(
      const std::string& i_serial, std::chrono::milliseconds i_timeout) = 0;
  virtual std::expected<bool, base::Error> waitForDevice(
      const std::string& i_serial, std::chrono::milliseconds i_timeout) = 0;
};

}  // namespace iv::ports
```

- `openShell` sends `host:transport:<serial>`, then `shell,v2,TERM=<term>,pty:` with no command, then a window size packet.
- `ShellPacket` in `iv_adb` has the packet format: one byte of id, four bytes of length (little-endian), then the data. The ids are 0 stdin, 1 stdout, 2 stderr, 3 exit, 4 close stdin, 5 window size. A pty sends stderr as stdout, so the channel treats 2 as 1.
- The data of a window size packet is the text `<rows>x<cols>,0x0`.
- `read` decodes packets from what arrives. A packet cut across two reads is kept for the next read.
- `waitForDisconnect` and `waitForDevice` send `host-serial:<serial>:wait-for-any-disconnect` and `…-device`. They read `OKAY`, then wait for the second `OKAY` up to the timeout.

### 3.3 The emulator, in `terminal/core`

This subsection gives the classes that hold the screen. None of them knows ImGui.

```mermaid
classDiagram
    direction TB
    class Emulator {
        feed(bytes)
        note(text)
        reset()
        resize(cols, rows)
        key(Key, Mods) bytes
        text(utf8) bytes
        paste(utf8) bytes
        takeAnswers() bytes
        size() CellSize
        cursor() Cursor
        row(index) RowView
        scrollbackSize() int
        version() uint64
        altScreen() bool
    }
    class Scrollback {
        push(cells)
        pop(cols) cells
        line(index) LineView
        size() int
        clear()
    }
    class Selection {
        start(point, Unit)
        extend(point)
        clear()
        contains(point) bool
        text(Emulator) string
    }
    class Feed {
        push(ticket, bytes)
        note(ticket, text)
        reset(ticket)
        take(maxBytes) vector~Piece~
        waiting() bool
    }
    class Palette {
        color(VTermColor, Theme) Color
    }
    class Style {
        <<struct>>
        fg
        bg
        bold
        italic
        underline
        reverse
    }
    Emulator *-- Scrollback
    Emulator ..> Style
    Selection ..> Emulator
```

| Class | Does |
|---|---|
| `Emulator` | Holds a `VTerm` and its `VTermScreen`. `feed` calls `vterm_input_write`. The screen's `sb_pushline` callback gives a line to `Scrollback`, and `sb_popline` takes one back when the screen grows taller. `key` and `text` call `vterm_keyboard_key` and `vterm_keyboard_unichar`, and the output callback collects the bytes. `row(index)` gives the cells of a row, where a negative index is a line of the scrollback. `version` grows at each change, so the view knows when to draw. |
| `Scrollback` | A ring of 10,000 lines. Each line is UTF-8 text and a list of runs `(first column, Style)`. A wide character takes one character in the text and two columns. |
| `Selection` | A start and an end, in rows and columns from the top of the scrollback. A unit of a character, a word or a line. `text` joins the rows with `\n` and cuts the spaces at the end of each row. |
| `Feed` | A queue of pieces under a mutex. A piece is bytes from the shell or a note of the app, with its ticket. `push` waits while the queue holds 4 MiB. `take` gives pieces up to `maxBytes` and drops pieces of an older ticket. |
| `Palette` | The 16 colors of the screen: 0 the raised grey, 1 to 6 the marks red, green, yellow, blue, violet and teal, 7 the text color. Colors 9 to 15 are the same as 1 to 7, with no change. Color 8, which programs use for comments, is the dim text color, so that it stays readable. Then the 6×6×6 cube and the 24 greys of xterm. The default foreground and background are the text and table tokens. |

- A note is written to the screen as `\r\n`, the text in the faint color, and `\r\n`, with the emulator's own cursor and attributes kept. A note of an error uses the red token.
- On the alternate screen, such as in `vi`, libvterm does not call `sb_pushline`, so the scrollback does not grow.

### 3.4 The shell service

This subsection gives the interface that the app uses, and its threads.

```mermaid
classDiagram
    direction TB
    class Shell {
        <<interface api>>
        start(ShellRequest)
        stop()
        write(bytes)
        resize(cols, rows)
        restartAdbd(serial, AdbdUser, ticket)
        drain() vector~ShellEvent~
    }
    class ShellRequest {
        <<struct>>
        serial
        cols
        rows
        ticket
    }
    class ShellEvent {
        <<variant>>
        Started(ticket)
        UserKnown(ticket, isRoot)
        Ended(ticket, exitCode or error)
        AdbdAnswer(ticket, text, restarting)
        AdbdBack(ticket, error)
    }
    class ShellService {
        -Router& router
        -Feed& feed
        -function wake
        -Outbox~ShellNews~ news
    }
    class ShellUpdate {
        +apply(state, msg)$ Step
    }
    Shell <|.. ShellService
    Shell ..> ShellRequest
    Shell ..> ShellEvent
    ShellService ..> ShellUpdate : posts through the Router
    ShellService ..> Feed
```

| Channel of `ShellUpdate` | Does |
|---|---|
| Features | Asks the adb server for the features of the device. It closes when the list is whole. |
| Shell | Opens the shell, then reads its packets, and writes the keys and the sizes. The output goes to the feed, through the service. Its end sends `Ended`. |
| User | Runs `id -u` once the shell is open. Its answer sends `UserKnown`. After 3 s, it is dropped. |
| Daemon and wait | Run `root:` or `unroot:`, then the waits for the device to go and come back. One restart at a time. |

- `start`, `stop`, `write`, `resize` and `restartAdbd` return at once. `stop` cancels the channel; the threads end on their own, and the next `start` joins them first.
- Each event goes in a queue, and `wake` is called. `TerminalSource::poll` takes the queue with `drain`.
- The service holds one shell at a time. `start` stops the earlier one.
- `write` drops bytes while no shell runs.

### 3.5 The view

This subsection gives how the view draws the screen.

- `ScreenView::draw` feeds the emulator first, with `Feed::take(128 KiB)`. If `Feed::waiting` is then true, it wakes the window again.
- It draws each visible row in runs of one style: one `AddRectFilled` for the background of a run, and one `AddText` for its text. Bold uses JetBrains Mono Bold. Reverse swaps the colors. The cursor is a block when the screen has the focus, and an outline when it does not.
- The cell size is the width of `M` and the line height of JetBrains Mono, at the size of the log font. The area gives `cols = floor(width / cellWidth)` and `rows = floor(height / cellHeight)`, at least 20 × 5.
- The cursor blinks every 500 ms, with `Window::redrawWithin(500)`, only while the screen has the focus.
- The wheel scrolls 3 lines each step. On the alternate screen, the wheel scrolls nothing.
- `KeyMap` changes an ImGui key to a libvterm key: the arrows, Home, End, Page Up, Page Down, Insert, Delete, Tab, Enter, Backspace, Esc, and F1 to F12. Ctrl with a letter goes through `Emulator::text` with the control character.
- The quick bar draws its tabs itself, because several tabs can be open at once and `ui::TabBar` shows one. It uses `ui::Button` for the commands. The dialog uses `ui::Dialog`, `ui::TextField` and `ui::ColorPicker`. `ui::TextField` has a `height`: more than 0 makes a field of more than one line, for the text of a command.

## 4. Pseudocode

This section gives short sketches of the main interfaces.

### 4.1 State, messages and commands

```cpp
namespace iv::terminal {

struct ShellIdle {};
struct ShellStarting {};
struct ShellRunning {};
struct ShellEnded { std::optional<uint8_t> exitCode; std::optional<base::Error> error; };
using ShellPhase = std::variant<ShellIdle, ShellStarting, ShellRunning, ShellEnded>;

struct AdbdRestart {
  ports::AdbdUser user;
  bool shellBefore = false;  // start a shell again when the device is back
};

struct QuickCommand { uint32_t id; std::string label; std::string command; };
struct QuickGroup {
  uint32_t id;
  std::string name;
  ui::UserColor color;  // Blue, as a true color
  std::vector<QuickCommand> commands;
};

struct TerminalState {
  std::vector<ports::Device> devices;
  std::optional<base::Error> devicesError;
  std::optional<std::string> chosen;   // the serial picked
  ShellPhase phase;
  std::optional<AdbdRestart> restarting;
  std::optional<bool> isRoot;          // from "id -u", once known
  uint16_t cols = 80U;
  uint16_t rows = 24U;
  std::vector<QuickGroup> groups;
  std::vector<uint32_t> openGroups;    // in the order they were opened
  uint32_t nextId = 1U;                // for new groups and commands
  uint64_t ticket = 0U;                // of the shell asked for last
};

// From the view.
struct DeviceChosen { std::string serial; };
struct StartPressed {};
struct StopPressed {};
struct RetryPressed {};
struct RootPressed {};
struct UnrootPressed {};
struct Typed { std::string bytes; };               // already encoded by the emulator
struct ScreenSized { uint16_t cols; uint16_t rows; };
struct QuickPressed { uint32_t group; uint32_t command; };
struct TabToggled { uint32_t group; };
struct GroupAdded { std::string name; ui::UserColor color; };
struct GroupChanged { uint32_t group; std::string name; ui::UserColor color; };
struct GroupRemoved { uint32_t group; };
struct CommandAdded { uint32_t group; std::string label; std::string command; };
struct CommandChanged { uint32_t group; uint32_t command; std::string label; std::string command; };
struct CommandRemoved { uint32_t group; uint32_t command; };
// From the sources.
struct DevicesChanged { ports::DeviceSnapshot snapshot; };
struct FromShell { ShellEvent event; };

using TerminalMsg = std::variant<
    DeviceChosen, StartPressed, StopPressed, RetryPressed, RootPressed, UnrootPressed,
    Typed, ScreenSized, QuickPressed, TabToggled, GroupAdded, GroupChanged,
    GroupRemoved, CommandAdded, CommandChanged, CommandRemoved, DevicesChanged, FromShell>;

struct StartShell { ShellRequest request; bool keepScreen = false; };
struct StopShell {};
struct WriteShell { std::string bytes; };
struct ResizeShell { uint16_t cols; uint16_t rows; };
struct RestartAdbd { std::string serial; ports::AdbdUser user; uint64_t ticket; };
struct Note { uint64_t ticket; std::string text; bool error = false; };  // a line in the feed
struct SaveQuick { std::vector<QuickGroup> groups; std::vector<uint32_t> open; };
struct RetryDevices {};
using TerminalCmd = std::variant<StartShell, StopShell, WriteShell, ResizeShell,
                                 RestartAdbd, Note, SaveQuick, RetryDevices>;

}  // namespace iv::terminal
```

### 4.2 Update

```cpp
Step<TerminalState, TerminalCmd> TerminalUpdate::apply(TerminalState s, const TerminalMsg& m) {
  return std::visit(Overloaded{
      [&](const StartPressed&) {
        if (!s.chosen || isActive(s.phase) || s.restarting) return Step{s, {}};
        s.ticket += 1;
        s.phase = ShellStarting{};
        s.isRoot.reset();
        return Step{s, {StartShell{{*s.chosen, s.cols, s.rows, s.ticket}}}};
      },
      [&](const RootPressed&) {
        if (!s.chosen || s.restarting) return Step{s, {}};
        s.restarting = AdbdRestart{ADBD_USER_ROOT, isActive(s.phase)};
        return Step{s, {RestartAdbd{*s.chosen, ADBD_USER_ROOT, s.ticket},
                        Note{s.ticket, "Restarting adbd as root…"}}};
      },
      [&](const QuickPressed& q) {
        if (!std::holds_alternative<ShellRunning>(s.phase)) return Step{s, {}};
        const QuickCommand* c = QuickCommands::find(s.groups, q.group, q.command);
        if (!c) return Step{s, {}};
        return Step{s, {WriteShell{QuickCommands::typed(c->command)}}};  // "\n" -> "\r", + "\r"
      },
      [&](const ScreenSized& z) {
        s.cols = z.cols;
        s.rows = z.rows;
        if (!std::holds_alternative<ShellRunning>(s.phase)) return Step{s, {}};
        return Step{s, {ResizeShell{z.cols, z.rows}}};
      },
      [&](const GroupAdded& g) {
        if (!QuickCommands::addGroup(s.groups, s.nextId, g.name, g.color)) return Step{s, {}};
        return Step{s, {SaveQuick{s.groups, s.openGroups}}};
      },
      [&](const FromShell& f) {
        if (ticketOf(f.event) != s.ticket) return Step{s, {}};  // an old shell
        return applyShellEvent(std::move(s), f.event);
      },
      // ... the other messages
  }, m);
}

// The answers of the shell service.
Step<TerminalState, TerminalCmd> applyShellEvent(TerminalState s, const ShellEvent& e) {
  if (const auto* a = std::get_if<AdbdAnswer>(&e)) {
    if (!a->restarting) {  // "already running as root", "cannot run as root …"
      s.restarting.reset();
      return Step{s, {Note{s.ticket, a->text}}};
    }
    return Step{s, {Note{s.ticket, a->text},  // the old shell ends next; that is not an error
                    Note{s.ticket, "Waiting for " + *s.chosen + "…"}}};
  }
  if (const auto* b = std::get_if<AdbdBack>(&e)) {
    const bool again = s.restarting && s.restarting->shellBefore && !b->error;
    s.restarting.reset();
    if (!again) return Step{s, b->error ? std::vector<TerminalCmd>{Note{s.ticket, b->error->message, true}}
                                        : std::vector<TerminalCmd>{}};
    s.ticket += 1;
    s.phase = ShellStarting{};
    return Step{s, {Note{s.ticket, "The device is back. A new shell started."},
                    StartShell{{*s.chosen, s.cols, s.rows, s.ticket}, /*keepScreen=*/true}}};
  }
  if (const auto* end = std::get_if<Ended>(&e)) {
    if (s.restarting) { s.phase = ShellIdle{}; return Step{s, {}}; }  // expected
    s.phase = ShellEnded{end->exitCode, end->error};
    return Step{s, {Note{s.ticket, endText(*end), end->error.has_value()}}};  // "The shell ended (exit code 0)"
  }
  applySimple(s, e);  // Started, UserKnown
  return Step{s, {}};
}
```

### 4.3 View

```cpp
void ScreenView::draw(const TerminalState& s, const Dispatch<TerminalMsg>& send) {
  for (const Piece& p : m_feed.take(256 * 1024)) {
    if (p.reset) m_emu.reset();
    else if (p.isNote) m_emu.note(p.text);
    else m_emu.feed(p.bytes);
  }
  if (m_feed.waiting()) m_wake();

  const ImVec2 area = ImGui::GetContentRegionAvail();
  const CellSize size = cellsIn(area, m_cell);
  if (size != m_emu.size()) {
    m_emu.resize(size.cols, size.rows);
    send.send(ScreenSized{size.cols, size.rows});
  }

  ImGui::InvisibleButton("screen", area);  // takes the mouse and the focus
  handleMouse();  // selection, wheel, right-click menu
  const bool focused = ImGui::IsItemFocused();
  if (focused && std::holds_alternative<ShellRunning>(s.phase)) {
    std::string out;
    for (const KeyPress& k : KeyMap::pressed()) {
      if (isCopy(k) && !m_selection.empty()) { m_window.setClipboard(m_selection.text(m_emu)); continue; }
      if (isPaste(k)) { out += m_emu.paste(ImGui::GetClipboardText()); continue; }
      out += m_emu.key(k.key, k.mods);
    }
    for (const std::string& t : typedText()) out += m_emu.text(t);
    out += m_emu.takeAnswers();  // the shell's questions, such as the cursor position
    if (!out.empty()) {
      m_scroll = 0;  // back to the bottom
      m_selection.clear();
      send.send(Typed{std::move(out)});
    }
  }
  drawCells(area, focused);  // runs of one style; the selection; the cursor
  if (focused) m_window.redrawWithin(500);  // the blink
}
```

### 4.4 Desktop wiring

```cpp
int main() {
  auto window = ui::Window::create({"Terminal"});
  platform::SocketTransport transport{...};
  platform::ProcessServerLauncher launcher{...};
  auto loop = platform::ProgramLoop::make().value();
  device::AdbDeviceService devices{loop->router(), transport, launcher, {}};

  terminal::Feed feed{4 * 1024 * 1024};
  terminal::ShellService shell{loop->router(), feed, window->waker()};
  const auto running = loop->start();  // after the features: it stops first
  auto store = kvstorage::Store::open(backend);
  terminal::TerminalEffects effects{shell, devices, feed, store};
  terminal::TerminalSource source{shell, devices, window->waker()};
  mvu::Runtime<terminal::TerminalUpdate> runtime{
      terminal::QuickSettings::read(store), effects, {source}, window->waker()};

  terminal::Emulator emulator{80, 24, 10000};
  terminal::TerminalView view{emulator, feed, *window};

  while (window->frame([&] {
    runtime.step();
    view.draw(runtime.state(), runtime.dispatcher());
    store.tick(Clock::now());
  })) {}
  store.flush();
}
```

The web wiring is the same, with `BrowserTransport`, no launcher, the `localStorage` backend, and `emscripten_set_main_loop_arg` in place of the `while` loop.

### 4.5 The saved quick commands

`QuickSettings` reads and writes the section `terminal.quick`. A group and a command are records, because a record cannot hold a list. The text of `terminal.quick.toml` on desktop:

Version 1 kept the name of a mark color, such as `teal`. Version 2 keeps the name of a user color. The app reads an old name as the user color in its place.

```toml
version = 2
open = [1]

[[groups]]
id = 1
name = 'group 1'
color = 'blue'

[[groups]]
id = 2
name = 'group 2'
color = 'green'

[[commands]]
group = 1
label = 'command 1'
command = 'echo "This is a command"'

[[commands]]
group = 2
label = 'another group-cmd'
command = '''
cd /data/local/tmp
ls -la
'''
```

- The order of the records is the order in the quick bar.
- A command whose group is not there is dropped. A group with no commands stays.
- The ids are read as they are. `nextId` is one more than the largest id.

## 5. Tests

This section lists how each part is tested.

| Part | How |
|---|---|
| `ShellPacket` | Unit tests with bytes: each packet id, a packet cut at each place, two packets in one read, a window size packet, an empty stdin packet |
| `AdbDeviceLink` as `ShellLink` | Tests with a fake ADB server, as for `DeviceLink`: the service text of `openShell`, the first window size packet, the `root:` answers, a wait that times out |
| `Emulator` | Unit tests with bytes, with no window: text and line wrap, colors and attributes of SGR (16, 256 and RGB), a wide character, the alternate screen and back, the scrollback after 10,050 lines, a resize taller and shorter, the keys in normal and application cursor mode, bracketed paste on and off, the answer to a cursor position question, a note between two pieces of output |
| `Scrollback` | Unit tests: the ring at its limit, a line with runs and a wide character, memory of 10,000 lines of 120 columns under 10 MB |
| `Selection` | Unit tests: a drag across rows, a word, a line, a selection into the scrollback, spaces at the end of a row |
| `Feed` | Unit tests: the order of bytes and notes, a `reset` that drops older pieces, `take` at its limit, a `push` beyond the limit that says the feed is full, and the room that a `take` or a `reset` tells of |
| `ShellUpdate` | Pure tests of the steps, with no loop: start, a device with no `shell_v2`, a refusal of the server, no answer, an exit with a code, a device that goes away, a stop, a new start, keys and sizes before the shell opens, the gap of the sizes, a full feed, Root with each answer, a wait that times out, two restarts |
| `ShellService` | Tests on a router that the test runs, with a fake reactor: the news and the output reach the app, and a full feed holds the shell back until it is read |
| `TerminalUpdate` | Tests of messages and commands, with no threads: Start with no device, a quick command while no shell runs, a multi-line quick command, each edit of the groups and its `SaveQuick`, Root while a shell runs and while none runs, the end of the shell during Root, an answer that does not restart |
| `QuickSettings` | Unit tests: the TOML text above in and out, a command with no group, a bad color, an empty section |
| `TerminalView` | Drawn in a hidden window for each phase and for the dialog, as for logcat |
| Web | By hand, in a browser, with a device on the host. The checks go in [development.md](../../development.md) |
| A real device | By hand, with `top`, `vi`, a long `logcat -d`, Root and Unroot on the car emulator. The checks go in [development.md](../../development.md) |
