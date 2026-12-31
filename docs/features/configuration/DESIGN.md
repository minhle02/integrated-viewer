# Configuration and filter sets: design

This design meets section 3 of the [intent](INTENT.md): filter sets, export, import and the plugin calls.

## 1. Summary

This section gives the reason for the change and the rules that the design follows.

| As is | To be |
|---|---|
| One list of filters, saved as one key | Named filter sets, each saved under its own key |
| Nothing can list the settings | The app has a catalog of the parts that a configuration file can hold |
| To move the configuration, the user copies settings files | One configuration file, as a file or as text |
| Settings are read once, at the start | Filter sets and quick commands are added at once. Other settings wait for the next start |
| Only `AppSettings` knows the record form of a filter | The store and the configuration file use the same record form |
| A plugin reads and writes only its own options | A plugin also reads and writes the configuration, and picks a file |
| A plugin keeps only values that the Settings page shows | A plugin also has private storage |
| No plugin code runs when the app starts | A plugin can register a start handler |

Philosophy:

- The engine gets one flat list of filters. It does not know sets.
- Readers of the filters see one derived list, not the sets.
- One filter set is one key of the store.
- The store and a configuration file share one record form.
- The transfer code does not know filters, commands or themes.
- Updates are pure functions. Files, the clipboard and the store are effects.
- An import adds sets and groups. It never replaces one.
- An apply replaces by name. Only its option deletes.
- Only keys in the catalog leave the app or come in.
- Defaults, storage elsewhere and migration are plugin code, not app code.
- Plugin code never changes app state while it runs.

## 2. High-level design

This section shows the parts and how the data moves between them.

### 2.1 Modules

```mermaid
flowchart TD
  shell["LogcatShell and the integrated mains"]
  window["apps: ConfigWindow and ConfigCatalog"]
  ui["config/ui: ConfigView"]
  app["config/app: ConfigUpdate, ConfigEffects, ImportReader, ExportWriter"]
  kv["kvstorage: Store, DocumentCodec"]
  logcat["logcat/app: filter sets, FilterRecords"]
  terminal["terminal/app: quick commands, QuickRecords"]
  plugin["plugin: ports, bindings, host"]
  shell --> window
  window --> ui
  window --> app
  ui --> app
  app --> kv
  window -->|filter-sets part| logcat
  window -->|quick-groups part| terminal
  logcat --> kv
  terminal --> kv
  window -->|implements the ports| plugin
  plugin --> kv
```

- `modules/config` is new. It has `app` and `ui`.
- `config` does not depend on `logcat` or `terminal`. The apps connect them.
- `plugin` does not depend on `config`. It has two ports, which the apps implement.
- `logcat/ui` and `terminal/ui` do not depend on `config`. A view only reports that the user asked for an import or an export.

### 2.2 Two kinds of part

A **part** is one group of the configuration. The catalog has two kinds.

| Kind | Parts | Export reads | Import writes |
|---|---|---|---|
| list part | Filter sets, Quick commands | The state of the owner | A message to the owner, at once |
| settings part | Log view, Appearance, Layout, Plugins | The store | The pending import, which the next start applies |

### 2.3 A change of a set

```mermaid
sequenceDiagram
  participant P as FilterPanel
  participant F as FiltersUpdate
  participant A as AppUpdate
  participant S as Store
  participant E as Engine
  P->>F: SetToggled
  F->>F: change sets, then derive active
  F-->>A: SetsChanged with the ids
  A->>S: PutSetting for each changed set
  P->>F: FiltersApplyPressed
  F-->>A: FiltersSubmitted
  A->>E: layer of the active filters
```

### 2.4 Export

```mermaid
sequenceDiagram
  participant V as View
  participant W as ConfigWindow
  participant U as ConfigUpdate
  participant H as Host
  V->>W: export asked
  W->>W: take a snapshot from the catalog
  W->>U: ExportOpened with the snapshot
  U->>U: the user picks items
  U->>U: ExportWriter makes the text
  U->>H: SetClipboard or SaveFile
```

### 2.5 Import

A file and pasted text take the same path after the text is there.

