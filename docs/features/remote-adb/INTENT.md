# Remote ADB: intent

This file says what the user and the author of a plugin get when a plugin can give the app another source of ADB.

Now the integrated desktop app reaches only the ADB server of its own machine. A team with devices in another place cannot use them from the desktop app.

After this feature, a plugin can offer a remote source. The user picks it on the **Settings** page. The devices, the logs, the mirrors and the terminal then use it.

The app gives only the means to switch. The plugin and its helper decide how to reach the remote devices: the network, the protocol, the sign-in, and how the helper gets to the machine.

| Term | Meaning |
|---|---|
| ADB source | Where the app gets ADB: **Local**, or a remote source of a plugin |
| local source | The ADB server of this machine |
| remote source | A source that a plugin registers. A helper of the plugin serves it |
| helper | A program that a plugin starts, as in the [plugin platform](../plugin-platform/INTENT.md) |

## 1. What the user gets

### 1.1 The choice

- The **Settings** page has a part **Connection**, with one option, **ADB source**.
- Its choices are **Local** and each remote source that a plugin registers.
- Only the user changes it, and only on this page. A plugin cannot change it.
- The server address, the login and other values are options of the plugin, in the part of the plugin.

### 1.2 The chip

- With a remote source, the menu bar shows a chip beside its title. With no title, the chip is at the left end.
- **Remote ADB: Loading...**: the source connects, or the connection to its server dropped and the helper tries again.
- **Remote ADB: On**: the helper says that it reaches its server.
- **Remote ADB: Fail**: the source did not start, its helper ended, or its plugin is missing, off or broken.
- With the local source, there is no chip.

### 1.3 A switch

- All open connections to devices end.
- The device list, the mirrors and the terminal recover as they do after a lost connection.
- A running log stream stops. The user starts it again.

### 1.4 Between runs

- The app starts with the source of the last run, and connects to it.
- A new window also starts with the last saved source.

### 1.5 When the remote source fails

- The app stays on the remote source. It never changes to **Local** by itself, so the user does not take local devices for remote ones.
- To connect again, the user picks **Local** and then the remote source.
- What the helper writes to its error output is in the plugin log.

## 2. What the author of a plugin gets

- One call, `plugin.registerAdbSource`, which names the source and starts its helper.
- A small protocol between the app and the helper: four requests that carry ADB, and the state of the connection. A helper can be in any language.

## 3. Targets

| Target | Feature |
|---|---|
| Integrated app, desktop | Yes |
| Integrated app, web | No. The host page already gives the devices |
| Logcat app, VSCode, command line | No |

## 4. Out of scope

- How a helper reaches the remote devices.
- How a helper is downloaded, updated or checked.
- The `adb` command line. It cannot use a remote source, because the app opens no port.
- Two sources at the same time in one window.
- The number of connections that a server permits. The integrator sets this.
