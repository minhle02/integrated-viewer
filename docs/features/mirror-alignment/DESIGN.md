# Mirror alignment: design

This document describes how the design meets [INTENT.md](INTENT.md). The words area, picture, bar, alignment, first mirror and second mirror have the meanings that INTENT.md gives. The words View panel, layout and mirror have the meanings that the [menu bar intent](../menu-bar/INTENT.md) gives.

## 1. Summary

This section gives the main idea of the design.

The alignment of each mirror is in the state of the shell, beside the layout. The View panel of the Integrated page draws a new section under the layouts, which sends `AlignPicked`. The update keeps the alignment, and gives `KeepAlign` so that the settings keep it. When the app draws a mirror, it gives the alignment of that mirror to `ScrcpyWidgetView::draw`. `Letterbox` puts the picture at the left, in the middle or at the right of the area. All the parts that use the picture's rectangle follow it.

| As is | To be |
|---|---|
| `Letterbox::fit` puts the picture in the middle of the area. `toVideo` and `clampToVideo` read the same place. | `Letterbox::fit`, `toVideo` and `clampToVideo` take a `scrcpy::Align`: `ALIGN_LEFT`, `ALIGN_CENTER` or `ALIGN_RIGHT`. `ALIGN_CENTER` is the default, so each caller that does not give one does not change. Up and down, the picture stays in the middle. |
| `ScrcpyWidgetView::draw` and `MirrorParts::area` draw the picture in the middle. | They take a `scrcpy::Align`, `ALIGN_CENTER` by default. `MirrorView` of the standalone app does not change. |
| `IntegratedState` has the page, the layout, the pending layout and the active widgets. | It also has `aligns`: an `integrated::PictureAlign` for each `integrated::Mirror`. |
| The View panel of the Integrated page draws `LayoutPicker`. | It draws `LayoutPicker`, then the new `AlignPicker`. |
| `LayoutSettings` keeps the layout in the section `integrated.layout`. | It also keeps the alignment of each mirror there, with the keys `first-mirror-align` and `second-mirror-align`. |

### 1.1 Philosophy

This subsection lists the principles that the design follows.

- The shell keeps what the user chose. The mirror draws where it is told.
- The shell does not know the mirror's geometry. The mirror does not know the shell. The app joins them.
- One place computes the picture's rectangle. All else reads it.
- The default is what is there now. A caller that does not change gets the picture in the middle.
- Small state, saved as words that a person can read.

### 1.2 Decisions

This subsection lists the choices that the design makes, and why.

