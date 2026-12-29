#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/options/OptionSpec.h"
#include "iv/plugin/core/Action.h"
#include "iv/plugin/core/CustomCanvas.h"

namespace iv::plugin {

// A button with an icon over a short text.
struct IconButton {
  std::string icon;  // the glyph of the Lucide font, as UTF-8
  std::string text;
  Action action;
};

// What a click on the ring does when it turns the knob one step.
struct RotaryActions {
  Action center;
  Action clockwise;
  Action counterClockwise;
  // The nudge of a direction, else the one for all directions.
  Action nudgeAll;
  std::array<Action, DIRECTION_MAX> nudge;
};

struct RotaryControl {
  uint32_t nudges = 8U;  // 4 or 8
  float size = 160.0F;
  RotaryActions actions;
};

// A bar with a thumb to drag, and a button at each end that moves it one step.
// The values are min, min + step, min + 2 * step and so on, and max at the end.
// See SliderGeometry for how a value is made to fit.
struct Slider {
  double min = 0.0;
  double max = 1.0;
  double step = 0.1;
  // min, max and step are whole numbers: the value is shown and given to Lua as
  // an integer.
  bool whole = false;
  // The digits after the point of a value that is not whole.
  uint32_t decimals = 1U;
  // The value is in the tree, as the script and the user both change it. Used
  // on the UI thread only.
  mutable double value = 0.0;
  // Called with the new value when the user changes it.
  std::optional<FunctionRef> onChanged;
};

struct Component;

struct GridLayout {
  uint32_t rows = 1U;
  uint32_t cols = 1U;
  std::string title;
  // rows * cols cells, row by row. An empty one is a null pointer.
  std::vector<std::shared_ptr<Component>> cells;
};

// An area that the plugin draws each frame.
struct Custom {
  float width = 0.0F;
  float height = 0.0F;
  FunctionRef draw;
  std::optional<FunctionRef> releaseAll;
};

// ---- The flow kinds, for pages. Each value is in the node, as the script and
// the user both change it, on the UI thread only.

struct Text {
  std::string text;
  TextSize size = TEXT_SIZE_NORMAL;
  bool mono = false;
  // A color of the theme or a user color, by the names of a Custom area.
  PaintColor color = PAINT_COLOR_TEXT;
};

enum ButtonLook : uint8_t {
  BUTTON_LOOK_NORMAL = 0,
  BUTTON_LOOK_MAIN,  // the main action of its place
  BUTTON_LOOK_MAX,
};

struct Button {
  std::string text;
  std::string icon;  // the glyph, as UTF-8; may be empty
  ButtonLook look = BUTTON_LOOK_NORMAL;
  std::optional<FunctionRef> onPressed;
  std::optional<FunctionRef> onReleased;
};

// A button that stays pressed.
struct ToggleButton {
  std::string text;
  std::string icon;
  mutable bool value = false;
  std::optional<FunctionRef> onChanged;
};

struct Checkbox {
  std::string text;
  mutable bool value = false;
  std::optional<FunctionRef> onChanged;
};

struct Switch {
  std::string text;
  mutable bool value = false;
  std::optional<FunctionRef> onChanged;
};

struct TextField {
  mutable std::string value;
  std::string placeholder;
  bool mono = false;
  // When the user presses Enter or leaves the field.
  std::optional<FunctionRef> onChanged;
  // At each edit.
  std::optional<FunctionRef> onEdit;
};

// One of the choices, in a list under a button.
struct Dropdown {
  std::vector<options::OptionChoice> choices;
  mutable std::string value;  // of a choice
  std::optional<FunctionRef> onChanged;
};

// One of a few choices, side by side.
struct SegmentedControl {
  std::vector<options::OptionChoice> choices;
  mutable std::string value;  // of a choice
  std::optional<FunctionRef> onChanged;
};

// A line of a list. Its children show at its right.
struct ListRow {
  // Before the text, in the log's font: spaces in it line up the rows.
  std::string prefix;
  std::string text;
  std::string detail;
  std::string icon;
  bool mono = false;
  bool selected = false;
  std::optional<FunctionRef> onPressed;
  std::optional<FunctionRef> onDoublePressed;
};

// How much is done, from 0 to 1. None: busy, for a time that is not known.
struct Progress {
  mutable std::optional<double> value;
};

struct Divider {};

// Room: size in UI units, or the free room of a Row when it grows.
struct Spacer {
  float size = 8.0F;
};

struct Column {
  float gap = 8.0F;
};

enum RowAlign : uint8_t {
  ROW_ALIGN_START = 0,
  ROW_ALIGN_CENTER,
  ROW_ALIGN_END,
  ROW_ALIGN_MAX,
};

struct Row {
  float gap = 8.0F;
  RowAlign align = ROW_ALIGN_CENTER;
};

// A title over its children.
struct Section {
  std::string title;
  std::string icon;
};

// A tab for each child, with its title. The value is the index of the tab
// shown, from 0.
struct Tabs {
  std::vector<std::string> titles;
  mutable uint32_t value = 0U;
  std::optional<FunctionRef> onChanged;
};

enum ComponentKind : uint8_t {
  COMPONENT_KIND_ICON_BUTTON = 0,
  COMPONENT_KIND_ROTARY_CONTROL,
  COMPONENT_KIND_GRID_LAYOUT,
  COMPONENT_KIND_CUSTOM,
  COMPONENT_KIND_SLIDER,
  COMPONENT_KIND_TEXT,
  COMPONENT_KIND_BUTTON,
  COMPONENT_KIND_TOGGLE_BUTTON,
  COMPONENT_KIND_CHECKBOX,
  COMPONENT_KIND_SWITCH,
  COMPONENT_KIND_TEXT_FIELD,
  COMPONENT_KIND_DROPDOWN,
  COMPONENT_KIND_SEGMENTED_CONTROL,
  COMPONENT_KIND_LIST_ROW,
  COMPONENT_KIND_PROGRESS,
  COMPONENT_KIND_DIVIDER,
  COMPONENT_KIND_SPACER,
  COMPONENT_KIND_COLUMN,
  COMPONENT_KIND_ROW,
  COMPONENT_KIND_SECTION,
  COMPONENT_KIND_TABS,
  COMPONENT_KIND_MAX,
};

// What every component of a page has.
struct Common {
  bool enabled = true;
  bool visible = true;  // false: it takes no room
  std::string tooltip;
  // In UI units. None: its own width.
  std::optional<float> width;
  // In a Row: it takes the free width.
  bool grow = false;
};

// One node of a tree. It is in one place of the tree only: once it is placed
// in a container, in a page or in the card, it cannot be placed again.
struct Component {
  std::variant<IconButton, RotaryControl, GridLayout, Custom, Slider, Text,
               Button, ToggleButton, Checkbox, Switch, TextField, Dropdown,
               SegmentedControl, ListRow, Progress, Divider, Spacer, Column,
               Row, Section, Tabs>
      node;
  Common common;
  bool placed = false;
  // The children of a Column, a Row, a Section, Tabs and a ListRow, in order.
  std::vector<std::shared_ptr<Component>> children;
  // The component that holds it. Empty in a page, a card or no place.
  std::weak_ptr<Component> parent;

