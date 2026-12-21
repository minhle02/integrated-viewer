# Key-value storage: design

This document describes how the design meets [INTENT.md](INTENT.md). The words
setting, key, section, store, profile and backend have the meanings that
INTENT.md gives.

## 1. Summary

This section gives the main idea of the design.

The module `modules/kvstorage` holds the sections in memory. It changes them
to TOML text and back. A port, `KvBackend`, reads and writes the text of one
section. Each target has its own backend. The app never calls the store
directly. It sends commands, and `LogcatEffects` writes to the store.

| As is | To be |
|---|---|
| The viewer forgets all settings when it closes. | The viewer keeps the settings in the store. |
| No storage code exists. | One module, `kvstorage`, serves all features on all targets. |
| Each target would need its own storage code. | Each target has a small backend. The backend knows only text. |

### 1.1 Philosophy

This subsection lists the principles that the design follows.

- `kvstorage` knows sections, keys and values. It does not know features.
- A backend reads and writes text. It does not parse it.
- The profile selects the place of the store. The sections do not hold the profile.
- One section is one unit of storage.
- The store reads all sections once, before the first frame.
- A save writes only the keys that the store changed.
- A section and a key go together as one `SettingKey`.
- `AppUpdate` stays pure. It sends a command to change a setting.
- The app keeps the settings that it uses in `AppState`, with their types.
- A setting that the store cannot read gets its default value.
- The store keeps each key that it reads.
- The store and its backend run on the UI thread only.

### 1.2 Decisions

This subsection lists the main choices and the reason for each one.

