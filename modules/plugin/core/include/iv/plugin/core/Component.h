#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/plugin/core/Action.h"

namespace iv::plugin {

// A button with an icon over a short text. A key or a shell form is in press:
// on release the key goes up. A function runs on press, and release runs on
// release.
struct IconButton {
  std::string icon;  // the glyph of the Lucide font, as UTF-8
  std::string text;
  Action press;
  Action release;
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

enum ComponentKind : uint8_t {
  COMPONENT_KIND_ICON_BUTTON = 0,
  COMPONENT_KIND_ROTARY_CONTROL,
  COMPONENT_KIND_GRID_LAYOUT,
  COMPONENT_KIND_CUSTOM,
  COMPONENT_KIND_MAX,
};

// One node of a card's tree. It is in one place of the tree only: once it is
// placed in a grid or in the card, it cannot be placed again.
struct Component {
  std::variant<IconButton, RotaryControl, GridLayout, Custom> node;
  bool placed = false;

  ComponentKind kind() const {
    return static_cast<ComponentKind>(node.index());
  }
};

}  // namespace iv::plugin