```mermaid
sequenceDiagram
  participant U as ConfigUpdate
  participant X as ConfigEffects
  participant H as Host
  participant O as Owners
  participant S as Store
  U->>X: ChooseFile or ReadText
  X->>H: chooseFile, for a file only
  H-->>X: name and text
  X->>X: ImportReader reads the text with the catalog
  X-->>U: DocumentRead with the staged items or an error
  U->>U: the user edits names and picks
  U->>X: AddItems and KeepPending, at Apply
  X->>O: add the sets and the groups
  X->>S: keep the pending settings and flush
```

### 2.6 Start

```mermaid
sequenceDiagram
  participant M as main
  participant S as Store
  participant I as PendingImport
  participant O as Owners
  M->>S: open
  M->>I: apply with the catalog
  I->>S: set the pending keys and remove them from pending
  I->>S: flush
  M->>O: read their settings
```

### 2.7 An apply of a plugin

An apply waits, as an exec does. The window does it after the tasks of the frame.

```mermaid
sequenceDiagram
  participant P as Plugin task
  participant H as PluginHost
  participant W as WindowConfigAccess
  participant R as ApplyPlan
  participant O as Owners
  participant S as Store
  P->>W: apply, queued, and the task waits
  H-->>W: the tick of the plugins ends
  W->>R: read the text with the catalog
  R-->>W: a plan or an error
  W->>O: put the sets and the groups
  W->>S: keep the changed settings as pending
  W->>H: finishApply
  H-->>P: the answer at the next tick
```

### 2.8 A change notice

```mermaid
sequenceDiagram
  participant O as Owners
  participant S as Store
  participant W as WindowConfigAccess
  participant H as PluginHost
  participant P as Plugin
  O->>S: a change
  W->>S: revision in each frame
  W->>W: wait for 1 s with no change
  W->>H: configChanged with the text
  H->>P: onChanged, if the text is new for this plugin
```

## 3. Low-level design

This section gives the types of each part.

### 3.1 Filter sets

The code name of a filter set is `NamedFilters`. The name `FilterSet` is taken: it is the list and the quick filter that the engine has.

```mermaid
classDiagram
  class FiltersState {
    vector~NamedFilters~ sets
    vector~FilterItem~ active
    vector~SetId~ closed
    SetId nextSetId
  }
  class NamedFilters {
    SetId id
    string name
    bool on
    int64 order
    vector~FilterItem~ items
  }
  class FilterSets {
    active(sets) vector~FilterItem~
    holding(sets, filterId) NamedFilters
    count(sets) size_t
  }
  class FilterRecords {
    recordOf(item) Record
    itemOf(record, version) FilterItem
  }
  class UniqueName {
    same(a, b) bool
    free(name, taken) string
    pairs(have, wanted) Pairs
  }
  FiltersState *-- NamedFilters
  NamedFilters *-- FilterItem
  FilterSets ..> NamedFilters
  FiltersUpdate ..> FilterSets
  FiltersUpdate ..> UniqueName
  AppSettings ..> FilterRecords
```

- `sets` is the truth. `active` is derived from it: the filters of all sets, in the order of the sets. An item of `active` is enabled if its box is checked and its set is on.
- The engine layer, the row colors, the marks, the painters, the tables and the VSCode state writer read `active`, as they read `items` today. Their rules do not change.
- Code that shows or changes a check box reads `sets`: `FilterPanel`, `FilterDialog` and `AppSettings`. An item of `active` must never be saved.
- In VSCode there is one set, and it is always on. So its `active` list has the real boxes.
- `FilterRecords` is the record form of a filter. It moves out of `AppSettings`.
- `UniqueName` is in `base`. It compares names with no case for ASCII letters, and it adds a number, such as ` (2)`.
- The random seed of `nextSetId` comes from `main`, through `AppSettings::read`. So the update stays pure, and two windows do not make the same ID.

Messages:

