#pragma once

#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

// The width of a rail, with its items in the middle.
constexpr float RAIL_WIDTH = 68.0F;
// The height of an item.
constexpr float RAIL_ITEM_HEIGHT = 48.0F;

struct RailItemSpec {
  // Names the item among its neighbours.
  const char* id = "rail-item";
  std::string_view icon = {};
  // A short name under the icon.
  std::string_view label = {};
  // The item of what is shown: marked.
  bool on = false;
  std::string_view tooltip = {};
};

// A square button of a rail: an icon with a short name under it. The item that
// is on has a raised fill and a bar of the accent color at its left.
class RailItem {
 public:
  // Whether it was clicked.
  static bool draw(const RailItemSpec& i_spec, const Look& i_look);
};

}  // namespace iv::ui
