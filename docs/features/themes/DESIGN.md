# Themes: design

This document describes how the design meets [INTENT.md](INTENT.md). The words theme, form, pick and saved pick have the meanings that INTENT.md gives. A **theme id** names one row of the drop-down: one theme in one form, such as Stone Light. The words setting, section, key and store have the meanings that [kvstorage](../kvstorage/INTENT.md) gives.

## 1. Summary

This section gives the main idea of the design.

The UI kit holds ten palettes, one for each theme id. A palette has the 16 colors, the 10 mark colors, the corner sizes and the form. `Look` carries a theme id in place of a mode. So every component that takes a `Look` draws with the picked theme and needs no other change.

One drop-down component, `ui::ThemeDropdown`, lists the ten rows. The device bar of the integrated app and the top bar of the logcat app use it. `ThemeSettings`, in `apps/common`, reads and writes the saved pick in the section `ui.theme`. With no saved pick, `Theme::forSystem` gives Graphite in the form of the system.

| As is | To be |
|---|---|
| One theme, Graphite, in a dark and a light form. | Five themes, each in a dark and a light form: ten palettes. |
| `Look` carries `ThemeMode`: dark or light. | `Look` carries a `ThemeId`. The palette of the id has its form. |
| `CORNER_RADIUS` is one fixed value, 2, for all controls and popups. | Each palette has its corner sizes. Graphite has 4 for controls and 6 for popups. |
| The integrated app and the logcat app each have a `ThemeChoice`: system, dark or light, chosen with three buttons. | One drop-down lists the ten theme ids. No saved pick means "follow the system". |
| The logcat app has a drop-down **Theme: Default** that changes nothing. | The one drop-down replaces it. |
| The pick is lost when the app closes. | The pick stays in the section `ui.theme`. The integrated app and the logcat app share it. |

### 1.1 Philosophy

This subsection lists the principles that the design follows.

- The UI kit owns the palettes. Nothing else holds a color.
- One theme id is one row of the drop-down: one theme in one form.
- A palette holds its colors, its marks, its corners and its form.
- Components get the theme only through `Look`.
- The app layer names a theme by its text name. It does not know colors.
- No saved pick means "follow the system".
- `ThemeSettings` is the only code that knows the section and the key.
- Updates stay pure. Effects and the main loop write the setting.
- A theme name that the app does not know counts as no saved pick.
- `ThemeTest` checks every palette with the rules of today.

### 1.2 Decisions

This subsection lists the main choices and the reason for each one.

| Question | Answer | Reason |
|---|---|---|
| Where do the palettes live? | In `Tokens.h` of the UI kit, behind `ui::Theme` | The components, the gallery and `ThemeTest` read them there now. Only the number of palettes changes. |
| Is a pick one value, or a theme and a form? | One value: `ThemeId`, with ten values | The drop-down lists rows, and a pick is one row. A palette keeps its form for the code that needs dark or light. |
| How does the app layer name a theme? | With the text name of the id, such as `stone-light` | `modules/integrated/app` does not depend on the UI kit. The settings keep the same text. |
| How does the state say "follow the system"? | The pick is empty (`std::nullopt`) | One value says which theme and whether to follow. A pick can never be "system" by mistake. |
| Is there a **System** row? | Yes, the first row, in italic, with a line under it. A click empties the pick, and removes the saved key | The user can go back to the system from the app. An empty pick is the same as a first start. |
| How is **System** italic? | `DropdownOption::italic` slants the letters of Inter Regular by about 10 degrees, as `Draw::text` adds them | The kit has no italic font. A font file for one word costs about 410 KB and room in the font atlas. |
| Where are the corner sizes? | In the palette: `corner` for controls, `popupCorner` for popups and dialogs | A theme sets its corners. The components get them from `Look`, as they get colors. |
| How do popups get their corners? | `popupCorner` is `corner` + 2 in each palette | Popups are larger than controls. The mockup shows this size. |
| Where is the saved pick? | Section `ui.theme`, key `theme`, version 1, in `ThemeSettings` of `apps/common` | All apps with a window link `apps/common`, on desktop and web. `PanelSettings` of the plugins works the same way. |
| Do the integrated app and the logcat app share the pick? | Yes | They use the same settings folder on desktop, and the same browser storage on the web. One theme for the tool is what the user expects. |
| Who writes the pick in the integrated app? | `IntegratedUpdate` sends `KeepTheme`. `IntegratedEffects` writes it | The update stays pure, and a test sees the command. |
| Who writes the pick in the logcat app? | The main loop of each target, after a frame in which `TopBarMemory::theme` changed | In the logcat app the theme is memory of the view, as now. The app layer of the logcat app does not hold it. |
| How does the list show the groups? | A new field `DropdownOption::groupStart` draws a line above the row | It is a small change to `Dropdown`. The rows stay ordinary options. |
| What do the scrcpy app and the terminal app use? | `Theme::forSystem`, each frame | They have no drop-down. They keep their behavior of today. |
| What does `Theme::apply` do? | It gives Dear ImGui the colors and the roundings of the palette | What Dear ImGui draws on its own, such as tooltips, then matches. |
| What does a picture run use? | The theme name after the file name, else `Theme::forSystem`. It reads and writes no settings | Pictures of each theme are easy to make, and a picture never changes the settings. |