| Message | Change |
|---|---|
| `FilterAdded` | Has a new field `set`. 0 is the first set |
| `FilterChanged` | Has a new field `set`. A different set moves the filter to its end. 0 keeps the set |
| `FilterRemoved`, `FilterMoved`, `FilterToggled` | No change. A move stays inside the set |
| `FiltersAllToggled` | No change: the boxes of all filters. The VSCode panel uses it |
| `SetsAllToggled` | New. The switches of all sets. The **all** box of desktop and web uses it |
| `SetAdded`, `SetRenamed`, `SetToggled`, `SetMoved`, `SetRemoved` | New. `SetRemoved` does nothing for the last set |
| `SetOpened` | New. Opens or closes a set in the tab |
| `SetsImported` | New. Adds sets at the end, with new IDs. A name that is taken gets a number |
| `SetsPut` | New. The apply of a plugin, section 3.9 |

A message for a set or a filter that is gone changes nothing. An apply can remove it while the filter dialog is open.

`FiltersOut` changes: `SetsChanged{changed, removed}` replaces `FilterListChanged`, and `SetsClosedChanged` is new.

Limits: a name has 1 to 64 characters. All sets together hold at most 500 filters. `FilterAdded` past the limit changes nothing.

### 3.2 The store

The section `logcat.filters` gets version 3. Each set is one key. The first record of the key is the set itself, and the other records are its filters.

```toml
version = 3

[[set-00000001]]
name = 'My filters'
on = true
order = 1

[[set-00000001]]
kind = 'positive'
name = 'Car services'
tag = '^Car'
```

- The app writes only the keys of the sets that changed. The store merges by key, so two windows that change different sets do not undo each other.
- `order` sorts the sets. A new set gets the largest order plus 1. A move exchanges the orders of two sets. A removal changes no other set. Sets with the same order sort by ID.
- **Migration.** With version 2 or less, the key `filters` becomes the set with ID 1, `My filters`. At `AppStarted`, the app writes that set and version 3. With no filters to move, it writes nothing at start, and the first change of a set writes all sets. The fixed ID means that two windows write the same key.
- The key `filters` stays in the file. So an older build shows the old list. It does not write a section with a newer version.
- The closed sets are the key `closedSets`, a list of IDs, in `logcat.toggles`.
- `Store::MAX_SECTION_BYTES` grows from 64 KiB to 256 KiB, so that 500 filters fit.
- Quick commands keep their keys and their version. Their lists are one key each, so the last write wins, as now.

### 3.3 The configuration file

`DocumentCodec` is in `kvstorage`, beside `TomlCodec`. So toml++ stays in one module. It knows no part. It reads any list and any settings table.

```mermaid
classDiagram
  class Document {
    int64 format
    vector~ItemList~ lists
    vector~SettingsTable~ settings
  }
  class ItemList {
    string id
    int64 version
    vector~Item~ items
  }
  class Item {
    Record fields
    string rowsKey
    Records rows
  }
  class SettingsTable {
    string section
    Section values
  }
  class DocumentCodec {
    parse(text) Document or Error
    print(document) string
  }
  Document *-- ItemList
  Document *-- SettingsTable
  ItemList *-- Item
  DocumentCodec ..> Document
```

```toml
format = 1

[versions]
filter-sets = 3
quick-groups = 2

[[filter-sets]]
name = 'Car boot'
on = false

[[filter-sets.filters]]
kind = 'positive'
name = 'Zygote'
tag = '^Zygote$'

[[quick-groups]]
name = 'car'
color = 'blue'

[[quick-groups.commands]]
label = 'restart car'
command = 'am force-stop com.android.car'

[settings.'logcat.view']
version = 1
pageMaxLines = 3
```

- A list with no item is written as `filter-sets = []`, before the first table. So an apply with `replaceAll` can tell it from a missing list.
- The reader refuses a whole file with a larger `format`, or a file over 1 MiB. It also refuses a text with no `format`, because that is no configuration file.
- An error gives the line.
- `TomlCodec` and `DocumentCodec` share the code that reads and writes one value.

### 3.4 The catalog

Each app makes a catalog from the owners that it has. It is the same pattern as the option parts of the Settings page.

