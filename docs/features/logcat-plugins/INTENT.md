# Logcat plugins: intent

A plugin can take part in filtering, and it can have a panel on the Logcat page. The first plugin that uses this is the **PID finder**: the user types a tag or a package in the PID field, and gets its PIDs.

The mockup is [logcat-plugins](../../ui-mockup/logcat-plugins/index.html).

## 1. Why

This section gives the reasons for the feature.

- A PID or a TID is hard to filter by. The user knows the name of a tag or a package, not its number. The number changes at each start of the process.
- A tag filter shows only the lines of that tag. A PID filter shows all that the process logged.
- The rules that find a PID are often special to one platform. They belong in a plugin, which a team can change with no C++.
- The Logcat page has no place for the UI of a plugin.

## 2. Terms

This section gives the words that this feature uses. The words of the [plugin platform](../plugin-platform/INTENT.md) and of the [logcat settings](../logcat-settings/INTENT.md) have the same meaning here.

| Term | Meaning |
|---|---|
| ID field | The PID field or the TID field, in the quick filter or in the filter dialog. |
| word | The part of the text at the cursor, between two of the characters `\|`, `(`, `)`, `^` and `$`, or the ends of the text. |
| suggestion | A row that a plugin puts in the drop-down of a field. |
| pick | A click on a suggestion, or Enter on the selected one. |
| field listener | The function of a plugin that runs when the user changes the text of a field. |
| logcat panel | The UI of a plugin in the **Plugins** tab. |

## 3. What the user gets

This section describes what the user sees.

### 3.1 Suggestions in the ID fields

- The user types a part of a name in an ID field. The PID field finds tags and packages. The TID field finds tags.
- The drop-down shows the names that match, each with the number of its PIDs or TIDs.
- A pick replaces the word at the cursor. The rest of the text stays. For example, `^702$|activity` becomes `^702$|^1320$|^2201$`.
- A pick writes whole numbers, such as `^1320$`. A plain `1320` also matches the PID `13201`.
- A pick applies the quick filter at once. In the filter dialog, a pick only changes the text.
- After a pick, the field keeps the keyboard. The user can type `|` and add more.
- When the word is the full name of a tag or a package with more than one PID, the drop-down also shows each PID as a row of its own.
- The recent values stay in the drop-down, above the suggestions. The user can turn them off (section 3.7).
- The keys are those of the recent values: Down and Up select, Enter picks, Escape closes.

### 3.2 Matching

- The matching is that of the [recent values](../logcat-settings/INTENT.md), section 2. A value matches when it has all the characters of the word in the same order.
- A value that misses one or two characters shows with the chip **Did you mean**. For example, `ActivityMnaager` finds `ActivityManager`.
- The best matches come first. When not all matches show, the last line says how many there are, such as "20 of 134 match. Type more to narrow."

### 3.3 When an ID field applies

Now the quick filter applies after a pause in typing. In an ID field, that would empty the log while the user types a name. So a plugin can hold the text of a field: the pause then does not apply it.

- The PID finder holds an ID field while its text has a letter.
- It also holds the field while the text has an empty part beside a `|`, as in `1320|`. That text matches every line.
- Enter, a pick, or a click outside the field applies the text as it is. A plugin cannot stop that.
- With the PID finder off, the quick filter applies as it does now.

### 3.4 Where the PIDs come from

| Name | Source | How sure |
|---|---|---|
| Tag | Every line that has the tag, in all the lines of the log | Exact |
| Package | The lines `Start proc <PID>:<process>` in the log | A guess. The heading in the drop-down says so |

- The process `com.foo:remote` belongs to the package `com.foo`. A pick of the package gives the PIDs of all its processes.
- A package that started more than once has more than one PID. A pick gives all of them.
- A process that started before the log has no such line, so its package does not show. The user can type one of its tags.
- Android can give the PID of an ended process to a new one. The filter then shows the lines of both. This is accepted.
- The TID field does not find packages. All the TIDs of a package show the same lines as its PIDs, so the PID field does that.
- The source is the log only, for files and for streams. The plugin does not ask the device.