## 2. High-level design

This section shows the parts and the data between them.

### 2.1 Blocks

```mermaid
flowchart LR
    subgraph Kit["modules/ui-kit"]
        Theme["ui::Theme<br/>(10 palettes)"]
        Look["ui::Look"]
        Drop["ui::ThemeDropdown"]
        Comp["Components<br/>(Button, Dropdown, ...)"]
    end
    subgraph Common["apps/common"]
        Set["ThemeSettings"]
    end
    Store["kvstorage::Store"]
    subgraph Integrated["Integrated app"]
        Bar["DeviceBar"]
        Shell["ShellView::themeOf"]
        Upd["IntegratedUpdate"]
        Eff["IntegratedEffects"]
    end
    subgraph Logcat["Logcat app"]
        Top["TopBar"]
        Mem["TopBarMemory::theme"]
    end
    Main["Main of each target"]

    Main -->|read at start| Set
    Set -->|get, set| Store
    Main -->|first state| Upd
    Bar -->|draw| Drop
    Drop -->|ThemeId| Bar
    Bar -->|ThemePicked name| Upd
    Upd -->|KeepTheme name| Eff
    Eff -->|write| Set
    Main -->|state.theme| Shell
    Shell -->|ThemeId| Look
    Top -->|draw| Drop
    Top -->|pick| Mem
    Main -->|"changed? write"| Set
    Mem -->|ThemeId| Look
    Main -->|apply| Theme
    Look --> Comp
    Comp -->|colors, corners| Theme
```

| Part | Where | What it does |
|---|---|---|
| `ui::Theme` | `modules/ui-kit` | Holds the ten palettes. Gives a color, a mark, the corners and the name of a theme id. Finds an id from a name. Gives the id for the form of the system. Applies a palette to Dear ImGui. |
| `ui::Look` | `modules/ui-kit` | Carries the theme id and the fonts to each component. |
| `ui::ThemeDropdown` | `modules/ui-kit` | The drop-down of **System** and the ten rows, with the lines between the themes and the chip **system**. Returns the id that the user clicked, or empty for **System**. |
| `ui::Dropdown` | `modules/ui-kit` | Gets `DropdownOption::groupStart`, which draws a line above a row. |
| `ThemeSettings` | `apps/common` | Reads the saved pick from `ui.theme`, and writes it. Knows the section, the key and the version. |
| `IntegratedState::theme` | `modules/integrated/app` | The saved pick as a name, or empty to follow the system. |
| `IntegratedUpdate` | `modules/integrated/app` | Takes `ThemePicked`, keeps the name, and sends `KeepTheme`. |
| `IntegratedEffects` | `apps/integrated-common` | Writes the pick for `KeepTheme`, with `ThemeSettings`. |
| `ShellView::themeOf` | `modules/integrated/ui` | Makes the theme id from the name in the state and the form of the system. |
| `DeviceBar` | `modules/integrated/ui` | Draws `ThemeDropdown` at the right end, and sends `ThemePicked`. |
| `TopBar` | `modules/logcat/ui` | Draws `ThemeDropdown` in the theme column, and keeps the pick in `TopBarMemory::theme`. |
| Main of each target | `apps/*` | Reads the saved pick at start. Makes the theme id of each frame, puts it in `Look`, and applies it. The logcat main loop also writes a pick. |

