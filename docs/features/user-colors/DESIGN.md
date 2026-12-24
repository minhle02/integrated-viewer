# User colors: design

This document describes how the design meets [INTENT.md](INTENT.md). The words hue, true color, shade, user color, style and picker have the meanings that INTENT.md gives. The words setting, section and store have the meanings that [kvstorage](../kvstorage/INTENT.md) gives. A **look** is a user color together with a style: what a filter gives its lines.

## 1. Summary

This section gives the main idea of the design.

The data of a user color is two small numbers: a hue and a shade. It lives in `table-model`, next to `RowStyle`. Filters, quick command groups, the settings and the wire keep only these numbers. One table, `ui::UserPalette` in `table-model`, holds the 40 RGB values. The UI kit draws with it, and holds the picker, `ui::ColorPicker`, and the **Text** box, `ui::ColorPreview`. A TypeScript UI gets the 40 values from the app in a state part, `UserColorsSection`. So a change to the colors is a change in one file.

| As is | To be |
|---|---|
| A filter color and a group color are a `MarkColor`: one of the 10 marks of the theme. | They are a `UserColor`: one of 8 hues in one of 5 shades. |
| The 10 marks are quiet, and they differ in each theme. | The 40 user colors are fixed and the same in every theme. Row 3 is the true colors. |
| The marks color filters, levels, status dots, the terminal text and the plugins. | The marks keep all of these except filters and groups. |
| A filter colors the text of its lines. | A filter has a style: **Color** colors the text, **Highlight** fills the background. |
| `ui::SwatchPicker` shows 10 squares. | `ui::ColorPicker` shows the 8 true colors and **More colors**, which opens all 40. |
| `RowStyle::mark` carries a level color or a filter color, with `wholeRow` to tell them apart. | `RowStyle::mark` carries a level color only. `RowStyle::look` carries the look of a filter. |
| The wire carries a mark number. VSCode maps it to a color of the VSCode theme. | The wire carries a hue and a shade. The page gets the RGB values from `UserColorsSection`. |
| Saved filters keep a mark number. Saved groups keep a mark name. | Both keep a name such as `blue-lighter`. Filters also keep the style. Old values are read once, through one table. |

### 1.1 Philosophy

This subsection lists the principles that the design follows.

- A user color is data: a hue and a shade.
- Features keep user colors. They never hold RGB values.
- `ui::UserPalette` is the only place that has the RGB values.
- The 40 colors do not depend on the theme.
- A user color never changes for readability.
- Highlight text is black or white, from contrast.
- The marks stay theme colors for levels and states.
- One picker for every feature: `ui::ColorPicker`.
- The picker owns its menu. The features keep no state for it.
- Settings keep names, not numbers.
- One table maps the old marks to user colors.
- TypeScript gets the colors from the app, not from a copy.

### 1.2 Decisions

This subsection lists the main choices and the reason for each one.