### 3.5 The Plugins tab

- The side panel gets a third tab, **Plugins**, while at least one plugin has a logcat panel. The other tabs become **Files** and **Filters**, because the names of now do not fit beside a third tab.
- Each logcat panel is one section, with the title of the plugin. A click on the title opens or closes the section. The whole tab scrolls.
- A section starts closed. When there is only one section, it starts open.
- A drop-down at the top has a check box for each plugin. It hides the sections that the user does not want. A new plugin is shown.
- The app keeps the open sections and the hidden sections between runs.
- A plugin that fails shows its error in its section, with **Reload**.
- The selected line stays under the tab, as in the other tabs.

### 3.6 The PID finder

- The PID finder ships with the integrated app and with the logcat apps.
- It gives the suggestions of 3.1 to 3.4.
- Its logcat panel lists the processes with the most lines: the PID, a name and the number of lines. The name is the package. If the log does not have the start of the process, it is `tag:` and the tag with the most lines. A header names the three columns. A double click adds the PID to the quick filter, and a single click does nothing.
- The panel has a search field. It looks through all processes, not only those in the list, and the list changes while the user types. Digits find the PIDs that have them. Other text finds the names in the list by a fuzzy match, the best first. Names with a typing mistake show only if no name has the whole text.
- The user can turn it off on the Settings page, as each plugin.

### 3.7 Recent values can be turned off

Some users do not want the recent values. So the Logcat part of the Settings page gets the switch **Recent values**. It is on by default.

- The switch is for the quick filter and the search field, in the Logcat page and in the logcat widget.
- While it is off, the app does not show recent values, and it does not add new ones.
- The values from before stay in the settings. They show again when the user turns the switch on.
- While it is off, a field with no suggestions of a plugin has no drop-down.
- The recent values are a part of the app, not a plugin. VSCode has them too, and it runs no plugins.

## 4. What the author of a plugin gets

This section describes what a plugin can do.

- **Listen to a field.** The function gets the name of the field, the text and the cursor. The fields are PID, TID, Tag and Message.
- **Show suggestions.** The plugin decides what to look for, how many rows to show, and in what order. The app sets the maximum.
- **Hold a field.** The plugin stops the pause in typing from applying the text that the field has now. The next edit ends the hold.
- **Change the text.** On a pick, the plugin replaces a part of the text of that field.
- **Count lines.** The plugin asks which PIDs, or which TIDs, wrote each tag, and how many lines each one wrote. The answer covers all the loaded lines, not only those that the filters show.
- **Read lines.** The plugin asks for the lines that match a pattern, up to a maximum.
- **Match names.** The plugin gives a word and a list of names, and gets the matches of 3.2. It can use the result in its own order.
- **Set the quick filter.**
- **Add a logcat panel**, with the components that a plugin page can use.

An answer or a change that comes after the user typed more has no effect. The user never loses what they typed.

## 5. Targets

This section lists where the feature works.

| Target | Suggestions | Plugins tab |
|---|---|---|
| Integrated app, desktop and web: the Logcat page | Yes | Yes |
| Integrated app: the logcat widget | Yes | No. It has no side panel |
| Logcat apps, desktop and web, also with a remote engine | Yes | Yes |
| VSCode | No. It runs no plugins | No |

These numbers are proposals. Use a release build to measure them.

| What | Target |
|---|---|
| Suggestions after a key, when the plugin has the names | The next frame |
| Matching a word with 5,000 names | Less than 5 ms |
| Counting the tags and PIDs of 10 GB with a complete cache | A few seconds. The user can type and scroll during that time |
| Suggestions in one drop-down | 50 at most |

## 6. Out of scope

This section lists what the feature does not do. Each item can come later.

- The switch **Recent values** in VSCode.
- Packages in the TID field.
- PIDs from the device, such as from `ps -A`.
- PIDs from other lines, such as those of a crash or of the events buffer.
- A way to tell two processes with the same PID apart.
- Suggestions in the search field.
- A plugin that adds or changes filters in the filter list.
- A change of the text with no pick by the user.
- Logcat panels in other places, such as beside the log or in the row menu.
