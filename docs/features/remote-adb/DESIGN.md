# Remote ADB: design

This document describes how the design meets [INTENT.md](INTENT.md). The words ADB source, local source, remote source and helper have the meanings that INTENT.md gives.

## 1. Summary

All ADB connections of the app go through one reactor, as channels to `AdbServer`. A new `TunnelReactor` wraps the `PollReactor`. With the local source, it passes all calls through. With a remote source, it sends the calls of ADB channels as requests to one helper, on the helper's input and output. The code that uses channels does not change.

The app opens no port.

### 1.1 Decisions

- The user switches, on the Settings page. A plugin only registers a source.
- A switch closes all ADB channels. The retry rules that the features have do the rest.
- The app never changes the source by itself.
- The app moves ADB bytes. It does not know the protocol between the helper and its server.
- ADB bytes do not go into Lua.

## 2. Lua API

```lua
plugin.registerAdbSource{
  id = "lab",              -- unique in the plugin; the rules of an option key
  title = "Lab server",    -- the choice on the Settings page
  connect = function()     -- runs as a task, and can wait
    local server = options.get("server")
    local h = helper.spawnProcess("bin/lab-tunnel", {})
    h:write(string.pack("<s4", server))  -- any format that the helper reads
    return h
  end,
}
```

- The call is valid in the load phase only.
- The app calls `connect` when the user picks the source. It also calls `connect` when the selected source registers, at start and after a reload.
- `connect` returns a helper of `helper.spawnProcess`. The app then owns its input and output. A later call to the helper's methods is an error, except `running()`.
- An error in `connect` goes to the plugin log. The source is then not connected.
- The helper counts in the limits of helpers. Its error output goes to the plugin log.
- When the plugin reloads or stops, the helper ends.
- A plugin that fails in `connect` stays on. The user can pick the source again.
- `plugin.registerAdbSource` is `nil` on the web.
- A plugin can return the same helper for a [mirror source](../shared-mirror/DESIGN.md#31-lua). The helper then ends when no source uses it. The app runs one `connect` of a plugin at a time, so the second can find the helper of the first.

## 3. The protocol

A frame on the helper's input and output is:

```
[u32 length, little-endian] [a Message of that length]
```

The message is a FlatBuffers table of [tunnel.fbs](../../../modules/platform/schema/tunnel.fbs), with the identifier `IVTN`: a channel number, and a body that is one member of a union. The app gives the numbers and does not use a number again.

| Request | Fields | Reply |
|---|---|---|
| `Hello` | none, channel 0 | `Status`, now and at each change |
| `Open` | none | `Opened`, or `Failed` |
| `Write` | `data`, at most 64 KiB | `Written`, or `Failed` |
| `Receive` | `most`, the most bytes | `Data`, or `Failed` |
| `Close` | none | none |

| Reply | Fields |
|---|---|
| `Opened` | none |
| `Written` | none |
| `Data` | `data`: 1 byte up to the asked number. No bytes: the connection ended |
| `Failed` | `reason`, text |
| `Status` | channel 0. `connected`: whether the helper reaches its server |

A channel can also go to a service of the helper, and not to its ADB server:

| Message | Fields | From |
|---|---|---|
| `OpenService` | `service`, a name | The app, in place of `Open`. No reply |
| `Payload` | `data`: one message of the service | Both sides |

The service has messages of its own, which the tunnel does not know. Now there is one service, the [shared mirror](../shared-mirror/DESIGN.md#32-the-protocol). A helper that serves only ADB gets none of these. A helper answers with `Failed` to a service that it does not have.

The schema can grow: a table gets new fields at its end, and the union gets new members at its end. Each side passes over a member that it does not know. A helper in another language makes its code with `flatc`.

Rules:

- A channel is one connection to the ADB server of the remote source.
- A channel has at most one `Write` and one `Receive` without a reply. `Close` can come at any time.
- After `Failed`, or `Data` with no bytes, the channel is closed. The app can ignore later replies for it.
- The helper replies to `Open` when it can. It can hold the reply while it connects to its server.
- The first request is `Hello`, which the app sends when it takes the helper. The helper sends nothing before it.
- After `Hello`, the helper sends `Status` with its state, and again at each change. It shows as connected only after it says so.
- The helper ends when its input ends.

The `Write` reply gives the flow control from the app to the server. `Receive` gives it from the server to the app: the app does not ask while a channel is paused.

## 4. High-level design

```mermaid
flowchart LR
  F["features: devices, logcat, mirror, terminal"] --> T["TunnelReactor"]
  T -- "local source, and all processes" --> P["PollReactor"]
  T -- "remote source: requests on the helper's channel" --> P
  P --> S["local ADB server"]
  P <--> H["helper"]
  H <--> R["remote ADB server"]
```

### 4.1 Connect

```mermaid
sequenceDiagram
  participant U as Settings page
  participant H as Plugin host
  participant L as Lua
  participant T as TunnelReactor
  participant X as Helper
  U->>H: ADB source = lab
  H->>T: effect UseAdb(remote)
  T->>T: close all ADB channels
  H->>L: connect()
  L->>X: spawnProcess, write configuration
  L-->>H: helper
  H->>T: effect ServeAdb(helper's channel)
  T->>X: hello
  X-->>T: status
  T->>X: open, write, receive
  X-->>T: opened, written, data
```

Between `UseAdb` and `ServeAdb`, and when the helper does not run, an `open` of an ADB channel ends with `Closed` and the reason.

### 4.2 Start

The app reads the saved source before the loop starts. If it is remote, the `TunnelReactor` starts in the remote state. No connection goes to the local server before the plugin loads.

If the plugin of the saved source is missing, off or broken, the source stays remote and not connected. The choice stays in the list, marked as missing.

## 5. Low-level design

### 5.1 `TunnelReactor` (modules/platform, desktop)

It is a `ports::Reactor`, and also the sink of the reactor that it wraps.

```cpp
class TunnelReactor final : public ports::Reactor, private ports::IoSink {
 public:
  explicit TunnelReactor(std::unique_ptr<ports::Reactor> i_inner);
  // ports::Reactor, on the loop's thread.
  void useAdb(bool i_remote) override;  // remote: not connected until served
  void serveAdbFrom(ports::ChannelKey i_helper) override;  // a process
  void serveFrom(const std::string& i_service,
                 std::optional<ports::ChannelKey> i_helper) override;
  // AdbServer channels go by the source, HelperService channels to the helper
  // of the service. Other channels pass.
};
```

- `useAdb` closes each open ADB channel. `Closed`, with the reason, comes from the next `wait`, as each event of a reactor does.
- After `serveAdbFrom`, the reactor takes the output and the `Sent` events of the helper's channel. Its error output and its `Closed` go on to the owner, the helper hub.
- When the helper's channel closes, each remote channel closes.
- `send` splits bytes into `write` requests of at most 64 KiB, one at a time. `Sent` comes when all are written.
- While a channel reads, one `receive` of 64 KiB is open. `pauseRead` stops the next one. Data that comes for a paused channel waits for `resumeRead`.
- A frame that is not a message of the schema, or longer than 1 MiB, ends the helper.

The frame code is a class with no I/O, so that tests can use it alone.

### 5.2 Other parts

| Part | Change |
|---|---|
| `modules/plugin/lua` | `plugin.registerAdbSource` |
| `modules/plugin/host` | Keeps the sources. Runs `connect`. Takes the returned helper |
| `modules/plugin/helper` | Posts `UseAdb`. Posts `ServeAdb` once the helper is open and what the plugin wrote has gone |
| `modules/io` | The effects `UseAdb` and `ServeAdb`, which the router gives to the reactor |
| Settings page | The app adds the part **Connection**, with one option of kind choice, in a window that can run helpers. The options module does not change |
| Settings storage | Section `connection`, key `source`: `local`, or `plugin/id` |
| `modules/menu-bar` | The chip: none, `Remote ADB: Loading...`, `Remote ADB: On`, `Remote ADB: Fail` |

## 6. The example: `remote-backend`

[examples/remote-backend](examples/remote-backend) is a plugin whose helper is a Python script, [tunnel.py](examples/remote-backend/tunnel.py), with [tunnel_generated.py](examples/remote-backend/tunnel_generated.py) and [mirror_generated.py](examples/remote-backend/mirror_generated.py), the code that `flatc` makes of the two schemas. A test fails when a file is not of its schema as it is now. The script names its packages in its head (PEP 723), so `uv run --script` gets them on the first run.

It reaches the backend of the v3 remote client: one PacketMux session over WebSocket, WebRTC, or WebRTC with a WebSocket fallback, with no login and no token. It keeps trying when the backend is away, also after the backend ended the session in order, because the app does not start a helper again. It gets its values as arguments, from the options of the plugin:

| Option | Default | Argument |
|---|---|---|
| Backend URL | `http://127.0.0.1:7878` | `--server` |
| Transport | `websocket` | `--transport` |
| Verify the certificate | off | `--verify-tls` |
| uv | `uv` | none: the program that runs the script |

With the certificate not verified, another machine on the network path can read or change the traffic of an `https` backend.

To try it, copy the folder into a plugin folder of the app. An app that does not start from a terminal can need the full path of `uv`.

## 7. Limits

- The chip shows what the helper says. A server that cannot be reached, such as with a wrong address, stays at `Loading...`; the reason is in the plugin log.
- The mirrors and the terminal wait 30 s for a device. A source that needs more time leaves them for the user to start.
- With a remote source, the device watch can still run `adb start-server` on this machine after a failed connection. This does no harm.

## 8. Tests

| Test | What it shows |
|---|---|
| Frame code | Each frame goes out and comes back, also in parts. Bad frames are refused |
| `TunnelReactor` with a fake inner reactor | Open, write, receive, pause, close, switch, end of the helper |
| Lua and host | Registration, `connect`, a missing source, reload |
| By hand | With a real helper and device: switch both ways, start with a remote source, stop the server, push a large file, on macOS and Windows |

The speed of `receive`, with one request at a time on each channel, must be measured with a real device. The target is that USB stays the limit.
