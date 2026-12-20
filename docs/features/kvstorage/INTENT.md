# Key-value storage: intent

The viewer keeps the settings of the user between runs. A setting is a value
that the user chooses once and expects to see again, such as the width of a
column. Each feature keeps its own settings. All features use one storage
module, `kvstorage`, on all targets.

This document uses these words:

| Word | Meaning |
|---|---|
| setting | One value that the viewer keeps between runs |
| key | The name of one setting, such as `wrapLines` |
| section | A named group of settings. Each feature has one or more sections, such as `logcat.filters` |
| store | All the sections of one profile |
| profile | One set of settings. A target has one profile, `default`. More profiles can come later |
| backend | The part of each target that reads and writes the text of a section |

## 1. What the user gets

This section describes what the user sees.

- **The viewer keeps settings.** A setting that the user changes is there after
  the user closes and opens the viewer again.
- **The settings files are easy to read.** On desktop, each section is one TOML
  file. The user can open the file in a text editor and change it.
  - A regular expression stays as the user wrote it. The file does not double
    the backslashes, and it does not escape the quotes. For example:
    `include = '\d+\s"(\w+)"'`.
  - The file can hold comments. The viewer keeps the values, but it does not
    keep the comments when it writes the file again.
- **A bad file does not stop the viewer.** If the viewer cannot read a section,
  it uses the default values for that section. It keeps a copy of the bad text
  with the name `<section>.bad`. The other sections do not change.
- **The viewer ignores a value of the wrong type.** If a value has the wrong
  type, such as text where a number must be, the feature uses its default value.
- **A new build does not delete settings of an older or newer build.** The
  store keeps each key that it reads, also a key that no feature uses.

## 2. Where the settings go

This section says where each target keeps the settings.

| Target | Where | Notes |
|---|---|---|
| Desktop | `<settings folder>/profiles/default/<section>.toml` | The settings folder is the folder that the system gives to applications for their settings. On macOS, it is in `~/Library/Application Support`. On Windows, it is in `%APPDATA%`. |
| Web | The `localStorage` of the website, one entry for each section, with the name `iv:default:<section>` | Each website has its own `localStorage`. So the settings of the viewer on one website are not on another website. |
| VSCode | The `globalState` of the extension, one entry for each section, with the same names as on the web | The settings are the same for all VSCode windows of the user. |
| Command line | None | `iv_cli` does not keep settings. |

All targets use the same TOML text for a section. So a section that the user
copies from one target works on another target.

## 3. Rules

This section lists the rules for the store.

- The store has one level of sections. A section holds keys. A key holds a
  value. A value cannot hold a section.
- A value is text, a whole number, a decimal number, or true or false. A value
  can also be a list of these types, or a list of records.
- A record is a group of named fields, such as one filter. A field holds text,
  a whole number, a decimal number, or true or false. A record cannot hold a
  list or a record.
- The name of a section uses only lowercase letters, digits, `.` and `-`. The
  first part of the name is the module, such as `logcat` in `logcat.filters`.
- The name of a key uses only letters, digits, `_` and `-`.
- Each section has a version number, as the key `version`. A feature cannot use
  `version` as the name of a setting.
- Each feature reads only its own sections. It writes only its own sections.
- A write to one section does not change the other sections.
- When two windows or tabs change the same setting, the last write is the one
  that stays. A change to one setting does not undo a change to another
  setting, also when the other setting is in the same section.

## 4. Targets

This section gives the targets for speed and size.

| Item | Target |
|---|---|
| Time to read all sections when the viewer starts | Less than 5 ms |
| Delay from the last change to the write | 0.5 s |
| Changes lost when the viewer closes normally | None |
| Changes lost when the viewer crashes | At most the changes of the last 0.5 s |
| Size of one section | At most 64 KB |
| Size that the library adds to the web build | Less than 100 KB, after compression |

## 5. Not in this feature

This section lists work that this feature does not do. A later feature can add
it.

- Settings for each project or each log file.
- More than one profile, and a way to choose a profile.
- Settings that belong to the machine and not to the user, such as the path to
  `adb`.
- A window that shows all the settings.
- A live update. A window or tab does not show the change of another window or
  tab before it starts again.