| Question | Answer | Reason |
|---|---|---|
| Where does the type `UserColor` live? | In `table-model`, in `iv/ui/UserColor.h` | `logcat/app`, `terminal/core` and `terminal/app` depend on `table-model`, not on the UI kit. `MarkColor` and `RowStyle` live there for the same reason. |
| Is a user color one number or two? | Two: `UserHue` and `UserShade` | Code reads the hue and the shade, such as "is it a true color?". The wire and the settings have room for both. |
| Where are the RGB values? | In `ui::UserPalette`, in `table-model`, as a table of 40 values `0xRRGGBB` | The UI kit draws with them, and the client sends them to a TypeScript UI. The client is built without the UI kit (the VSCode engine is), so the table cannot be in the UI kit. `table-model` has no Dear ImGui. A test checks the table against the rule of INTENT.md. |
| Are the values made at run time? | No. They are written in the table | The table is easy to read and to change one value in. The test keeps it true to the rule. |
| What is the name of a user color in the settings? | The hue, and the shade after a `-` when it is not true: `blue`, `blue-lighter` | A name stays right if the order of the hues or the shades changes. The old group names `red`, `orange`, `yellow`, `green` and `blue` keep their meaning. |
| How are old values read? | `UserColors::fromMark` maps each of the 10 marks to one user color | One table, for the filter settings (numbers) and the group settings (names). INTENT.md 3.7 gives the table. |
| Do the settings get a new version? | Yes. `logcat.filters` and the quick command section go to version 2 | Version 1 means old values. An older app does not keep a list of a newer version, as now. |
| What does `RowStyle` carry? | `mark` for the level, `look` for a filter, `dim` and `faint`. `wholeRow` goes | A look always takes the whole row, and a level mark never does. Two fields say it without a flag. |
| How does the table draw Highlight? | It fills the row with the color and draws all columns in the ink color | The row reads as one highlighted line, as in the mockup. |
| How does a selected row in Highlight look? | It keeps its color, with a frame of 2 pixels in the focus color | The selection background under black text is not readable on dark themes. The frame shows the selection and keeps the highlight. |
| Where is the open state of **More colors**? | In a Dear ImGui popup, with an id from the picker | Dear ImGui keeps popup state. The dialogs need no new memory. |
| How does the button show a pick that is not true? | A small square of the picked color, before the words **More colors** | The user sees the pick when no true color has a ring. |
| How does the **Text** box draw? | `ui::ColorPreview` draws the word **Text** on the table color, in a look | The box shows the line as the log will show it. The gallery can show it alone. |
| Does the filter dialog get new memory? | No. The style is a field of `FilterItem`, which the dialog edits now | The dialog edits the item, as it does for the color. |
| How does a TypeScript UI get the colors? | A new state part, `UserColorsSection`: the names of the hues and the shades, and the RGB and the ink of each color | The app sends a part only when its bytes change. This part never changes, so it goes once, at the start. No TypeScript copy can be out of date. |
| How does the wire carry a look? | A struct `UserColor` (hue, shade) and an enum `UserColorStyle`, in `FilterSpec` and in `Row` | A struct field of a table is optional, so "no color" needs no extra flag. |
| What happens to the old fields? | `FilterSpec.color` and `Row.whole_row` are marked `deprecated`. New fields go at the end of their tables | The field ids stay. Code that an integrator made from the schema keeps working for the other fields. |
| What do the marks keep? | Levels, the error red of fields, status dots, the terminal palette, the plugins, the match marks of the suggestions | Those colors have a meaning in the theme. INTENT.md keeps them. |

## 2. High-level design

This section shows the parts and the data between them.

### 2.1 Blocks

```mermaid
flowchart LR
    subgraph TM["modules/table-model"]
        UC["UserColor, UserLook<br/>UserColors (names, fromMark)"]
        UP["UserPalette<br/>(40 RGB, ink)"]
        RS["RowStyle"]
    end
    subgraph Kit["modules/ui-kit"]
        CP["ColorPicker"]
        PV["ColorPreview"]
        VT["VirtualTable"]
    end
    subgraph Logcat["modules/logcat"]
        FI["FilterItem<br/>color, style"]
        RC["RowColor, RowStyles"]
        AS["AppSettings"]
        FD["FilterDialog, FilterPanel"]
        SW["StateWriter, IntentReader"]
    end
    subgraph Term["modules/terminal"]
        QG["QuickGroup.color"]
        QS["QuickSettings"]
        QD["QuickDialog, TerminalParts"]
    end
    TS["TypeScript UI<br/>(VSCode, integrators)"]
    Store["kvstorage::Store"]

    FI --> UC
    QG --> UC
    RC -->|look| RS
    RS --> UC
    VT -->|RGB of look| UP
    FD --> CP
    FD --> PV
    QD --> CP
    QD -->|tab color| UP
    CP --> UP
    PV --> UP
    AS -->|names| UC
    QS -->|names| UC
    AS --> Store
    QS --> Store
    SW -->|UserColorsSection| TS
    SW --> UP
    TS -->|FilterSpec with user_color, style| SW
```