```mermaid
classDiagram
  class ConfigCatalog {
    vector~ListPart~ lists
    vector~SettingsPart~ settings
  }
  class ListPart {
    string id
    string title
    string rowsKey
    string labelKey
    int64 version
    bool rowsRenamed
    bool uniqueNames
    bool mayBeEmpty
    items() vector~Item~
    clean(item, version) Item
    room() size_t
    add(items)
    put(items, replaceAll)
  }
  class SettingsPart {
    string title
    sections() vector~SectionKeys~
    allows(key) bool
  }
  class SectionKeys {
    string section
    vector~string~ keys
    int64 version
  }
  ConfigCatalog *-- ListPart
  ConfigCatalog *-- SettingsPart
  SettingsPart ..> SectionKeys
```

- `items` gives all items now. `add` and `put` send a message to the owner: `add` for an import, `put` for an apply.
- `clean` reads an item as the owner does and writes it again. It drops the rows that the owner does not know, so the staging window shows only what `Apply` adds.
- `room` is the number of rows that still fit.
- `sections` gives what an export reads. `allows` says which keys an import can write. `allows` needs no loaded plugin.

| Part | Kind | Content | Made in |
|---|---|---|---|
| Filter sets | list `filter-sets` | Name, switch, filters | `apps/window-common` |
| Quick commands | list `quick-groups` | Name, color, commands | `apps/integrated-common` |
| Log view | settings | `logcat.view`: all keys | `apps/window-common` |
| Appearance | settings | `ui.theme`: `theme` | `apps/window-common` |
| Layout | settings | `integrated.layout`: the layout and the alignment of each mirror | `apps/integrated-common` |
| Plugins | settings | `plugins.list`: `off`. `plugins.panel` and `plugins.panel-2`: `mode`, `hidden`. `plugins.logcat-panels`: `hidden`. `plugins.options.<name>`: all options | `apps/window-common` |

- An export of plugin options holds only plugins that are on, because only a loaded plugin declares its options.
- `OptionSpec` gets `secret`, and `registerOption` takes it. An export leaves out a secret option. The plugin kit documents it.
- A logcat app has no terminal. Its catalog has no `quick-groups` part and no Layout part.
- The `add` of quick commands sends `GroupsImported`. Each group and command gets a new ID. A group with no color gets the next free color.
- `QuickRecords` is the record form of a group and its commands. It moves out of `QuickSettings`.

### 3.5 The export and import windows

```mermaid
classDiagram
  class ConfigState {
    Window window
    bool restartNeeded
  }
  class Window {
    <<variant>>
    Closed
    Exporting
    Copied
    Importing
    Staging
  }
  class Importing {
    Tab tab
    string text
    string error
  }
  class Staging {
    string source
    vector~StagedList~ lists
    vector~StagedSettings~ settings
    vector~string~ skipped
    Importing back
  }
  class StagedList {
    string id
    vector~StagedItem~ items
    vector~string~ taken
    size_t room
  }
  class StagedItem {
    Item item
    bool take
  }
  class Host {
    <<interface>>
    chooseFile(mostBytes, done)
    saveFile(name, text)
    setClipboard(text)
    canReload() bool
    reload()
  }
  ConfigState *-- Window
  Staging *-- StagedList
  StagedList *-- StagedItem
  ConfigEffects ..> Host
  ConfigEffects ..> ConfigCatalog
```

Messages: `SettingsKept`, `ExportOpened`, `ImportOpened`, `ChoiceToggled`, `CopyPressed`, `SavePressed`, `TabPicked`, `TextEdited`, `ChooseFilePressed`, `NextPressed`, `DocumentRead`, `NameEdited`, `TakeToggled`, `SwitchToggled`, `BackPressed`, `ApplyPressed`, `CloseRequested`, `ReloadPressed`.

Commands: `SetClipboard`, `SaveFile`, `ChooseFile`, `ReadText`, `AddItems`, `KeepPending`, `Reload`.

- `Staging` keeps the names that the app has (`taken`) from the time of the read. The window is modal, but a plugin can apply meanwhile. So the owner adds a number to a name that is taken at `Apply`.
- The desktop host uses the file dialogs of the window. The web host uses the file chooser of the browser, and downloads the text as a file. Only the web can reload.
- Paste needs no new code. The web page already sends each paste to the text fields.

