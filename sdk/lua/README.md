# Plugin kit

This kit is for people who write plugins for Integrated Viewer. A plugin is a folder with Lua files. It adds pages, cards, options and colors of log rows to the integrated app. It can also read and change the configuration of the app. You do not need the source code of the app.

AI agents must also read [AGENTS.md](AGENTS.md).

## 1. Contents

| Path | Contents |
|---|---|
| [types/](types/iv-plugin.lua) | All calls of the plugin API, for the editor and the check. `iv-names.lua` has the names of the keys and the icons |
| [template/](template) | The first files of a plugin repository |
| [examples/](examples) | Small plugins that you can copy |
| [pack.py](pack.py) | Makes the pack of a plugin |
| [AGENTS.md](AGENTS.md) | Rules for AI agents |

The types are the only list of the calls. This file does not repeat them.

| Example | Shows |
|---|---|
| [card](examples/card/main.lua) | A card on each mirror: a key, a shell command, a slider and an option |
| [helper](examples/helper/main.lua) | A page that starts a Python program and reads its answer |
| [app-manager](examples/app-manager/main.lua) | A page with a list, a filter field and shell commands |
| [search-groups](examples/search-groups/main.lua) | Colors in the rows of the log and of the search results |
| [tag-suggestions](examples/tag-suggestions/main.lua) | Suggestions in the Tag field, and a panel on the Logcat page |
| [remote-logs](examples/remote-logs/README.md) | Logs of a server: a download with progress, a remote engine, and the **Save** of each |

## 2. Where plugins run

| Target | Plugins |
|---|---|
| Integrated app, desktop (macOS and Windows) | Yes |
| Integrated app, web (`integrated-web/index.html`) | Yes |
| Logcat app (`logcat-web/index.html`), VSCode, command line | No |

## 3. Start a plugin repository

Keep your plugins in a repository of your own, with one folder for each plugin. The repository can be private.

1. Make an empty folder.
2. Copy the contents of `template/` into it. Include the files whose names start with `.`.
3. Copy this kit into the folder `kit/`.
4. Give `hello/` a new name, and change `name` and `title` in its `plugin.toml`.

The result has this form:

```text
my-plugins/
  .luarc.json      tells the editor and the check where the types are
  .gitignore
  AGENTS.md        sends an AI agent to kit/AGENTS.md
  CLAUDE.md
  kit/             the copy of this kit
  recorder/        one plugin
    plugin.toml
    main.lua
    bin/
```

## 4. The manifest

Each plugin has the file `plugin.toml` at its top.

```toml
name = "recorder"                     # a-z, 0-9 and "-". No two plugins have the same name
title = "Issue recorder"              # optional
entry_point = "main.lua"              # one of the files
files = ["main.lua"]                  # the Lua files
assets = ["bin/record.sh"]            # optional: all other files
```

- The app uses only the files that the manifest lists.
- A path is relative to the plugin folder. Its parts have letters, digits, `.`, `_` and `-` only.
- The manifest accepts no other key.

## 5. Check a plugin

The check reads the Lua files and the types. It finds calls that do not exist, wrong types, unknown icon names and libraries that plugins do not have. It does not run the plugin.

In VSCode, install the extension **Lua** by sumneko. Open the repository folder. The editor shows the problems.

On the command line, use `lua-language-server`:

```sh
lua-language-server --check=. --checklevel=Warning
```

The check does not find all errors. For example, it does not find a wrong key in the table of `ui.Button`. So you must also run the plugin in the app.

## 6. Run a plugin

1. Start the desktop app with your repository folder:

   ```sh
   iv_integrated_desktop --plugins path/to/my-plugins
   ```

2. Open the page of the plugin from the rail. For a card, start a mirror and press **Plugins**.
3. Open **Settings > Extensions**. It shows each plugin, its errors and its log. `print` writes to this log.
4. After a change, press **Reload**.

## 7. Make a pack

A pack is one zip file with the name `<name>.ivplugin`. Make it with Python 3.11 or later:

```sh
python3 kit/pack.py recorder
```