| Part | Where | What it does |
|---|---|---|
| `UserColor`, `UserLook`, `UserColors` | `modules/table-model` | The hue and the shade, the look (a color and a style), the names in the settings, and the map from the old marks. No RGB. |
| `RowStyle` | `modules/table-model` | How a row is colored: `mark` for a level, `look` for a filter, `dim`, `faint`. |
| `UserPalette` | `modules/table-model` | The 40 RGB values, the ink (black or white) of each one, and the label such as **Blue lighter**. |
| `ColorPicker` | `modules/ui-kit` | The 8 true colors and **More colors**, with the menu of 40. Replaces `SwatchPicker`. |
| `ColorPreview` | `modules/ui-kit` | The **Text** box. |
| `VirtualTable` | `modules/ui-kit` | Draws a row in its look: the text color, or the fill, the ink and the selection frame. |
| `ListRow` | `modules/ui-kit` | Gets `look`: the label of a filter in its color, or highlighted. `mark`, a square, stays for the quick filter. |
| `FilterItem` | `modules/logcat/app` | Keeps `color` (an optional `UserColor`) and `style`. |
| `RowColor`, `RowStyles` | `modules/logcat/app` | Give the look of the filter that colors a row, and put it in `RowStyle::look`. |
| `AppSettings` | `modules/logcat/app` | Reads and writes the color and the style of each saved filter. Reads version 1 through `fromMark`. |
| `FilterDialog`, `FilterPanel` | `modules/logcat/ui` | The **Color** row with the picker, the **Style** row with the segmented control and the **Text** box, the names in their look. When the user picks the kind **Color** and there is no color, the dialog gives Cyan at once, so that the **Text** box shows it. |
| `StateWriter`, `IntentReader` | `modules/logcat/client` | Write the look of rows and filters, and `UserColorsSection`. Read and check the look of a filter from an intent. |
| `QuickGroup`, `QuickCommands` | `modules/terminal/core` | Keep the color of a group. Give the next free true color. |
| `QuickSettings` | `modules/terminal/app` | Reads and writes the color name of each group. Reads old names through `fromMark`. |
| `QuickDialog`, `TerminalParts` | `modules/terminal/ui` | The picker on each group, and the color of each tab. |
| TypeScript UI | `apps/vscode/webview` | Makes its colors from `UserColorsSection`. Has the same picker, **Style** row and **Text** box in the filter form. |

### 2.2 The user picks a color and a style in the filter dialog

```mermaid
sequenceDiagram
    actor U as User
    participant D as FilterDialog
    participant P as ColorPicker
    participant V as ColorPreview
    participant A as Filters update
    participant T as VirtualTable

    U->>D: open Edit filter
    D->>P: draw(chosen = item.color)
    U->>P: click More colors
    P->>P: open popup "more"
    U->>P: click Blue lighter
    P-->>D: UserColor{BLUE, LIGHTER}
    D->>D: item.color = Blue lighter
    U->>D: click Highlight
    D->>D: item.style = HIGHLIGHT
    D->>V: draw(look = {Blue lighter, HIGHLIGHT})
    U->>D: Apply
    D->>A: FilterChanged{item}, FiltersApplyPressed
    A->>A: keep the list: PutVersion and PutSetting of logcat.filters
    Note over A,T: The engine does not see the look. The next frame draws the rows.
    T->>T: row with look: fill, ink, frame if selected
```

### 2.3 A row is drawn

```mermaid
sequenceDiagram
    participant S as RowStyles
    participant C as RowColor
    participant T as VirtualTable
    participant P as UserPalette

    T->>S: of(list, filters, row)
    S->>C: of(filters, marks of the row)
    C-->>S: UserLook, or none
    alt a look
        S-->>T: RowStyle{look}
        T->>P: rgb(look.color)
        alt TEXT
            T->>T: all columns in the RGB
        else HIGHLIGHT
            T->>P: ink(look.color)
            T->>T: fill the row, all columns in the ink
            T->>T: if selected: frame in the focus color, no selection fill
        end
    else no look
        S-->>T: RowStyle{mark of the level, dim, faint}
        T->>T: as now
    end
```

### 2.4 A TypeScript UI gets the colors

```mermaid
sequenceDiagram
    participant A as AppClient
    participant W as StateWriter
    participant P as UserPalette
    participant UI as TypeScript UI

    A->>W: write(SECTION_KIND_USER_COLORS, state)
    W->>P: rgb, ink of each of the 40
    W-->>A: UserColorsSection bytes
    A->>UI: State{UserColorsSection}
    Note over A: The bytes never change, so the part is not sent again.
    UI->>UI: keep 40 RGB and ink, and the names
    A->>UI: State{LogSection: rows with user_color, style}
    UI->>UI: inline color, or background and ink
    UI->>A: intent FilterChanged{FilterSpec with user_color, style}
    A->>A: IntentReader checks hue < 8 and shade < 5
```

### 2.5 The app reads the saved filters and groups