### 3.6 The pending import

- `KeepPending` writes the settings tables as configuration file text to the key `document` of the section `config.pending`. It merges them with tables that wait already. Then it flushes the store.
- `PendingImport::apply` runs in the `main` of each desktop and web app, after `Store::open` and before any read.
- It writes each key that the catalog allows. It removes those tables from pending. It keeps the others, such as the layout in a logcat app.
- A window that is open can write a setting after the import. The next start applies the pending value over it.
- An export and `config.get()` read a waiting value in place of the stored one. So they give what the next start has.
- An apply of a plugin keeps its settings in the same way, and sends `SettingsKept` for the banner.

### 3.7 Views

- `FilterPanel` draws the sets. The bookmarks stay below it.
- `FilterDialog` gets the **Set** drop-down.
- The results of the logcat view, the terminal view and the settings page say that the user asked for an import or an export. An export can name one filter set. `ConfigWindow` opens the window.
- `ConfigView` draws the windows with the dialog, tabs, text field, checkbox and switch of the UI kit. It also draws the banner for a restart.
- The Settings page gets a **Configuration** section with **Export…** and **Import…**.

### 3.8 Plugin calls

| Call | Gives | Waits |
|---|---|---|
| `plugin.onStart(handler)` | Nothing | No |
| `dialog.pickFile()` | The content and the name, or `nil` and a reason | Yes |
| `config.get()` | The text | No |
| `config.apply(text, {replaceAll = bool})` | `true` and the skipped parts, or `nil` and the error | Yes |
| `config.onChanged(handler)` | Nothing | No |
| `storage.set(key, value)` | `true`, or `nil` and a reason | No |
| `storage.get(key)` | The value, or `nil` | No |

`onStart` and `onChanged` can be called at the load or in a task. The other calls work only in a task. The types of the plugin kit list all calls.

```mermaid
classDiagram
  class ConfigAccess {
    <<interface>>
    text() string
    apply(request)
  }
  class FilePicker {
    <<interface>>
    pick() PickJob
  }
  class ApplyRequest {
    uint64 ticket
    string plugin
    string text
    bool replaceAll
  }
  class PickJob {
    done() bool
    content() string
    name() string
    error() string
  }
  class PluginHost {
    setConfigAccess(access)
    setFilePicker(picker)
    configChanged(text)
    finishApply(done)
  }
  class WindowConfigAccess {
    tick(now)
  }
  ConfigAccess <|.. WindowConfigAccess
  FilePicker <|.. WindowConfigAccess
  ConfigAccess ..> ApplyRequest
  FilePicker ..> PickJob
  PluginHost ..> ConfigAccess
  PluginHost ..> FilePicker
  WindowConfigAccess ..> ApplyPlan
  WindowConfigAccess ..> ConfigCatalog
```

- `ConfigAccess` and `FilePicker` are in `plugin/core`, as `LogAccess` is. The bindings are in `plugin/lua`.
- `WindowConfigAccess` is in `apps/window-common`. `ApplyPlan` is in `config/app`.
- A window with no access gives `nil` and a reason.
- `config.get()` is the export of all parts and all items, with the same writer. It leaves out secret options.

**Start.** `plugin.onStart` registers one function. The host runs it as a task at the first tick after the load, when the owners have read their settings. It runs again when the plugins load again, or when the user turns the plugin on.

**File pick.** `FilePicker` uses `chooseFile` of the config host, as an import does. The task waits for the `PickJob`.

- One pick runs at a time. A second one gives `"busy"`.
- A cancel gives `"cancelled"`. A file larger than the limit of `assets.read` gives `"too large"`.
- A browser shows the chooser only soon after a click. With no recent click, the web host answers `"cancelled"` at once.

**Private storage.** It is the option store with another section prefix. `KvOptionStore` gets the prefix as an argument, and the second instance uses `plugins.storage.`.

- A value is a boolean, a number or a string. `nil` removes the key.
- A key follows the key rules of the store. A section that would be too large gives the reason.
- The catalog has no `plugins.storage` section. So no export and no apply can reach it.