| Question | Choice | Why |
|---|---|---|
| Where is the alignment kept while the app runs? | In `IntegratedState::aligns`, with one value for each mirror. | The alignment is a choice of the Integrated page, as the layout is. The standalone scrcpy app does not have it, so `MirrorState` does not change. |
| How does the shell name a mirror? | `integrated::Mirror`: `MIRROR_FIRST` and `MIRROR_SECOND`. `MIRROR_WIDGETS` gives the widget of each: `WIDGET_SCRCPY` and `WIDGET_SCRCPY_2`. | The section shows a row for each mirror of the layout. `IntegratedUpdate::widgetsOf` gives the widgets of the layout, so the picker tests the widget of each mirror. |
| Two enums for one choice? | Yes. `integrated::PictureAlign` is in `integrated/app`. `scrcpy::Align` is in `scrcpy/core`. `apps::MirrorAlign::of` turns the first into the second. | The shell does not know the features, as the [integrated view design](../integrated-view/DESIGN.md) says. `integrated/app` uses `iv_mvu` only, and `scrcpy/core` uses `iv_base` only. The app joins them, as it does for the displays. |
| Where does the alignment act? | In `Letterbox`. `fit` moves the picture across the free width: none of it at the left for `ALIGN_LEFT`, half for `ALIGN_CENTER`, all for `ALIGN_RIGHT`. `toVideo` and `clampToVideo` use the same `fit`. | The picture and the touches must use the same rectangle. One function makes it. |
| What follows the picture? | All that reads the rectangle that `MirrorParts::area` gets from `Letterbox::fit`: `Screen::draw` (the picture on the desktop, the place of the video's canvas on the web), the touches and the wheel, the overlay of the plugins, and the frame of the keyboard focus. | They read that rectangle now. No change to them. |
| The banner of a stopped mirror | It stays across the top of the area, as now. | It is about the mirror, not the picture. |
| The window of the plugin panel | It stays inside the area, as now. It does not follow the picture. | The panel opens at the top left of the area. A picture at the right leaves room for it. |
| The text of a mirror with no picture | It stays in the middle. `placeholder` does not take the alignment. | The intent. |
| What draws the section? | `integrated::AlignPicker::draw`, in `integrated/ui`. It draws a divider, the header **Picture alignment**, then a row for each mirror of the layout: the name, and a `ui::SegmentedControl` with **Left**, **Center** and **Right**. | The kit has the segmented control. The picker is beside `LayoutPicker`, which draws the other section. |
| The icons | Each label is an icon of Lucide, two spaces, and the word: `align-horizontal-justify-start`, `-center` and `-end`. They go into `ui/Icons.h` with the names of Lucide, as the others: `ICON_ALIGN_HORIZONTAL_JUSTIFY_START`, `_CENTER` and `_END`. | The fonts of the kit have the Lucide glyphs in the text font. `MirrorParts` makes its labels the same way. |
| The width of the names | The names are in a column as wide as the wider name, **Mirror 1** or **Mirror 2**, plus `SPACING_12`. | The three buttons of each row then line up. |
| Does a click close the panel? | No. `AlignPicker::draw` returns nothing. The panel's function returns what `LayoutPicker::draw` returns. | The intent: the user sees the picture move, and can set the other row. |
| What does the update do with `AlignPicked`? | It ignores a mirror or an alignment that is not valid, and the alignment that the mirror has. Else it changes the alignment and gives `KeepAlign`. | As `LayoutPicked` gives `KeepLayout`. |
| Can the user change an alignment while the dialog of the layout is open? | The message is taken, but the user cannot send it: the dialog is modal and the View panel is closed. | No rule is needed. |
| How is the alignment saved? | In the section `integrated.layout`, with the layout. The keys are `first-mirror-align` and `second-mirror-align`. The values are `left`, `center` and `right`. The version of the section stays 1. | A file of the last version has no such key, so each mirror reads `center`, as now. The words can be read and changed by hand. |
| A value that is not known, or no store | `center`. | As `LayoutSettings::read` gives the first layout. |
| `--screenshot` | It reads no settings, as now, so each mirror is in the middle. No option for the alignment. | A test checks the geometry. The pictures of the docs keep the look of now. |

## 2. High-level design

This section shows how the data moves between the main parts.

### 2.1 Blocks

```mermaid
flowchart TB
  subgraph shell["integrated runtime"]
    IS["IntegratedState<br/>layout, aligns"]
    IU["IntegratedUpdate"]
  end
  VP["View panel of the Integrated page"] --> LP["LayoutPicker"]
  VP --> AP["AlignPicker"]
  AP -- "AlignPicked{mirror, align}" --> IU
  IU --> IS
  IU -- "KeepAlign" --> SE["ShellEffects"]
  SE --> LS["LayoutSettings<br/>integrated.layout"]
  IS -- "aligns[mirror]" --> MA["MirrorAlign::of"]
  MA -- "scrcpy::Align" --> WV["ScrcpyWidgetView::draw"]
  WV --> MP["MirrorParts::area"]
  MP --> LB["Letterbox::fit"]
  LB -- "the picture's rectangle" --> SC["Screen::draw"]
  LB --> IN["touches, wheel, plugins' overlay,<br/>focus frame"]
```

### 2.2 The user picks Right for the second mirror

```mermaid
sequenceDiagram
  actor User
  participant AP as AlignPicker
  participant R as integrated runtime
  participant U as IntegratedUpdate
  participant E as ShellEffects
  participant S as LayoutSettings
  participant W as the second mirror
  User->>AP: click Right in the row "Mirror 2"
  AP->>R: AlignPicked{MIRROR_SECOND, PICTURE_ALIGN_RIGHT}
  R->>U: apply
  Note over U: aligns[MIRROR_SECOND] = PICTURE_ALIGN_RIGHT
  U-->>E: KeepAlign{MIRROR_SECOND, PICTURE_ALIGN_RIGHT}
  E->>S: writeAlign(store, MIRROR_SECOND, PICTURE_ALIGN_RIGHT)
  Note over AP: the panel stays open
  R->>W: next frame: draw(state, look, dispatch, ALIGN_RIGHT)
  W-->>User: the picture at the right edge of its area
```

### 2.3 The start of the app

```mermaid
sequenceDiagram
  participant M as Main
  participant S as LayoutSettings
  participant R as integrated runtime
  M->>S: read(store): the layout
  M->>S: readAligns(store): the alignment of each mirror
  Note over S: no key, or a value that is not known: center
  M->>R: start with IntegratedState{layout, aligns}
```

## 3. Low-level design

This section shows the classes and the modules.

### 3.1 Modules

No module is added or removed.

```mermaid
flowchart LR
  subgraph changed
    SC["scrcpy/core<br/>Letterbox, + Align"]
    SU["scrcpy/ui<br/>ScrcpyWidgetView, MirrorParts"]
    IA["integrated/app<br/>IntegratedState: + Mirror, PictureAlign, aligns<br/>IntegratedMsg: + AlignPicked<br/>IntegratedCmd: + KeepAlign"]
    IU["integrated/ui<br/>+ AlignPicker"]
    UK["ui-kit<br/>Icons: + ICON_ALIGN_HORIZONTAL_JUSTIFY_*"]
    AI["apps/integrated-common<br/>LayoutSettings, ShellEffects,<br/>+ MirrorAlign"]
  end
  SU --> SC & UK
  IU --> IA & UK
  AI --> IA & SC
  ID["apps/integrated-desktop<br/>apps/integrated-web"] --> AI & IU & SU
```

- `integrated/app` and `integrated/ui` do not use a scrcpy module.
- `scrcpy/core` and `scrcpy/ui` do not use an integrated module.
- `apps/integrated-common` already uses `iv_scrcpy_ui`, which brings `scrcpy/core`.

### 3.2 Classes

```mermaid
classDiagram
  class Letterbox {
    +fit(area, video, align)$ Rect
    +toVideo(point, area, video, align)$ optional~VideoPoint~
    +clampToVideo(point, area, video, align)$ VideoPoint
    +scale(point, from, to)$ VideoPoint
  }
  class Align {
    <<enum>>
    ALIGN_LEFT
    ALIGN_CENTER
    ALIGN_RIGHT
    ALIGN_MAX
  }
  class ScrcpyWidgetView {
    +draw(state, look, dispatch, align)
  }
  class IntegratedState {
    Page page
    Layout layout
    optional~Layout~ pending
    WidgetSet active
    array~PictureAlign~ aligns
  }
  class AlignPicker {
    +draw(state, look, dispatch)$
  }
  class LayoutSettings {
    +read(store)$ Layout
    +write(store, layout)$
    +readAligns(store)$ array~PictureAlign~
    +writeAlign(store, mirror, align)$
  }
  class MirrorAlign {
    +of(PictureAlign)$ Align
  }
  ScrcpyWidgetView ..> Letterbox
  Letterbox ..> Align
  AlignPicker ..> IntegratedState
  MirrorAlign ..> Align
```

### 3.3 Changes to existing parts

- `scrcpy::Letterbox`: `fit`, `toVideo` and `clampToVideo` take `Align i_align = ALIGN_CENTER` as the last argument. `Align` is in `Letterbox.h`.
- `scrcpy::MirrorParts::area` and `input` take the alignment. `MirrorView` gives `ALIGN_CENTER`.
- `scrcpy::ScrcpyWidgetView::draw` takes `Align i_align = ALIGN_CENTER` as the last argument.
- `integrated::IntegratedState` gets `Mirror`, `MIRROR_WIDGETS`, `PictureAlign`, `ALIGNS` (the name and the key of each) and `aligns`.
- `integrated::IntegratedMsg` gets `AlignPicked`. `integrated::IntegratedCmd` gets `KeepAlign`.
- `integrated::IntegratedUpdate::apply` takes `AlignPicked`.
- `integrated::AlignPicker` is new.
- `ui::Icons` gets `ICON_ALIGN_HORIZONTAL_JUSTIFY_START`, `ICON_ALIGN_HORIZONTAL_JUSTIFY_CENTER` and `ICON_ALIGN_HORIZONTAL_JUSTIFY_END`.
- `apps::LayoutSettings` gets `readAligns` and `writeAlign`. `apps::ShellEffects` runs `KeepAlign`. `apps::MirrorAlign` is new.
- The integrated desktop app and the integrated web page read the alignments at the start, give each mirror its alignment, and draw `AlignPicker` in the View panel.
- `docs/development.md` gets the checks by hand of this feature.

## 4. Pseudocode

This section gives the main interfaces as short sketches.

### 4.1 The picture's rectangle

```cpp
namespace iv::scrcpy {

// Where the picture goes across an area that is wider than it. Up and down,
// it is always in the middle.
enum Align : uint8_t {
  ALIGN_LEFT = 0,
  ALIGN_CENTER,
  ALIGN_RIGHT,
  ALIGN_MAX,
};

Rect Letterbox::fit(const Rect& i_area, const VideoSize& i_video,
                    const Align i_align) {
  if (isEmpty(i_area, i_video)) {
    return {i_area.x, i_area.y, 0.0F, 0.0F};
  }
  const float scale = std::min(i_area.width / video.width,
                               i_area.height / video.height);
  const float width = video.width * scale;
  const float height = video.height * scale;
  // How much of the free width goes at the left.
  const float share = i_align == ALIGN_LEFT    ? 0.0F
                      : i_align == ALIGN_RIGHT ? 1.0F
                                               : 0.5F;
  return {i_area.x + (i_area.width - width) * share,
          i_area.y + (i_area.height - height) / 2.0F, width, height};
}

// toVideo and clampToVideo call fit(i_area, i_video, i_align), as they call
// fit(i_area, i_video) now.

}  // namespace iv::scrcpy
```

### 4.2 The state, the messages and the update

```cpp
namespace iv::integrated {

// The mirrors of the Integrated page, and the widget of each.
enum Mirror : uint8_t {
  MIRROR_FIRST = 0,
  MIRROR_SECOND,
  MIRROR_MAX,
};
inline constexpr std::array<Widget, MIRROR_MAX> MIRROR_WIDGETS = {
    WIDGET_SCRCPY, WIDGET_SCRCPY_2};

// Where the picture of a mirror goes across its area.
enum PictureAlign : uint8_t {
  PICTURE_ALIGN_LEFT = 0,
  PICTURE_ALIGN_CENTER,
  PICTURE_ALIGN_RIGHT,
  PICTURE_ALIGN_MAX,
};

struct AlignChoice {
  std::string_view name;  // as the View panel shows it
  std::string_view key;   // as the settings keep it
};
inline constexpr std::array<AlignChoice, PICTURE_ALIGN_MAX> ALIGNS = {{
    {"Left", "left"}, {"Center", "center"}, {"Right", "right"}}};

struct IntegratedState {
  Page page = PAGE_INTEGRATED;
  Layout layout = LAYOUT_MIRROR_TERMINAL_LOGCAT;
  std::optional<Layout> pending = std::nullopt;
  WidgetSet active = {};
  std::array<PictureAlign, MIRROR_MAX> aligns = {PICTURE_ALIGN_CENTER,
                                                 PICTURE_ALIGN_CENTER};
};

// From the View panel of the Integrated page.
struct AlignPicked {
  Mirror mirror = MIRROR_FIRST;
  PictureAlign align = PICTURE_ALIGN_CENTER;
};

// Keep the alignment of the mirror between runs.
struct KeepAlign {
  Mirror mirror = MIRROR_FIRST;
  PictureAlign align = PICTURE_ALIGN_CENTER;
};

}  // namespace iv::integrated
```

```cpp
[&](const AlignPicked& i_picked) {
  if (i_picked.mirror >= MIRROR_MAX || i_picked.align >= PICTURE_ALIGN_MAX ||
      state.aligns.at(i_picked.mirror) == i_picked.align) {
    return;
  }
  state.aligns.at(i_picked.mirror) = i_picked.align;
  out.emplace_back(KeepAlign{i_picked.mirror, i_picked.align});
},
```

### 4.3 The section of the View panel

```cpp
namespace iv::integrated {

constexpr std::array<const char*, MIRROR_MAX> MIRROR_NAMES = {
    "Mirror 1", "Mirror 2"};
constexpr std::array<const char*, PICTURE_ALIGN_MAX> ALIGN_ICONS = {
    ui::ICON_ALIGN_HORIZONTAL_JUSTIFY_START,
    ui::ICON_ALIGN_HORIZONTAL_JUSTIFY_CENTER,
    ui::ICON_ALIGN_HORIZONTAL_JUSTIFY_END};

void AlignPicker::draw(const IntegratedState& i_state, const ui::Look& i_look,
                       const mvu::Dispatch<IntegratedMsg>& i_dispatch) {
  divider(i_look);  // a line of COLOR_TOKEN_LINE across the panel, SPACING_12 above and under
  ui::Text::draw({.text = "Picture alignment", .kind = ui::TEXT_KIND_HEADER},
                 i_look);
  // "<icon>  Left", "<icon>  Center", "<icon>  Right"
  const std::array<std::string, PICTURE_ALIGN_MAX> labels = labelsOf(ALIGNS);
  const std::array<std::string_view, PICTURE_ALIGN_MAX> views = viewsOf(labels);
  const float nameWidth = widestName(MIRROR_NAMES, i_look) + ui::SPACING_12;
  const WidgetSet shown = IntegratedUpdate::widgetsOf(i_state.layout);
  for (uint8_t mirror = 0U; mirror < MIRROR_MAX; ++mirror) {
    if (!shown.test(MIRROR_WIDGETS.at(mirror))) {
      continue;
    }
    ImGui::PushID(mirror);
    nameCell(MIRROR_NAMES.at(mirror), nameWidth, i_look);  // centered on the control's height
    ImGui::SameLine(nameWidth);
    if (const auto picked = ui::SegmentedControl::draw(
            {.id = "align", .labels = views,
             .chosen = i_state.aligns.at(mirror)},
            i_look)) {
      i_dispatch.send(AlignPicked{static_cast<Mirror>(mirror),
                                  static_cast<PictureAlign>(*picked)});
    }
    ImGui::PopID();
  }
}

}  // namespace iv::integrated
```

### 4.4 The app

```cpp
// At the start: the settings, or center for each mirror.
shellStart.layout = LayoutSettings::read(store);
shellStart.aligns = LayoutSettings::readAligns(store);

// Each mirror, with its alignment.
widgets.at(WIDGET_SCRCPY) = [&] {
  first.view().draw(first.runtime().state(), look,
                    first.runtime().dispatcher(),
                    MirrorAlign::of(integrated.state().aligns.at(MIRROR_FIRST)));
};
widgets.at(WIDGET_SCRCPY_2) = [&] {
  second.view().draw(second.runtime().state(), look,
                     second.runtime().dispatcher(),
                     MirrorAlign::of(integrated.state().aligns.at(MIRROR_SECOND)));
};

// The View panel of the Integrated page.
{.draw = [&](const ui::Look& i_look) {
   const bool picked = LayoutPicker::draw(integrated.state().layout, i_look,
                                          integrated.dispatcher());
   AlignPicker::draw(integrated.state(), i_look, integrated.dispatcher());
   return picked;  // only a layout closes the panel
 }}

// ShellEffects
[&](const KeepAlign& i_keep) {
  if (m_settings != nullptr) {
    LayoutSettings::writeAlign(*m_settings, i_keep.mirror, i_keep.align);
  }
},
```

```cpp
// LayoutSettings: the keys of the alignments.
constexpr std::array<std::string_view, integrated::MIRROR_MAX> ALIGN_KEYS = {
    "first-mirror-align", "second-mirror-align"};
```

## 5. Tests

This section lists what the automatic tests check.

- `Letterbox`:
  - A picture narrower than its area is at the left edge with `ALIGN_LEFT`, in the middle with `ALIGN_CENTER`, and at the right edge with `ALIGN_RIGHT`. Up and down, it is in the middle with each alignment.
  - A picture that fills the width is at the same place with each alignment.
  - `toVideo` with `ALIGN_RIGHT` gives the first pixel for the left edge of the picture, and nothing for a point on the bar at the left. `clampToVideo` gives the pixel of the nearest edge for a point on the bar.
  - With no alignment given, all three functions give what they give now.
- `IntegratedUpdate`:
  - `AlignPicked` changes the alignment of that mirror only, and gives `KeepAlign`.
  - `AlignPicked` with the alignment that the mirror has, or a mirror or an alignment that is not valid, changes nothing and gives nothing.
  - A change of layout keeps the alignments.
- `LayoutSettings`: each key gives its alignment. No store, no key, or a value that is not known gives `center`. A write then a read gives the same alignment, and does not change the layout or the other mirror.
- `ShellEffects`: `KeepAlign` writes the alignment of its mirror.
- `MirrorAlign`: each `PictureAlign` gives the `Align` of the same name.
- `IntegratedView` and the View panel, in the test of the Integrated page:
  - With **Mirror, terminal, logcat**, the section has one row. With each of the three layouts with two mirrors, it has two.
  - A click on **Right** in the row of the second mirror sends `AlignPicked{MIRROR_SECOND, PICTURE_ALIGN_RIGHT}`. A click on the alignment that the mirror has sends nothing.
- `ScrcpyWidgetView`, in the test of the scrcpy widget: with `ALIGN_RIGHT`, the screen gets a rectangle at the right edge of the area, and a press on the bar at the left sends no touch.