```mermaid
sequenceDiagram
    participant M as Main
    participant L as AppSettings
    participant Q as QuickSettings
    participant N as UserColors
    participant K as Store

    M->>L: read(store)
    L->>K: version of logcat.filters
    alt version 1
        L->>N: fromMark(number)
    else version 2
        L->>N: find(name), style from "text" or "highlight"
    end
    L-->>M: filters with color and style
    M->>Q: read(store)
    Q->>N: find(name)
    alt not a user color name
        Q->>Q: old mark name to MarkColor
        Q->>N: fromMark(mark)
    end
    Q-->>M: groups with color
    Note over L,Q: The next write uses version 2 and names.
```

## 3. Low-level design

This section shows the classes and their links.

```mermaid
classDiagram
    class UserHue {
        <<enum>>
        RED ORANGE YELLOW GREEN
        CYAN BLUE PURPLE MAGENTA
    }
    class UserShade {
        <<enum>>
        LIGHTEST LIGHTER TRUE
        DARKER DARKEST
    }
    class UserColorStyle {
        <<enum>>
        TEXT HIGHLIGHT
    }
    class UserColor {
        +UserHue hue
        +UserShade shade
    }
    class UserLook {
        +UserColor color
        +UserColorStyle style
    }
    class UserColors {
        +name(UserColor) string$
        +find(string_view) optional~UserColor~$
        +styleName(UserColorStyle) string_view$
        +findStyle(string_view) optional~UserColorStyle~$
        +fromMark(MarkColor) UserColor$
    }
    class RowStyle {
        +optional~MarkColor~ mark
        +optional~UserLook~ look
        +bool dim
        +bool faint
    }
    class UserPalette {
        +rgb(UserColor) Rgb$
        +ink(UserColor) Rgb$
        +label(UserColor) string$
        +hueLabel(UserHue) string_view$
        +shadeLabel(UserShade) string_view$
        +contrast(Rgb, Rgb) double$
    }
    class ColorPicker {
        +draw(ColorPickerSpec, Look) optional~UserColor~$
    }
    class ColorPickerSpec {
        +const char* id
        +optional~UserColor~ chosen
    }
    class ColorPreview {
        +draw(ColorPreviewSpec, Look)$
    }
    class ColorPreviewSpec {
        +const char* id
        +optional~UserLook~ look
        +string_view text
    }
    class FilterItem {
        +Filter filter
        +string name
        +optional~UserColor~ color
        +UserColorStyle style
    }
    class RowColor {
        +of(items, matching) optional~UserLook~$
    }
    class QuickGroup {
        +uint32 id
        +string name
        +UserColor color
        +commands
    }
    class QuickCommands {
        +nextFreeColor(groups) UserColor$
    }

    UserColor --> UserHue
    UserColor --> UserShade
    UserLook --> UserColor
    UserLook --> UserColorStyle
    RowStyle --> UserLook
    UserColors --> UserColor
    UserPalette --> UserColor
    ColorPicker --> UserPalette
    ColorPicker --> ColorPickerSpec
    ColorPreview --> UserPalette
    ColorPreview --> ColorPreviewSpec
    FilterItem --> UserColor
    FilterItem --> UserColorStyle
    RowColor --> UserLook
    QuickGroup --> UserColor
    QuickCommands --> QuickGroup
```

`UserHue`, `UserShade`, `UserColorStyle`, `UserColor`, `UserLook`, `UserColors`, `UserPalette` and `RowStyle` are in `table-model`. `MarkColor` moves to a header of its own there, `iv/ui/MarkColor.h`, which `RowStyle.h` and `UserColor.h` include. `ColorPicker` and `ColorPreview` are in the UI kit. `SwatchPicker` goes: the filter dialog, the quick dialog and the gallery were its only users.

## 4. Pseudocode

This section sketches the main interfaces.

### 4.1 The data

