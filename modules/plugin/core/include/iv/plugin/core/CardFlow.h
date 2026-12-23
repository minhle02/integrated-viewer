#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "iv/plugin/core/Geometry.h"

namespace iv::plugin {

// What a column must have.
struct ColumnRule {
  float least = 0.0F;  // the narrowest a column may be
  float gap = 0.0F;    // between two columns, and between two cards
};

// The columns of a width.
struct Columns {
  uint32_t count = 1U;
  float width = 0.0F;  // of each one
  float gap = 0.0F;
};

struct Flowed {
  // The top left of each card, from the top left of the first column.
  std::vector<Point> at;
  // The height of the longest column.
  float height = 0.0F;
};

// The columns of the panel's Grid mode. No Dear ImGui, and no Lua.
class CardFlow {
 public:
  // As many columns as fit in i_width, with the gap between them, each at
  // least as wide as the rule says. At least one. They share the width.
  static Columns columnsFor(float i_width, const ColumnRule& i_rule);

  // Puts each card, in order, at the top of the shortest column. When two
  // columns are equally short, the left one. i_heights: of each card.
  static Flowed flow(std::span<const float> i_heights,
                     const Columns& i_columns);
};

}  // namespace iv::plugin
