# Configuration and filter sets: intent

The user can keep several named sets of filters, and turn each set on or off. The user can write the configuration of the app to one file, or copy its text. Another app reads it from the file or from the pasted text. A plugin can read and change the configuration, for example to give defaults, to keep it in another place, or to convert the configuration of another tool.

The mockup is [filter-sets](../../ui-mockup/filter-sets/index.html).

## 1. Why

This section gives the reasons for the feature.

- One filter list mixes the filters of all tasks. A user who changes the task must check and clear many boxes.
- Some filters belong together, such as the filters that hide the noise of an engineering build. The user wants one switch for them.
- A team cannot share filters. Each person types them again.
- A new machine starts with no configuration.
- A team cannot give its own defaults, or move from another tool, unless the C++ code changes.

## 2. Terms

This section gives the words that this feature uses. The words of the [logcat settings](../logcat-settings/INTENT.md) and of the [engine filters](../engine-filters/INTENT.md) have the same meaning here.

| Term | Meaning |
|---|---|
| filter set | A list of filters with a name and a switch. |
| active filter | A checked filter in a filter set that is on. |
| configuration | The choices of the user that another app can use, such as the filter sets and the theme. |
| state | What the app keeps only to look as it did before, such as the recent values or an open panel. |
| part | One named group of the configuration, such as **Filter sets** or **Appearance**. |
| configuration file | A TOML file with one or more parts. |
| staging window | The window that shows what an import holds, before the user applies it. |

## 3. What the user gets

This section describes what the user sees. The feature is on desktop and web. VSCode does not have it: it keeps one filter list, as now.

### 3.1 Filter sets

- The **Filters** tab shows the filter sets, one below the other.
- Each set has a header: an arrow that opens or closes the set, a switch, the name, the number of filters, a button that adds a filter, and a menu.
- A set that is off keeps the check boxes of its filters. Its rows are dim.
- **New set** adds an empty set that is on. The user gives it a name.
- The menu of a set has **Rename**, **Move up**, **Move down**, **Export…** and **Delete**. A delete of a set that has filters needs a confirmation.
- The filter dialog has a **Set** drop-down. To move a filter to another set, the user changes the set there.
- The **all** box at the top turns all sets on or off.
- The quick filter and the search are not part of a set.
- At the first start with filter sets, the filter list of the user becomes the set **My filters**, which is on.
- The bookmarks stay below the filter sets, as now.

### 3.2 Export

- The user can export filter sets from the menu of a set, or from the menu of the **Filters** tab.
- The user can export groups of quick commands from the dialog **Manage quick commands** of the terminal.
- The user can export any part from the **Configuration** section of the Settings page.
- The user picks the sets, groups or parts first. Then:
  - **Export…** writes a file. On desktop, the app asks where to save it. On the web, the browser downloads it.
  - **Copy text** puts the text of the same file on the clipboard. The user can paste it into a chat or a note, and another user can paste it in **From text**.

### 3.3 Import

**Import…** is in the menu of the **Filters** tab, in the dialog **Manage quick commands**, and on the Settings page. It is the same window in all three places.

The window has two tabs:

- **From file.** The user picks a configuration file.
- **From text.** The user pastes the text of a configuration file, and presses **Next**.

Then the **staging window** shows what the file or the text holds. Nothing changes until the user presses **Apply**.

- Each filter set shows its name, its switch and its filters, with their kind and their patterns.
- Each group of quick commands shows its name and each command in full, because a command runs on the device.
- The other parts show what they change.
- The user can change the name of a set, of a filter and of a group.
- The user can leave out a set, a group or a part.

**A name that the app already has is refused.** The staging window marks that set or group, and **Apply** does not import it. The user can give it another name. So the same file, imported twice, adds nothing, if the names did not change. The app compares names only, not filters or commands.

- An added set is off, unless the user turns it on in the staging window.
- **Apply** adds the sets and the groups at once. A set that is on filters the log at once.
- The other parts change when the app starts again. The staging window says so for each one. Then the app says that a restart is necessary. On the web, it has a **Reload** button.
- A change that the user makes before the restart does not undo the import.
- In these other parts, a value in the file replaces the value of the app. A value that is not in the file stays.
- Text that is not valid changes nothing. The window shows the line of the error.

### 3.4 Plugins

The app gives a plugin a few calls. With them, a plugin can give defaults, keep the configuration in another place, and convert the configuration of another tool. The app has no other support for these three uses.

| Call | What it does |
|---|---|
| `plugin.onStart(handler)` | Calls the handler once, when the app starts with the plugin |
| `dialog.pickFile()` | The user picks a file, and the plugin gets its content and its name. A cancel gives nothing. On the web, it works only soon after a click |
| `config.get()` | Gives the text of a configuration file with all parts, as an export does. A part with no sets or no groups is an empty list in the text. A setting that waits for a restart has its new value |
| `config.apply(text, options)` | Writes the text of a configuration file into the configuration. The options are not necessary |
| `config.onChanged(handler)` | Calls the handler when the configuration changes |
| `storage.set(key, value)` and `storage.get(key)` | Keeps and reads a value of the plugin |