```cpp
// modules/table-model/include/iv/ui/UserColor.h
enum UserHue : uint8_t { USER_HUE_RED = 0, USER_HUE_ORANGE, USER_HUE_YELLOW, USER_HUE_GREEN,
                         USER_HUE_CYAN, USER_HUE_BLUE, USER_HUE_PURPLE, USER_HUE_MAGENTA,
                         USER_HUE_MAX };
// From light to dark. USER_SHADE_TRUE is the true color.
enum UserShade : uint8_t { USER_SHADE_LIGHTEST = 0, USER_SHADE_LIGHTER, USER_SHADE_TRUE,
                           USER_SHADE_DARKER, USER_SHADE_DARKEST, USER_SHADE_MAX };
enum UserColorStyle : uint8_t { USER_COLOR_STYLE_TEXT = 0, USER_COLOR_STYLE_HIGHLIGHT,
                                USER_COLOR_STYLE_MAX };

struct UserColor {
  UserHue hue = USER_HUE_BLUE;
  UserShade shade = USER_SHADE_TRUE;
  bool operator==(const UserColor&) const = default;
};

// What a filter gives its lines.
struct UserLook {
  UserColor color;
  UserColorStyle style = USER_COLOR_STYLE_TEXT;
  bool operator==(const UserLook&) const = default;
};

class UserColors {
 public:
  // "blue" for a true color, else "blue-lighter".
  static std::string name(UserColor i_color);
  // The reverse of name(). Empty for any other text.
  static std::optional<UserColor> find(std::string_view i_name);
  // "text" or "highlight".
  static std::string_view styleName(UserColorStyle i_style);
  static std::optional<UserColorStyle> findStyle(std::string_view i_name);
  // The user color that takes the place of an old mark (INTENT.md 3.7).
  static UserColor fromMark(MarkColor i_mark);
};

// modules/table-model/include/iv/ui/RowStyle.h
struct RowStyle {
  std::optional<MarkColor> mark;  // the level's color; a look takes its place
  std::optional<UserLook> look;   // a filter's; it takes the whole row
  bool dim = false;               // a look or a mark takes its place
  bool faint = false;             // a look or a mark takes its place
};
```

### 4.2 The palette

The table holds the colors of INTENT.md 3.1, with each channel rounded half up:

| Shade | Red | Orange | Yellow | Green | Cyan | Blue | Purple | Magenta |
|---|---|---|---|---|---|---|---|---|
| lightest | `#ff9999` | `#ffcc99` | `#ffff99` | `#99ff99` | `#99ffff` | `#9999ff` | `#cc99ff` | `#ff99ff` |
| lighter | `#ff4d4d` | `#ffa64d` | `#ffff4d` | `#4dff4d` | `#4dffff` | `#4d4dff` | `#a64dff` | `#ff4dff` |
| true | `#ff0000` | `#ff8000` | `#ffff00` | `#00ff00` | `#00ffff` | `#0000ff` | `#8000ff` | `#ff00ff` |
| darker | `#b30000` | `#b35a00` | `#b3b300` | `#00b300` | `#00b3b3` | `#0000b3` | `#5a00b3` | `#b300b3` |
| darkest | `#730000` | `#733a00` | `#737300` | `#007300` | `#007373` | `#000073` | `#3a0073` | `#730073` |

```cpp
// modules/table-model/include/iv/ui/UserPalette.h
using Rgb = uint32_t;  // 0xRRGGBB
// Row by row as above: index = shade * USER_HUE_MAX + hue.
// USER_COLOR_COUNT (in UserColor.h) is USER_SHADE_MAX * USER_HUE_MAX.
inline constexpr std::array<Rgb, USER_COLOR_COUNT> USER_COLORS = {...};

class UserPalette {
 public:
  static Rgb rgb(UserColor i_color);
  // Black or white: the one with more contrast on rgb(i_color). At least 4.5.
  static Rgb ink(UserColor i_color);
  // "Blue lighter", or "Blue" for a true color.
  static std::string label(UserColor i_color);
  static std::string_view hueLabel(UserHue i_hue);        // "Blue"
  static std::string_view shadeLabel(UserShade i_shade);  // "lighter", "" for true
  // As the web accessibility guidelines define it: from 1 to 21.
  static double contrast(Rgb i_first, Rgb i_second);
};

// modules/ui-kit/src/Draw.h: the kit's components draw with these.
static uint32_t Draw::user(UserColor i_color);     // rgb(), packed for Dear ImGui
static uint32_t Draw::userInk(UserColor i_color);  // ink(), packed
```

### 4.3 The picker