  ComponentKind kind() const {
    return static_cast<ComponentKind>(node.index());
  }
};

// What the user did to a component of a page in one frame. The host runs it
// after the paint.
enum ComponentEventKind : uint8_t {
  COMPONENT_EVENT_KIND_PRESSED = 0,
  COMPONENT_EVENT_KIND_RELEASED,
  COMPONENT_EVENT_KIND_CHANGED,  // the value is the new one
  COMPONENT_EVENT_KIND_EDITED,   // a TextField: the text so far
  // A ListRow: the second press goes down. Its PRESSED comes at the release.
  COMPONENT_EVENT_KIND_DOUBLE_PRESSED,
  COMPONENT_EVENT_KIND_MAX,
};

// The value of an event: none, a boolean, a whole number (the tab, from 1),
// a number, or text.
using ComponentValue =
    std::variant<std::monostate, bool, int64_t, double, std::string>;

struct ComponentEvent {
  std::shared_ptr<Component> component;
  ComponentEventKind kind = COMPONENT_EVENT_KIND_PRESSED;
  ComponentValue value;
};

// Which kinds go where, for now: a page takes the flow kinds, a card the
// kinds of the panel. A Slider goes in both.
class ComponentKinds {
 public:
  static bool isFlow(ComponentKind i_kind);
  static bool isCard(ComponentKind i_kind);
  // Takes children: a Column, a Row, a Section, Tabs and a ListRow.
  static bool isContainer(ComponentKind i_kind);
  // As Lua names it: "IconButton".
  static const char* nameOf(ComponentKind i_kind);
  // The function that runs for an event of a component of a page, if it has
  // one: onPressed and onReleased of a Button, onPressed of a ListRow,
  // onChanged of a value, onEdit of a TextField.
  static std::optional<FunctionRef> handlerOf(const Component& i_component,
                                              ComponentEventKind i_event);
};

}  // namespace iv::plugin