| Question | Answer | Reason |
|---|---|---|
| sqlite, or a backend for each target? | A backend for each target | sqlite in WebAssembly keeps its data in memory. To keep the data, it needs OPFS or `localStorage` anyway. The settings are a few KB and need no queries. sqlite would add size to the web build. |
| Which text format? | TOML | A TOML literal string, `'...'`, holds a regular expression with no escapes. TOML tables match the one level of sections. TOML has comments. JSON doubles each backslash. |
| Which library? | [toml++](https://github.com/marzer/tomlplusplus) v3.4.0, built with `TOML_EXCEPTIONS=0` | It reads and writes TOML. Its writer uses a literal string when the text allows it (`format_flags::allow_literal_strings`, on by default). It builds with MSVC, Clang and Emscripten. With no exceptions, a parse gives a result, and `kvstorage` turns it into `std::expected`. |
| One file for each profile, or one file for each section? | One file for each section, in one folder for each profile | A write to one section does not change the other sections. A bad file resets only one section. Each section has its own version. |
| Where is the profile? | In the place of the store: a folder on desktop, a prefix of the names on the web and in VSCode | A new profile is a new place. The code of the features does not change. |
| Lists as values? | Yes, lists of text, numbers, or true and false. Also lists of records, as `[[key]]` blocks. A record holds only scalars | Column widths and recent filters are lists. A filter list needs one record for each filter. A record with no lists and no records in it does not make a second level of sections. |
| When does the store write? | 0.5 s after the last change, and when the viewer closes | A drag of a column changes the width many times each second. One write is enough. |
| What does a save write? | The keys that this store changed, put on a fresh load of the section | A save of an old copy of the whole section would undo the changes of other windows. The cost is one more load for each save. |
| How does a VSCode page see the writes of other tabs? | The extension sends each write to the other tabs. Each page puts it in its `RelayKvBackend` | The page cannot read `globalState`. Without the writes of the other tabs, its merge would use an old copy. |
| How are a section and a key given? | As one struct, `SettingKey{section, key}`. A backend gets a section and its text as one struct, `KvSection{name, text}` | Two names of the same type in a row are easy to give in the wrong order. The check `bugprone-easily-swappable-parameters` finds this. |
| Can the app read the store in `AppUpdate`? | No. The platform reads the store before the runtime starts. The app gets the values in its first state | `AppUpdate` stays pure and easy to test. |
| Does a window show a change that another window made? | No, not before it starts again | The store keeps the change of the other window. A live update needs a message to all windows, which is a later feature. |

## 2. High-level design

This section shows the parts and the data between them.

### 2.1 Blocks

```mermaid
flowchart LR
    subgraph App["modules/logcat/app"]
        Update["AppUpdate"]
        Effects["LogcatEffects"]
        Read["read functions<br/>of each feature"]
    end
    subgraph KV["modules/kvstorage"]
        Store["Store"]
        Codec["TomlCodec"]
    end
    Port["ports::KvBackend"]
    subgraph Backends["Backends"]
        Disk["DiskKvBackend<br/>(desktop)"]
        Local["BrowserKvBackend<br/>(web: localStorage)"]
        Relay["RelayKvBackend<br/>(VSCode page)"]
    end
    Ext["VSCode extension:<br/>globalState"]

    Update -->|PutSetting, RemoveSetting| Effects
    Effects -->|set, remove| Store
    Read -->|get| Store
    Store --> Codec
    Store --> Port
    Port --> Disk
    Port --> Local
    Port --> Relay
    Relay <-->|postMessage: writes,<br/>and writes of other tabs| Ext
```

| Part | Where | What it does |
|---|---|---|
| `Store` | `modules/kvstorage` | Holds the sections of one profile in memory. Marks the sections that changed. Writes them after 0.5 s. |
| `TomlCodec` | `modules/kvstorage`, in `src/` | Changes a section to TOML text and back. Only this file includes toml++. |
| `KvBackend` | `modules/ports` | Lists, reads, writes and sets aside the text of sections. |
| `DiskKvBackend` | `modules/platform` | One file for each section in a folder. It writes a temporary file, then renames it. |
| `BrowserKvBackend` | `modules/platform`, in `src/web/` | One `localStorage` entry for each section. |
| `RelayKvBackend` | `apps/logcat-webview` | Gets all sections from the extension when the page starts. Sends each write to the extension. Takes in the writes of the other tabs. |
| read functions | each feature of the app | Read the settings of the feature from its section. Give a typed struct with defaults. |

### 2.2 The viewer starts

```mermaid
sequenceDiagram
    participant M as Main of the target
    participant B as KvBackend
    participant S as Store
    participant F as read functions
    participant R as mvu::Runtime

    M->>B: make, for profile "default"
    M->>S: open(backend)
    S->>B: list()
    B-->>S: section names
    loop each section
        S->>B: load(section)
        B-->>S: TOML text
        alt the text parses
            S->>S: keep the values
        else the text does not parse
            S->>B: setAside(section)
            S->>S: keep the section empty
        end
    end
    M->>F: read(store)
    F-->>M: typed settings, with defaults for missing values
    M->>R: start with the first AppState
```

On VSCode, the page cannot read `globalState`. The extension sends all
sections in the first message to the page, before the page loads the app. So
`RelayKvBackend` has the sections before `Store::open` calls it.

### 2.3 The user changes a setting

```mermaid
sequenceDiagram
    actor U as User
    participant V as Views
    participant A as AppUpdate
    participant E as LogcatEffects
    participant S as Store
    participant B as KvBackend
    participant M as Main loop

    U->>V: drags a column
    V->>A: ColumnResized(width)
    A->>A: change the width in AppState
    A->>E: PutSetting{{"logcat.ui", "columnWidths"}, [..]}
    E->>S: set(setting, value)
    S->>S: mark the section, note the time
    Note over U,M: more changes in the next 0.5 s only move the time
    M->>S: tick(now), each frame
    S->>S: 0.5 s since the last change?
    S->>B: load(section)
    B-->>S: TOML text, as it is now
    S->>S: put the changed keys on it
    S->>B: save({section, TOML text})
    B-->>S: done, or an error
```

When the viewer closes, `Main` calls `Store::flush()`. The store writes all
marked sections at once.

A save does not write the whole section of the store. The store loads the
section again. Then it puts only the keys that it changed on that text. So a
change that another window made to another key stays. The merged section
becomes the copy of the store. A new key goes after the keys of the text.

If a save fails, the section stays marked, and its changed keys stay too. The
store tries again after 0.5 s. The next try loads the section again and merges
again. The store logs the error one time for each section.

When to tick, and when to flush, for each target:

| Target | Tick | Flush |
|---|---|---|
| Desktop | Each frame. While a write waits, the main loop wakes after 0.5 s. | When the window closes |
| Web | Each frame | When the page becomes hidden, and before it unloads |
| VSCode page | Each 0.5 s, from a timer of the SDK | When the page becomes hidden or closes, and when the app is let go |

### 2.4 Two VSCode tabs

A VSCode page cannot read `globalState`. So the extension sends each write of
one tab to the other tabs. Each page keeps it in its `RelayKvBackend`. The next
load of that section gives the new text, and the merge uses it.

```mermaid
sequenceDiagram
    participant S1 as Store, tab 1
    participant R1 as RelayKvBackend, tab 1
    participant X as Extension: Settings
    participant R2 as RelayKvBackend, tab 2
    participant S2 as Store, tab 2

    S1->>R1: save({"logcat.ui", text})
    R1->>X: {type: 'setting', section, text}
    X->>X: keep it in globalState
    X->>R2: {type: 'setting', section, text}
    R2->>R2: keep the text as what is stored
    Note over S2: later, tab 2 changes another key
    S2->>R2: load("logcat.ui")
    R2-->>S2: the text of tab 1
    S2->>S2: put its changed keys on it
    S2->>R2: save({"logcat.ui", merged text})
    R2->>X: {type: 'setting', section, merged text}
```

The extension does not send a write back to the tab that made it. It does not
send a set-aside section to other tabs. A tab that waits for its page keeps the
messages until the page is ready.

The app of tab 2 does not show the new values of tab 1. It reads them at its
next start.

## 3. Low-level design

This section names the code parts and their links.

```mermaid
classDiagram
    class Value {
        <<variant>>
        bool
        int64_t
        double
        string
        List
        Records
    }
    class Section {
        vector~Entry~ entries
        int64_t version
    }
    class SettingKey {
        string section
        string key
    }
    class Store {
        open(backend)$ Store
        get(setting) optional~Value~
        getOr~T~(setting, default) T
        section(name) Section*
        set(setting, value)
        remove(setting)
        setVersion(section, version)
        tick(now)
        flush()
        hasPending() bool
    }
    class TomlCodec {
        parse(text)$ expected~Section, Error~
        print(section)$ string
    }
    class KvBackend {
        <<interface>>
        list() vector~string~
        load(section) expected~optional~string~, Error~
        save(KvSection) expected~void, Error~
        setAside(section)
    }
    class KvSection {
        string_view name
        string_view text
    }
    class DiskKvBackend
    class BrowserKvBackend
    class RelayKvBackend {
        stored(section, text)
    }
    class LogcatEffects {
        Store* m_store
    }
    Store o-- Section
    Section o-- Value
    Store ..> SettingKey
    KvBackend ..> KvSection
    Store ..> TomlCodec
    Store --> KvBackend
    KvBackend <|.. DiskKvBackend
    KvBackend <|.. BrowserKvBackend
    KvBackend <|.. RelayKvBackend
    LogcatEffects --> Store
```

| Part | Notes |
|---|---|
| `Value` | `List` is `std::vector<Scalar>`. `Scalar` is the same variant with no `List` and no `Records`. `Records` is `std::vector<Record>`. A `Record` holds named `Scalar` fields, in the order that the codec read them. A TOML integer is `int64_t`. |
| `Section` | A class. It keeps the keys in the order that it read them, so a write changes few lines. `version` is 0 when the text has no `version` key. A key that holds raw TOML text has no `Value`. |
| `SettingKey` | The section and the key of one setting. The store and the commands use it. |
| `Store` | One instance for each window or page. `Main` makes it and passes it by reference. It is not a singleton. It holds no thread. A section name cannot end in `.bad`, because that name is for a set-aside section. |
| `TomlCodec` | An array of tables that hold only scalars is `Records`. The codec writes `Records` as `[[key]]` blocks after the other keys. Some values stay as TOML text: a date, a table, and a table with a list in it. toml++ cannot give these as a `Value`. The codec writes these values back unchanged. So the store keeps each key that it reads. |
| `DiskKvBackend` | Gets its folder from `Main`. On desktop, `SettingsFolder` in `apps/common` uses `SDL_GetPrefPath`. `platform` does not depend on SDL. A save writes a temporary file, then renames it. |
| `BrowserKvBackend` | Calls `localStorage` through functions of `BrowserKv.js`. These functions run on the main thread, as those of `BrowserRemote` do. `localStorage` is synchronous, so the backend does not use `BrowserCall`. It gets its prefix, such as `iv:default:`, from `Main`. |
| `RelayKvBackend` | Holds the sections that the extension sent. `save` sends `{type: 'setting', section, text}`. `setAside` sends the bad text with the name `<section>.bad`. Then it sends `text: null` for the section. `stored` takes in the write of another tab, and sends nothing. |
| The SDK | `Viewer.create` takes the sections as `settings`. It calls `ViewerHost.setting` for each write. `Viewer.settingStored` gives the app the write of another tab. `Viewer.flushSettings` writes all changes that wait. |
| `Settings` (extension) | Keeps each section in `globalState`. `onKept` tells each tab about the writes of the other tabs. |
| `LogcatEffects` | Gets a `Store*`. It is null on a target with no settings, such as `iv_cli`. Then it drops `PutSetting` and `RemoveSetting`. |

The app adds three commands to [Cmd.h](../../../modules/logcat/app/include/iv/logcat/app/Cmd.h):

| Command | What `LogcatEffects` does |
|---|---|
| `PutSetting{setting, value}` | `store.set(setting, value)` |
| `PutVersion{section, version}` | `store.setVersion(section, version)` |
| `RemoveSetting{setting}` | `store.remove(setting)` |

Each feature of the app that has settings adds a struct of typed settings to
its state. It adds a `read` function that makes the struct from the store. It
sends `PutSetting` when the user changes a value.

## 4. Pseudocode

This section shows the main interfaces.

```cpp
namespace iv::ports {

// Reads and writes the text of the sections of one profile. The UI thread
// calls it.
// The text of one section, with its name.
struct KvSection {
  std::string_view name;
  std::string_view text;
};

class KvBackend {
 public:
  virtual ~KvBackend() = default;
  // The names of the sections that exist, in no order.
  virtual std::vector<std::string> list() = 0;
  // The text of a section. None if the section does not exist.
  virtual std::expected<std::optional<std::string>, base::Error> load(
      std::string_view i_section) = 0;
  // Replaces the text of a section. If the write fails, the old text stays.
  virtual std::expected<void, base::Error> save(const KvSection& i_section) = 0;
  // Keeps the text of a section that does not parse, as "<section>.bad".
  virtual void setAside(std::string_view i_section) = 0;
};

}  // namespace iv::ports
```

```cpp
namespace iv::kvstorage {

// Where one setting is.
struct SettingKey {
  std::string section;
  std::string key;
};

class Store {
 public:
  using TimePoint = std::chrono::steady_clock::time_point;
  static constexpr size_t MAX_SECTION_BYTES = 64 * 1024;

  // Reads all sections. A section that does not parse is set aside and is
  // empty. i_backend must outlive the store.
  static Store open(ports::KvBackend& i_backend);

  std::optional<Value> get(const SettingKey& i_setting) const;
  const Section* section(std::string_view i_name) const;

  // Each change marks its section. A bad name or the key "version" is an error.
  std::expected<void, base::Error> set(const SettingKey& i_setting,
                                       Value i_value);
  void remove(const SettingKey& i_setting);
  void setVersion(std::string_view i_section, int64_t i_version);

  // Writes the marked sections when 0.5 s passed after the last change. The
  // 0.5 s start at the first tick after the change.
  void tick(TimePoint i_now);
  // Writes all marked sections now.
  void flush();
  // Whether a section waits to be written.
  bool hasPending() const;

  // A typed read with a default. A value of another type gives the default.
  template <class T>
  T getOr(const SettingKey& i_setting, const T& i_default) const;
};

}  // namespace iv::kvstorage
```

A feature reads and writes its settings like this:

```cpp
// modules/logcat/app: the settings of the log table.
struct UiSettings {
  bool wrapLines = false;
  std::vector<int64_t> columnWidths;
};

UiSettings readUiSettings(const kvstorage::Store& i_store) {
  UiSettings settings;
  settings.wrapLines =
      i_store.getOr({"logcat.ui", "wrapLines"}, settings.wrapLines);
  // ...
  return settings;
}

// In the update of the feature:
case WrapToggled:
  state.ui.wrapLines = !state.ui.wrapLines;
  out.push_back(PutSetting{{"logcat.ui", "wrapLines"}, state.ui.wrapLines});
```

The text of a section on desktop, with a list of records:

```toml
version = 1
recent = ['ActivityManager', '\d+\s"(\w+)"']

[[filters]]
kind = 'negative'
tag = '''it's a 'quoted' tag'''

[[filters]]
kind = 'color'
color = 3
```

## 5. A section with a new version

This section describes how a feature changes the shape of its section.

1. The feature increases its version number in its code.
2. Its `read` function reads `Section::version`.
3. If the version is older, the function changes the old values to the new
   shape. It sends `PutSetting` for each new value and `RemoveSetting` for
   each old key. The last command sets the new version.
4. If the version is newer, the function reads the keys that it knows. It does
   not write the section. So an older build does not destroy the settings of a
   newer build.

## 6. Tests

This section lists the tests.

| Test | What it checks |
|---|---|
| `TomlCodecTest` | Each value type, also `Records`, goes to text and back with no change. The codec writes a regular expression as a literal string. It writes text with `'` and a line break as a multi-line literal string. A date stays unchanged. Bad text gives an error. |
| `StoreTest` | Uses a `MemoryKvBackend`. The store sets a bad section aside and keeps it empty. `tick` writes only after 0.5 s. `flush` writes all marked sections. A failed save stays marked. The store refuses the key `version`. Two stores on one backend change different keys, and both changes stay. For the same key, the later save wins. A removal in one store and a set in another both stay. A retry after a failed save merges again. |
| `DiskKvBackendTest` | A write replaces the file. A failed write leaves the old file. `setAside` renames the file. |
| `BrowserKvBackendTest` | Runs in Node with a fake `localStorage`, as `OpfsCacheStoreTest` does with `FakeOpfs.js`. A full `localStorage` fails the save and keeps the old text. |
| `RelayKvBackendTest` | `stored` changes what a load gives, and sends nothing. Two pages change different keys of one section, and both changes stay. |
| `LogcatEffectsTest` | `PutSetting` and `RemoveSetting` change the store. A bad name changes nothing. |
| `settings.test.ts` (extension) | The other tabs get each write, but not a set-aside section. The relay posts a write of another tab. The bridge gives it to the viewer. |
| Feature tests | Each `read` function gives the defaults for an empty store and for values of the wrong type. |

## 7. Risks

This section lists the risks and what the design does about each one.

| Risk | What the design does |
|---|---|
| A slow disk on Windows makes the write stop the UI. | The write is a few KB, at most once each 0.5 s. If a measurement shows a delay, `DiskKvBackend` can move the write to a thread of its own. The interface does not change. |
| Two windows or tabs change the same setting. The last write removes the change of the other one. | The intent accepts this. Changes to different settings stay on all targets. In VSCode, two writes in the time of one message can still conflict. |
| A window shows an old value after another window changed it. | The intent accepts this. The window shows the new value at its next start. |
| toml++ adds too much to the web build. | Measure the size of the web build before and after. The target is in INTENT.md. If it is too large, write a small TOML codec of our own. `TomlCodec` is the only part that changes. |
| The user writes a TOML file that the viewer cannot read. | The store sets the text aside as `<section>.bad` and uses the defaults. The user can find the text and correct it. |
| `localStorage` is full, or the browser blocks it. | `save` gives an error. The store logs it and tries again. The viewer works with the settings in memory. |

## 8. Measured results

This section gives the measured results.

| Item | Target | Result |
|---|---|---|
| Size that toml++ adds to `iv_logcat_web.wasm`, after `gzip -9` | Less than 100 KB | 50 KB (1,174,704 to 1,224,895 bytes) |
| Size that toml++ adds to `iv_logcat_web.wasm`, raw | | 138 KB (3,389,399 to 3,528,065 bytes) |