```cpp
// modules/ui-kit/include/iv/ui/ColorPicker.h
struct ColorPickerSpec {
  const char* id = "colors";
  std::optional<UserColor> chosen = {};  // none, as for a filter with no color
};

class ColorPicker {
 public:
  // The width of draw(): 8 squares and the button, to lay out a row.
  static float width(const Look& i_look);
  // The color clicked, in the row or in the menu, if one was.
  static std::optional<UserColor> draw(const ColorPickerSpec& i_spec, const Look& i_look);
};

std::optional<UserColor> ColorPicker::draw(spec, look) {
  PushID(spec.id);
  for (hue in 0..USER_HUE_MAX) {
    swatch({hue, USER_SHADE_TRUE});  // fill rgb(); ring if chosen (focus) or hovered (strong)
  }
  const bool other = spec.chosen && spec.chosen->shade != USER_SHADE_TRUE;
  // The picker draws this button itself, with Draw: a square of the chosen color when it
  // is not a true color, the words "More colors" and a chevron. Edged in the focus color
  // when `other`, as a ToggleButton that is on.
  if (moreButton("more", other ? optional(rgb(*spec.chosen)) : nullopt, look)) {
    OpenPopup("more");
  }
  if (BeginPopup("more")) {
    header("More colors", label(hovered or chosen));
    for (shade in 0..USER_SHADE_MAX) {
      if (shade == USER_SHADE_TRUE || shade == USER_SHADE_TRUE + 1) gap(SPACING_4);
      for (hue in 0..USER_HUE_MAX) swatch({hue, shade});  // a click closes the popup
    }
    note("Middle row: the true colors");
    EndPopup();
  }
  PopID();
  return clicked;
}
```

### 4.4 The **Text** box and the filter dialog

```cpp
// modules/ui-kit/include/iv/ui/ColorPreview.h
struct ColorPreviewSpec {
  const char* id = "preview";
  std::optional<UserLook> look = {};  // none: a plain line
  std::string_view text = "Text";
};
// A box of CONTROL_HEIGHT on COLOR_TOKEN_TABLE, edged in COLOR_TOKEN_LINE. The text is
// monospace, as in the log: in rgb() for TEXT, or in ink() on a fill of rgb() for HIGHLIGHT.
void ColorPreview::draw(const ColorPreviewSpec& i_spec, const Look& i_look);

// modules/logcat/ui/src/FilterDialog.cpp, after colorRow()
void styleRow(const ui::Look& i_look, FilterItem& o_item) {
  label("Style", i_look);
  if (o_item.filter.kind == FILTER_KIND_NEGATIVE) {
    ImGui::Dummy({0, ui::CONTROL_HEIGHT});  // the row stays, empty
    return;
  }
  constexpr std::array<std::string_view, ui::USER_COLOR_STYLE_MAX> STYLES = {"Color", "Highlight"};
  if (const auto style = ui::SegmentedControl::draw(
          {.id = "style", .labels = STYLES, .chosen = o_item.style}, i_look)) {
    o_item.style = static_cast<ui::UserColorStyle>(*style);
  }
  ImGui::SameLine(0.0F, ui::SPACING_12);
  std::optional<ui::UserLook> look;
  if (o_item.color) look = ui::UserLook{*o_item.color, o_item.style};
  ui::ColorPreview::draw({.look = look}, i_look);
}

// colorRow() calls ColorPicker::draw in place of SwatchPicker::draw.
// FilterRules::normalized gives a color filter with no color {CYAN, TRUE}, and clears the
// color of a negative filter, as now, and its style.
```

### 4.5 The rows

```cpp
// modules/logcat/app: FilterItem gets `std::optional<ui::UserColor> color` and
// `ui::UserColorStyle style = ui::USER_COLOR_STYLE_TEXT`.
// RowColor::of returns the look of the same filter that it picks now.
std::optional<ui::UserLook> RowColor::of(const std::vector<FilterItem>& i_items,
                                         std::span<const FilterId> i_matching);

// RowStyles::of
if (const auto look = RowColor::of(i_filters, RowList::marksAt(i_list, i_row))) {
  style.look = *look;
} else if (warning) { style.mark = ui::MARK_COLOR_YELLOW; } else ...  // as now

// modules/ui-kit/src/VirtualTable.cpp
uint32_t textColor(look, style, column) {
  if (style.look) {
    return packed(style.look->style == USER_COLOR_STYLE_HIGHLIGHT
                      ? UserPalette::ink(style.look->color)
                      : UserPalette::rgb(style.look->color));  // every column
  }
  // faint, secondary, mark, dim: as now, with no wholeRow
}

void rowBackground(look, style, area, selected) {
  const bool highlight = style.look && style.look->style == USER_COLOR_STYLE_HIGHLIGHT;
  if (highlight) {
    fill(area, UserPalette::rgb(style.look->color));
    if (selected) border(area.inset(1), COLOR_TOKEN_FOCUS, 2.0F);  // no selection fill
  } else if (selected) {
    fill(area, COLOR_TOKEN_SELECTED);  // as now
  }
}
```

