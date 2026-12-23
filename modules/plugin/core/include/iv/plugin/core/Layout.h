#pragma once

#include <vector>

#include "iv/plugin/core/Component.h"
#include "iv/plugin/core/Geometry.h"

namespace iv::plugin {

// A component and where it is.
struct Placed {
  const Component* component = nullptr;
  Rect rect;
};

struct Arranged {
  // Each grid, and then what it holds, in the order of the tree.
  std::vector<Placed> items;
  float height = 0.0F;
};

// The sizes of a card, in UI units.
constexpr float GRID_PADDING = 6.0F;
constexpr float GRID_GAP = 6.0F;
// From the top of a titled grid to its first row.
constexpr float GRID_TITLE_HEIGHT = 22.0F;
constexpr float ICON_BUTTON_HEIGHT = 56.0F;
constexpr float SLIDER_HEIGHT = 44.0F;
// The narrowest an icon button may be at the width of a new card.
constexpr float ICON_BUTTON_MIN_WIDTH = 48.0F;
// The width of the content of a card in a panel of the first size.
constexpr float FIRST_CARD_WIDTH = 268.0F;

// Puts a tree in a width. Cells of a grid have equal width. The height of a row
// is that of its highest cell, and a component is in the middle of its cell. A
// knob or a Custom area that is wider than its cell starts at the left of the
// cell. An icon button is as wide as its cell. No Dear ImGui, and no Lua.
class Layout {
 public:
  static float heightOf(const Component& i_component, float i_width);

  // i_origin is the top left of the tree.
  static Arranged arrange(const Component& i_root, const Point& i_origin,
                          float i_width);

  // The width of the narrowest icon button of the tree in that width. A big
  // number if it has none.
  static float narrowestButton(const Component& i_root, float i_width);

  // Whether i_inner is i_outer or somewhere in it.
  static bool contains(const Component& i_outer, const Component& i_inner);
};

}  // namespace iv::plugin