### 2.2 The integrated app starts

```mermaid
sequenceDiagram
    participant M as Main
    participant S as ThemeSettings
    participant K as Store
    participant R as mvu::Runtime
    participant V as ShellView
    participant T as ui::Theme

    M->>S: read(store)
    S->>K: getOr({"ui.theme", "theme"}, "")
    K-->>S: "stone-light", or ""
    S->>T: find(text)
    S-->>M: ThemeId, or empty
    M->>R: start with IntegratedState{theme = name, or empty}
    loop each frame
        M->>V: themeOf(state.theme, systemPrefersDark)
        V->>T: find(name), else forSystem(dark)
        V-->>M: ThemeId
        M->>T: apply(id)
        M->>M: look.theme = id, draw
    end
```

### 2.3 The user picks a theme in the integrated app

```mermaid
sequenceDiagram
    actor U as User
    participant B as DeviceBar
    participant D as ui::ThemeDropdown
    participant Up as IntegratedUpdate
    participant E as IntegratedEffects
    participant S as ThemeSettings
    participant M as Main

    U->>D: click "Deep Dark"
    D-->>B: THEME_ID_DEEP_DARK
    B->>Up: ThemePicked{"deep-dark"}
    Up->>Up: state.theme = "deep-dark"
    Up->>E: KeepTheme{"deep-dark"}
    E->>S: write(store, "deep-dark")
    Note over M: next frame
    M->>M: themeOf gives THEME_ID_DEEP_DARK
    M->>M: apply, and draw the whole window with it
```

A click on **System** goes the same way with no name: `ThemePicked{}` empties `state.theme`, and `KeepTheme{}` removes the key. The next frame follows the system.

### 2.4 The system changes while the app follows it

```mermaid
sequenceDiagram
    participant OS as System
    participant M as Main
    participant V as ShellView

    OS->>M: theme changed (SDL event)
    M->>V: themeOf(empty, systemPrefersDark = false)
    V-->>M: THEME_ID_GRAPHITE_LIGHT
    M->>M: apply, draw
```

With a saved pick, `themeOf` returns the pick, and the event changes nothing.

### 2.5 The user picks a theme in the logcat app

```mermaid
sequenceDiagram
    actor U as User
    participant Top as TopBar
    participant Mem as TopBarMemory
    participant M as Main of the logcat app
    participant S as ThemeSettings

    M->>S: read(store), at start
    S-->>M: ThemeId, or empty
    M->>Mem: theme = it
    U->>Top: click "Slate Light"
    Top->>Mem: theme = THEME_ID_SLATE_LIGHT
    M->>M: after the frame: theme changed
    M->>S: write(store, THEME_ID_SLATE_LIGHT)
    M->>M: apply, and draw the next frame with it
```

## 3. Low-level design

This section shows the classes and how they connect.

```mermaid
classDiagram
    class ThemeId {
        <<enum>>
        GRAPHITE_DARK
        GRAPHITE_LIGHT
        DEEP_DARK
        DEEP_LIGHT
        STUDIO_DARK
        STUDIO_LIGHT
        STONE_DARK
        STONE_LIGHT
        SLATE_DARK
        SLATE_LIGHT
    }
    class Palette {
        +string_view name
        +string_view label
        +ThemeMode mode
        +array~Color,16~ colors
        +array~Color,10~ marks
        +float corner
        +float popupCorner
    }
    class Theme {
        +palette(ThemeId) Palette$
        +color(ThemeId, ColorToken) Color$
        +mark(ThemeId, MarkColor) Color$
        +find(string_view) optional~ThemeId~$
        +forSystem(bool dark) ThemeId$
        +apply(ThemeId)$
        +packed(Color) uint32$
    }
    class Look {
        +ThemeId theme
        +FontSet fonts
    }
    class ThemeDropdown {
        +draw(ThemeDropdownSpec, Look) optional~ThemePick~$
    }
    class ThemeDropdownSpec {
        +const char* id
        +ThemeId shown
        +bool followsSystem
    }
    class ThemePick {
        +optional~ThemeId~ theme
    }
    class DropdownOption {
        +string_view label
        +string_view chip
        +bool groupStart
        +bool italic
    }
    class ThemeSettings {
        +SECTION = "ui.theme"
        +VERSION = 1
        +read(const Store*) optional~ThemeId~$
        +write(Store&, ThemeId)$
    }
    class IntegratedState {
        +optional~string~ theme
    }
    class ThemePicked {
        +string name
    }
    class KeepTheme {
        +string name
    }
    class ShellView {
        +themeOf(optional~string~, bool) ThemeId$
    }
    class TopBarMemory {
        +optional~ThemeId~ theme
    }

    Theme --> Palette : holds 10
    Palette --> ThemeId : one for each
    Look --> ThemeId
    ThemeDropdown --> Theme : rows from
    ThemeDropdown --> DropdownOption : builds
    ThemeSettings --> Theme : find, name
    ShellView --> Theme : find, forSystem
    IntegratedState ..> ThemePicked : set by
    IntegratedState ..> KeepTheme : sends
    TopBarMemory --> ThemeId
```