### 4.6 The wire

```fbs
// modules/logcat/client/schema/view.fbs
enum UserColorStyle : ubyte { Text, Highlight }
struct UserColor { hue: ubyte; shade: ubyte; }

table FilterSpec {
  id: uint; kind: FilterKind; enabled: bool; name: string;
  color: ubyte = null (deprecated);
  when: Predicate (required);
  user_color: UserColor;  // none: no color
  style: UserColorStyle;
}

table Row {
  line: ulong;
  mark: ubyte = null;          // a MarkColor, for the level only
  whole_row: bool (deprecated);
  dim: bool; faint: bool;
  time: Cell; pid: Cell; tid: Cell; level: Cell; tag: Cell; message: Cell;
  user_color: UserColor;       // a filter's look; it takes the place of mark, dim and faint
  style: UserColorStyle;
}

struct UserSwatch { rgb: uint; ink: uint; }  // 0xRRGGBB

table UserColorsSection {
  hues: [string];     // "Red", ..., "Magenta"
  shades: [string];   // "lightest", "lighter", "", "darker", "darkest"
  true_shade: ubyte;  // 2
  swatches: [UserSwatch];  // index = shade * hues + hue
}

union Section { ..., NoticesSection, UserColorsSection }
```

```cpp
// modules/logcat/client: SectionKind gets SECTION_KIND_USER_COLORS, last.
// StateWriter writes the section from UserPalette, with no data from the state.
// IntentReader::filterOf refuses a FilterSpec whose user_color has hue >= USER_HUE_MAX or
// shade >= USER_SHADE_MAX, or whose style >= USER_COLOR_STYLE_MAX, as it refuses a bad kind now.
```

```ts
// apps/vscode/webview/core/UserColors.ts
interface ColorRef { hue: number; shade: number; }
class UserColors {
  static from(section: view.UserColorsSection): UserColors;
  rgb(color: ColorRef): string;   // "#4d4dff"
  ink(color: ColorRef): string;   // "#000000" or "#ffffff"
  label(color: ColorRef): string; // "Blue lighter"
  look(color: ColorRef | null, style): Look | null;  // null for none, or a color it lacks
  trueShade: number;
}
// Dom.ts applyLook(element, look): the class "looked", and "highlight" for that style,
// with the colors in the properties --look and --look-ink. RowTable#fillRow gives it to
// a row: viewer.css colors every column, or fills the row. The class "selected" on a
// highlighted row draws the frame. A row with mark keeps the classes m0 to m9 for its
// level. The filter list gives it to each name.
// FilterForm: the same picker (8 squares, More colors menu), the Style segments and the
// Text box. It sends user_color and style.
```

### 4.7 The settings

```cpp
// modules/logcat/app/src/AppSettings.cpp
// AppSettings::FILTERS_VERSION = 2.
// Version 2 record: color = "blue-lighter" (absent: no color), style = "highlight"
// (absent: text).
std::optional<ui::UserColor> colorOf(const kvstorage::Record& i_record, int64_t i_version) {
  const kvstorage::Scalar* const color = i_record.find("color");
  if (color == nullptr) return std::nullopt;
  if (i_version <= 1) {  // a mark number
    const int64_t* const number = std::get_if<int64_t>(color);
    if (number == nullptr || *number < 0 || *number >= ui::MARK_COLOR_MAX) return std::nullopt;
    return ui::UserColors::fromMark(static_cast<ui::MarkColor>(*number));
  }
  const std::string* const name = std::get_if<std::string>(color);
  return name ? ui::UserColors::find(*name) : std::nullopt;
}
// style: findStyle(text of "style").value_or(USER_COLOR_STYLE_TEXT).

// modules/terminal/app/src/QuickSettings.cpp
// QuickSettings::VERSION = 2. A group keeps color = UserColors::name(group.color).
std::optional<ui::UserColor> colorOf(std::string_view i_name) {
  if (const auto color = ui::UserColors::find(i_name)) return color;
  if (const auto mark = oldMarkOf(i_name)) return ui::UserColors::fromMark(*mark);  // olive, teal, ...
  return std::nullopt;  // the caller uses {BLUE, TRUE}
}

// modules/terminal/core: QuickCommands::nextFreeColor counts the groups of each true
// color, and returns the true color with the fewest, the first one on a tie.
```