### 3.9 Apply

- `ApplyPlan` checks the whole text first. An error changes nothing.
- An empty name is an error. Two sets with one name are an error. So is a result with more than 500 filters. An empty list of sets with `replaceAll` is an error, because one set must stay.
- A list or a settings table from a newer version, or an unknown list, is skipped. The answer names it.
- The owner pairs the items of the text with its own items by name, with no case. Items with one name pair in their order. Only quick command groups can have one name twice.
- A paired set or group keeps its ID, its place and its open state.
- An item that is equal to its pair, IDs aside, stays as it is. So an apply of the same text changes nothing, writes nothing and filters nothing again.
- If the active list changes, the app filters the log, as `FiltersApplyPressed` does.
- A setting is kept as pending only if it differs from the value that the next start has.

### 3.10 Change notices

- `Store` gets `revision()`, which grows at each change. So the owners need no new event.
- `WindowConfigAccess` builds the text only when a plugin listens, after 1 s with no change.
- Each plugin keeps the last text that it saw. A change of state only, such as a recent value, gives the same text and no call.
- The first text of a plugin is kept with no call.
- After an apply, the plugin that made it keeps the new text. It does so only if it had seen the text from before the apply. So a change of the user just before the apply is not lost.
- A change in another window gives no notice, because a window does not read the settings again.

## 4. Pseudocode

This section gives the main interfaces.

### 4.1 The derived list

```cpp
vector<FilterItem> FilterSets::active(sets):
  for set in sorted(sets, by (order, id)):
    for item in set.items:
      item.filter.enabled = item.filter.enabled && set.on
      out.push(item)

FiltersUpdate::apply(state, msg):
  before = state.sets
  handle(msg, state)
  if state.sets != before:
    state.active = FilterSets::active(state.sets)
    out.push(SetsChanged{changedIds(before, state.sets), removedIds(before, state.sets)})
  state.colorError = colorErrorOf(state.active)
```

### 4.2 Added sets

```cpp
on(SetsImported msg, state):
  for set in msg.sets:
    set.id = freeId(state.nextSetId, state.sets)
    set.order = largestOrder(state.sets) + 1
    for item in set.items:
      item.filter.id = ++state.lastId
    state.sets.push(set)
  // apply() derives the new active list after this handler.

FiltersUpdate::apply, after the derivation, for SetsImported:
  if any added set is on:
    do as FiltersApplyPressed
```

If a layer waits for the engine at that time, the list waits for **Apply**, as other changes of the list do.

### 4.3 Read an import

```cpp
ImportReader::read(source, text, catalog) -> Staging or Error:
  document = DocumentCodec::parse(text)          // Error has the line
  for list in document.lists:
    part = catalog.list(list.id)
    if part is none:                 skip(list.id, "This app does not have it.")
    else if list.version > part.version:  skip(part.title, "From a newer version.")
    else:
      items = [part.clean(item, list.version) for item in list.items]
      taken = [name(item) for item in part.items()]
      staged.add(part.id, items, taken, part.room())   // sets start off
  for table in document.settings:
    keys = [key in table if a settings part allows (table.section, key)]
    skip a table with a newer version or with no allowed key
    staged.add(part.title, table.section, keys)
```

The box of each item is checked. The switch of each set is off.

### 4.4 Names and Apply

```cpp
verdicts(list):
  taken = list.taken
  room = list.room
  for item in list.items where item.take:
    name = trimmed(item.name)
    if name is empty:                   item -> EMPTY
    else if any UniqueName::same(name, taken):  item -> IN_USE
    else if item.rows > room:           item -> NO_ROOM
    else:  taken.push(name), room -= item.rows, item -> OK

on(ApplyPressed, state):
  for list in staging.lists:
    items = [item for item in list.items where item.take and verdict == OK]
    if items: commands.push(AddItems{list.id, items})
  tables = [table for table in staging.settings where table.take]
  if tables:
    commands.push(KeepPending{tables})
    state.restartNeeded = true
  state.window = Closed
```

**Apply** is off while it would add nothing.

### 4.5 Start