The integrated app layer holds the name, not `ThemeId`, because it does not depend on the UI kit. `ThemeMode` stays, as the form of a palette.

## 4. Pseudocode

This section sketches the main interfaces.

### 4.1 The palettes

```cpp
// modules/ui-kit/include/iv/ui/Tokens.h
enum ThemeId : uint8_t { THEME_ID_GRAPHITE_DARK = 0, THEME_ID_GRAPHITE_LIGHT,
                         THEME_ID_DEEP_DARK, ..., THEME_ID_SLATE_LIGHT, THEME_ID_MAX };

struct Palette {
  std::string_view name;    // kept in the settings: "stone-light"
  std::string_view label;   // shown in the list: "Stone Light"
  ThemeMode mode;
  std::array<Color, COLOR_TOKEN_MAX> colors;
  std::array<Color, MARK_COLOR_MAX> marks;
  float corner;             // controls
  float popupCorner;        // popups and dialogs: corner + 2
};

inline constexpr std::array<Palette, THEME_ID_MAX> PALETTES = {{
    {"graphite-dark", "Graphite Dark", THEME_MODE_DARK, {...}, {...}, 4.0F, 6.0F},
    ...
}};
```

### 4.2 The theme

```cpp
// modules/ui-kit/include/iv/ui/Theme.h
class Theme {
 public:
  static const Palette& palette(ThemeId i_id);
  static Color color(ThemeId i_id, ColorToken i_token);
  static Color mark(ThemeId i_id, MarkColor i_mark);
  static std::optional<ThemeId> find(std::string_view i_name);
  static ThemeId forSystem(bool i_systemPrefersDark);  // Graphite, dark or light
  static uint32_t packed(Color i_color);
  static void apply(ThemeId i_id);  // colors, FrameRounding, PopupRounding, GrabRounding
};

// A component, where it used CORNER_RADIUS:
Draw::fill(area, back, Theme::palette(i_look.theme).corner);
```

### 4.3 The drop-down

```cpp
// modules/ui-kit/include/iv/ui/ThemeDropdown.h
struct ThemeDropdownSpec {
  const char* id = "theme";
  ThemeId shown = THEME_ID_GRAPHITE_DARK;
  bool followsSystem = false;  // System is chosen, the shown row gets the chip "system"
};
struct ThemePick { std::optional<ThemeId> theme; };  // empty: System
// ThemeDropdown::WIDTH = 170: the device bar and the logcat theme column use it.

std::optional<ThemePick> ThemeDropdown::draw(const ThemeDropdownSpec& i_spec,
                                             const Look& i_look) {
  // System, then ten options from the palettes. A new theme starts a group.
  options[0] = {.label = "System", .italic = true};
  for each id: options[id + 1] = {.label = palette(id).label,
                                  .chip = (id == shown && followsSystem) ? "system" : "",
                                  .groupStart = palette(id).mode == THEME_MODE_DARK};
  picked = Dropdown::draw({.id = i_spec.id, .icon = ICON_PALETTE,
                           .label = palette(shown).label, .options = options,
                           .chosen = followsSystem ? 0 : shown + 1,
                           .width = WIDTH, .listWidth = 210},
                          i_look);
  // Row 0: ThemePick{}. Row n: ThemePick{ThemeId(n - 1)}.
}

// Draw::text, for a Label with slanted = true: after AddText, each new vertex
// moves right by (middle of the line - y) * 0.18.
```