## 5. Tests

This section lists what the tests check.

| Test | What it checks |
|---|---|
| `UserColorTest` (in `tests/table-model`) | `name` and `find` go both ways for all 40 colors. `find` refuses other text, such as `blue-` and `teal`. `findStyle` reads `text` and `highlight`, and refuses other text. `fromMark` gives the table of INTENT.md 3.7. |
| `UserPaletteTest` (in `tests/table-model`) | The true row is the 8 true colors, unchanged. Each other value is the true color mixed as INTENT.md 3.1 says, to within 1 in each channel. Each column goes from light to dark. `ink` has a contrast of at least 4.5 on each of the 40. `label` gives **Blue** and **Blue lighter**. |
| `ComponentsTest` | `ColorPicker` returns the true color that is clicked. **More colors** opens the menu, a click there returns that color and closes the menu. A chosen color that is not true shows the square in the button. `ColorPreview` draws in the look, and plain with no look. |
| `VirtualTableTest` | A row with a Text look draws every column in its RGB. A row with a Highlight look fills the row and draws in the ink. A selected Highlight row has the frame and no selection fill. A level mark still leaves the secondary columns dim. |
| `RowStylesTest`, `FiltersUpdateTest` | `RowColor::of` gives the look of the filter that it picks now. The look reaches `RowStyle::look`, with its style. Rows that no filter colors keep their level marks. |
| `FilterRulesTest` | A color filter with no color gets Cyan. A negative filter has no color. |
| `AppSettingsTest` | Version 2 colors and styles read back. Version 1 numbers read through `fromMark`, with the style Text. An unknown name or style reads as no color, or as Text. |
| `QuickSettingsTest` | New names read back. The old names `olive`, `teal`, `violet`, `pink` and `brown` read through `fromMark`. An unknown name reads as Blue. |
| `QuickCommandsTest` | `nextFreeColor` gives the true color that the fewest groups have, the first on a tie, and counts only true colors. |
| `DesktopUiTest` (in `tests/integration`) | In the filter dialog, a true color, a color of **More colors** and the style **Highlight** are set by clicks. The **Text** box, the empty **Style** row of a negative filter and the picker in **Manage quick commands** are checked by hand. |
| `AppClientTest` (in `tests/logcat/client`) | Rows and filters carry `user_color` and `style`. `UserColorsSection` holds the 40 values of `UserPalette`. It is sent once, because its bytes are the same each time. A hue, a shade or a style out of range refuses the filter. |
| `viewer.test.ts` (in `sdk/typescript/tests`) | The app in WebAssembly sends `UserColorsSection`, with 8 hues, 5 shades and 40 swatches. |
| `userColors.test.ts` (in `apps/vscode/tests`) | `UserColors.from` reads the section. A look is the text color, or the color behind the ink. A color the app does not have draws as none. The picker, the rows and the filter form need a browser: the user checks them by hand. |

## 6. Risks

This section lists what can go wrong, and what the design does about it.

| Risk | What the design does |
|---|---|
| Some user colors are hard to read as text on some themes, such as Blue on a dark theme (contrast 2.1) or Yellow on a light theme (contrast 1.1). | INTENT.md lets the user choose. The **Text** box shows the result on the log background before Apply. **Highlight** is readable with any color. |
| Old blue and violet filters were light marks on dark themes. As Blue and Purple, they are dark and harder to read there. | The table of INTENT.md 3.7 keeps the hue, which is what the user picked. The user can pick a lighter shade once. |
| An older app opens settings of version 2. | It does not keep a filter list of a newer version, as now. For a group, it reads `blue-lighter` as not known and uses blue. |
| An integrator UI reads `FilterSpec.color` or `Row.whole_row`. | The fields stay in the schema, marked `deprecated`. They are not written any more. The other fields keep their ids. |
| A Highlight row and a search hit both color the same text. | The hit draws on top with its own fill and text, as now on a colored row. |