The pack goes to `dist/`. It has the manifest and the files that the manifest lists, and no other file.

## 8. Install a plugin

**Warning:** a plugin can start programs with your rights. Those programs can read your files and use the network. Install only plugins that you trust.

On desktop, put the pack, or the plugin folder, into the `plugins` folder of the settings folder:

| System | Folder |
|---|---|
| macOS | `~/Library/Application Support/IntegratedViewer/IntegratedViewer/plugins` |
| Windows | `%APPDATA%\IntegratedViewer\IntegratedViewer\plugins` |

Then press **Reload** in **Settings > Extensions**. A plugin of this folder replaces a plugin of the app that has the same name.

On the web, the website gives the plugins. It serves each pack or plugin folder, and lists the URLs before the app starts. A URL without a `/` at its start is relative to the folder of the page:

```js
window.ivPlugins = ['plugins/recorder.ivplugin'];
```

### Arguments from the website

The website can also give values to a plugin, such as the ticket in the address of the page. It gives them by the name of the plugin:

```js
const ticket = new URLSearchParams(location.search).get('ticket');
if (ticket) window.ivPluginArgs = {'remote-logs': {ticket}};
```

The plugin reads them from `plugin.args`:

```lua
plugin.onStart(function()
  if plugin.args.ticket then
    print("open", plugin.args.ticket)
  end
end)
```

- Each value is a string of at most 4096 bytes. A plugin can have 32 of them.
- On desktop, and in a tab that **New window** opened, `plugin.args` is empty.
- Any person can make a link with any values. Check a value as you check text that the user types. Do not put a password or a token in an argument.

To show a page of your plugin after such a start, call `plugin.showRailPage("id")` in a task.

## 9. Share the source code

- Keep the source code in the plugin repository. Do not commit `dist/`.
- Give users the pack. Give other authors the repository.
- For each release, make the pack again from a clean copy of the repository.
- Add a license file to the repository if other people can use your code.

## 10. Helper programs

A plugin can start a helper for work that Lua cannot do. See the [helper example](examples/helper/main.lua).

- On desktop, `helper.spawnProcess` starts a program. On the web, `helper.spawnWorker` starts a `.js` file as a Worker.
- The plugin and the helper exchange bytes through the standard input and output of the helper.
- A helper must end when its input closes.
- A script needs its interpreter on the computer of the user. Tell the user which one.
- For a native program, keep the source code and the build script in the repository. Put only the built programs in the pack, for example in `bin/macos/` and `bin/windows/`. Use `system.platform` to select one.

## 11. Change the configuration

A plugin can read and change the configuration of the app. For example, it can give your team the same filters, or move the filters of another tool into the app.

- `config.get()` gives the configuration as the text of a configuration file. **Export** in the app gives the same text.
- `config.apply(text)` writes the text of a configuration file into the configuration.
- `dialog.pickFile()` lets the user pick a file of another tool.
- `storage.set` and `storage.get` keep what your plugin must remember.

To learn the keys of the text, make the sets and the settings in the app. Then export them and read the file.

```toml
format = 1                  # necessary

[[filter-sets]]
name = 'Team'               # the set with this name is replaced
on = true

[[filter-sets.filters]]
kind = 'positive'
name = 'Car service'
tag = '^CarService'

[[quick-groups]]
name = 'Team'

[[quick-groups.commands]]
label = 'Restart'
command = 'am force-stop com.example'

[settings.'ui.theme']
theme = 'dark'              # applies at the next start
```

A plugin that applies values at each start forces them. To set defaults only one time, keep a mark in the storage:

```lua
plugin.onStart(function()
  if storage.get("done") then return end
  local text = assets.read("defaults.toml") -- in `assets` of plugin.toml
  if text and config.apply(text) then
    storage.set("done", true)
  end
end)
```

## 12. Versions

The app has one plugin API, and the manifest has no version. An older app cannot tell the user that a plugin needs a newer app.

- Copy the kit from the same version of the app that your users have.
- After an update of the app, replace `kit/` and run the check again.
- Tell your users which version of the app your pack needs.