### 4.4 The saved pick

```cpp
// apps/common/ThemeSettings.h
class ThemeSettings {
 public:
  static constexpr std::string_view SECTION = "ui.theme";
  static constexpr int64_t VERSION = 1;
  // Empty with no store, no key, or a name that no palette has.
  static std::optional<ui::ThemeId> read(const kvstorage::Store* i_store);
  // Empty: removes the key. Logs a warning if the store cannot keep it.
  static void write(kvstorage::Store& o_store, std::optional<ui::ThemeId> i_id);
};
```

### 4.5 The integrated app

```cpp
// IntegratedState: std::optional<std::string> theme;  empty: follow the system
// IntegratedMsg:   struct ThemePicked { std::optional<std::string> name; };  empty: System
// IntegratedCmd:   struct KeepTheme { std::optional<std::string> name; };    empty: remove

[&](const ThemePicked& i_picked) {
  state.theme = i_picked.name;
  out.push_back(KeepTheme{i_picked.name});
}

// IntegratedEffects::run
[this](const KeepTheme& i_keep) {
  if (m_settings == nullptr) return;
  if (!i_keep.name) {
    ThemeSettings::write(*m_settings, std::nullopt);
  } else if (const auto id = ui::Theme::find(*i_keep.name)) {
    ThemeSettings::write(*m_settings, *id);
  }
}

// ShellView
ui::ThemeId ShellView::themeOf(const std::optional<std::string>& i_name,
                               bool i_systemPrefersDark) {
  if (i_name) {
    if (const auto id = ui::Theme::find(*i_name)) return *id;
  }
  return ui::Theme::forSystem(i_systemPrefersDark);
}

// DeviceBar, at the right end. look.theme is the theme in use.
if (const auto picked = ui::ThemeDropdown::draw(
        {.shown = i_look.theme, .followsSystem = !i_state.theme}, i_look)) {
  // System sends no name.
  i_dispatch.send(ThemePicked{picked->theme ? name of *picked->theme : std::nullopt});
}
```

### 4.6 The main loop of the logcat app

```cpp
memory.top.theme = options.screenshot ? options.theme : ThemeSettings::read(store);
std::optional<ui::ThemeId> kept = memory.top.theme;
while (window.open()) {
  look.theme = memory.top.theme.value_or(ui::Theme::forSystem(window.systemPrefersDark()));
  ui::Theme::apply(look.theme);
  draw(look, memory);
  if (memory.top.theme != kept && store != nullptr) {
    ThemeSettings::write(*store, memory.top.theme);  // empty after System: removed
  }
  kept = memory.top.theme;
}
```

## 5. Tests

This section lists what the tests check.

| Test | What it checks |
|---|---|
| `ThemeTest` | Each of the ten palettes passes the checks of today: text and secondary text on the six backgrounds, the accent text, the hit text, and each mark on the table and on the selection, all with a contrast of at least 4.5. Each name is different, and `find(palette(id).name)` gives `id`. `forSystem` gives Graphite in the right form. `apply` gives Dear ImGui the roundings of the palette. |
| `ThemeSettingsTest` (in `tests/apps`) | A written pick reads back. Writing no pick removes it. A name that no palette has reads as empty. No store, or no key, reads as empty. |
| `IntegratedUpdateTest` | `ThemePicked` keeps the name and sends `KeepTheme` with it. `ThemePicked` with no name empties the theme and sends `KeepTheme` with no name. |
| `HandOverTest` (in `tests/integrated/common`) | `IntegratedEffects` writes the pick of `KeepTheme` into the store, removes it for no name, and does nothing with no store. |
| `IntegratedViewTest` | The device bar shows the theme drop-down at its right end, also when adb is not reachable, and sends the pick, or no name for **System**. `ShellView::themeOf` gives the picked theme, or the system's for no name or a name that no palette has. |
| `ComponentsTest` | A row with `groupStart` has a line above it. `ThemeDropdown` returns the id of the clicked row, and an empty pick for **System**. |