```cpp
PendingImport::apply(store, catalog):
  document = DocumentCodec::parse(store.get(config.pending, "document"))
  for table in document.settings:
    part = catalog.settingsFor(table.section)
    if part is none: keep the table
    else:
      for key in table.values where part.allows(key):
        store.set({table.section, key}, value)
      store.setVersion(table.section, table.version)
  keep the remaining tables, or remove the key
  store.flush()
```

### 4.6 Apply

```cpp
ApplyPlan::read(text, catalog, replaceAll) -> Plan or Error:
  document = DocumentCodec::parse(text)                  // Error has the line
  for list in document.lists:
    part = catalog.list(list.id)
    if part is none or list.version > part.version:  plan.skipped.push(list.id); continue
    items = [part.clean(item, list.version) for item in list.items]
    if a name is empty:                                  return Error
    if part.uniqueNames and two names are the same:      return Error
    if items is empty and replaceAll and not part.mayBeEmpty:  return Error
    after = rows(items)
    if not replaceAll:  after += rows(items of the app with no pair)
    if after > part.room() + rows(part.items()):         return Error
    plan.lists.push(part.id, items)
  for table in document.settings:
    keys = [key in table if a settings part allows it and its version is not newer]
    plan.settings.push(keys whose value differs from effective(key))  // pending, else stored
  return plan

WindowConfigAccess::run(request):
  before = text()
  plan = ApplyPlan::read(request.text, catalog, request.replaceAll)
  if plan is Error:  host.finishApply(request.ticket, Error); return
  for list in plan.lists:  catalog.list(list.id).put(list.items, request.replaceAll)
  if plan.settings:  PendingImport::keep(store, plan.settings); send SettingsKept
  if lastSeen(request.plugin) == before:  lastSeen(request.plugin) = text()
  host.finishApply(request.ticket, plan.skipped)
```

### 4.7 Put sets

```cpp
on(SetsPut msg, state):
  pairs = UniqueName::pairs(names(state.sets), names(msg.sets))
  next = msg.replaceAll ? [] : copy of state.sets
  for set in msg.sets:
    old = pairs.old(set)
    if old and equalButIds(old, set):   put old into next
    else:
      set.id = old ? old.id : freeId(state.nextSetId, state.sets)
      set.order = old ? old.order : largestOrder(next) + 1
      for item in set.items:  item.filter.id = ++state.lastId
      put set into next
  if msg.replaceAll and the order of next is not the order of msg.sets:
    number the orders of next from 1, in the order of msg.sets
  state.sets = next
```

The terminal does the same for `GroupsPut`, with its groups and commands.

## 5. Tests

This section lists what the tests show.

| Test | What it shows |
|---|---|
| `FiltersUpdate` | Each set message. `active` follows the switches and the order. Imported sets get new IDs. The last set stays |
| `AppSettings` | Sets go to the store and back. A version 2 list migrates. Only changed keys are written. Two stores on one backend keep both changes |
| `DocumentCodec` | A document goes to text and back. An error gives the line. A newer format is refused |
| `ImportReader` | Each reason to skip. A row that the owner does not know is dropped |
| `ConfigUpdate` | Each verdict. Apply sends only accepted items. Back keeps the pasted text |
| `PendingImport` | A key that no part allows is not written. A table with no part stays pending |
| `TerminalUpdate` | Imported groups get new IDs. A put keeps the IDs of paired groups, and pairs two groups of one name in order |
| `SetsPut` | An equal text changes nothing. `replaceAll` removes and orders. A paired set keeps its ID |
| `ApplyPlan` | Each error, with nothing changed. A skipped part is named. Only differing settings are kept |
| Change notices | A state change gives no call. A plugin is not called for its own apply, and is called for a change of the user before it |
| Lua calls | Each call with fake ports. `onStart` runs once for a load. Private storage is not in `config.get()` |
| Pictures | The Filters tab with sets, and the staging window |
| By hand | File dialogs, **Copy text** and paste on desktop and web, **Reload** on the web, `dialog.pickFile` from a plugin button on the web |

The engine, the wire, `view.fbs`, the VSCode TypeScript UI and the store backends do not change.