**Apply.** An apply is not an import. It has no staging window.

- A set or a group whose name the app has is replaced. Each other set or group is added. The switches come from the text.
- A set or a group that the text does not have stays. With the option `replaceAll`, the app deletes it.
- `replaceAll` works only on the filter sets and the quick commands, and only on a part that the text has. The sets and groups then take the order of the text.
- In the other parts, a value in the text replaces the value of the app. A value that is not in the text stays.
- Sets and groups change at once. The other parts change when the app starts again, as for an import. An apply that changes nothing does not ask for a restart.
- Text that is not valid, that has an empty name or two sets with one name, or that has too many filters, changes nothing. The call gives the error.
- A part that the app cannot read is skipped. The call names it.
- The app can have two groups of quick commands with one name. An apply pairs them in their order.
- When two plugins write the same value, the last apply wins.
- An apply does not ask the user. So a plugin with a fault can replace or delete sets of the user.
- An apply does not call the `onChanged` handler of the plugin that made it. So a plugin does not answer its own change.

**Private storage.** The app keeps the values of each plugin between runs. A plugin reads only its own values. The values are not on the Settings page, and a configuration file does not hold them.

**The three uses.**

| Use | What the plugin does |
|---|---|
| Defaults | When the app starts, it applies its values once, and keeps in its storage that it did. Then the changes of the user stay. A plugin that applies at each start forces its values |
| Storage in another place | It sends the text of `config.get()` to a server, and applies the text that the server gives, with or without `replaceAll`. A helper program moves the text |
| Migration | It has its own button. It picks a file of the other tool, converts the content and applies the result |

## 4. Rules

This section lists the rules.

### 4.1 Filter sets

- The log uses the active filters as one list: the sets from top to bottom, and the filters of each set in their order. All [filter rules](../engine-filters/INTENT.md) apply to this one list. So:
  - two sets with positive filters show the lines of both,
  - a negative filter in one set also hides the lines that another set keeps,
  - the first positive filter that matches gives the line its color.
- A change of a switch that changes which lines the log shows applies with **Apply**, as a change of a check box does.
- The name of a set has 1 to 64 characters. No two sets have the same name. The case of English letters does not matter.
- All sets together hold at most 500 filters. The staging window refuses a set that does not fit.
- There is always at least one set.
- A new set, or a new name, cannot take a name that another set has. The app adds a number.
- When two windows change different sets, both changes stay. When two windows change the same set, the last write stays.

### 4.2 Names at an import

- An import compares names with no difference between large and small English letters.
- It refuses a set whose name the app has, and a group whose name the app has. It also refuses the second of two that have the same name in the file.
- An empty name is refused.
- The dialog **Manage quick commands** keeps its own rules: it can have two groups with one name.

### 4.3 Configuration and state

A configuration file can hold the configuration. It never holds state.

| Part | Configuration | State |
|---|---|---|
| Filter sets | The sets: name, switch and filters | Which sets are open in the tab |
| Log view | Lines of a message, table borders, the **Recent values** switch | The recent values, the case and regex buttons |
| Appearance | The theme | |
| Layout | The layout of the Integrated page, the alignment of each mirror | |
| Terminal | The groups of quick commands | The open groups of the quick bar |
| Plugins | The options, the plugins that are off, **Grid** or **Single**, the hidden plugins | The chosen plugin, open panels and sections, the private storage of the plugins |
| Connection | | The ADB source that the user picked |

- A plugin can mark an option as secret. An export leaves it out.
- A configuration file does not hold plugins. It holds only their options, and only those of the plugins that are on when the user exports.

### 4.4 Files

- A configuration file is TOML that a person can read and edit. A regular expression stays as the user wrote it.
- Each part has a version. The app skips a part from a newer build, and the dialog says so.
- A file that is not valid changes nothing. The app shows the line of the error.
- An app with no terminal skips the quick commands, and the staging window says so.
- The app ignores a part or a value that it does not know. It skips a filter with a kind that it does not know.
- A filter with a pattern that is not valid comes in as it is. **Apply** names it, as now.

## 5. Targets

This section gives the targets.

| Item | Target |
|---|---|
| Filters in all sets together | At least 200 |
| Time to read the settings when the app starts, with 200 filters | Less than 5 ms |
| Time from the pick of a 100 KB file to the staging window | Less than 100 ms |

## 6. Not in this feature

This section lists work that this feature does not do.

- A lock on a value. The user can always change it, but a plugin can write it again.
- Rules for how the app and a server agree, such as a merge. The plugin and its server decide them.
- A change of the other parts with no restart.
- Replacing a filter set or a group by an import. The user deletes the old one, or gives the new one another name.
- An update of one window when another window changes the configuration.
- A safe store for secrets.
- Filter sets, export, import and the plugin uses in VSCode.
- Export of bookmarks and recent values.
