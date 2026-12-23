#include "iv/plugin/core/Layout.h"

#include <algorithm>
#include <limits>
#include <variant>

namespace iv::plugin {
namespace {

float inset(const GridLayout& i_grid) {
  return i_grid.title.empty() ? 0.0F : GRID_PADDING;
}

float topOf(const GridLayout& i_grid) {
  return i_grid.title.empty() ? 0.0F : GRID_PADDING + GRID_TITLE_HEIGHT;
}

float cellWidth(const GridLayout& i_grid, const float i_width) {
  const float cols = static_cast<float>(std::max(i_grid.cols, 1U));
  const float inner = i_width - 2.0F * inset(i_grid);
  return std::max(0.0F, (inner - GRID_GAP * (cols - 1.0F)) / cols);
}

const Component* cellAt(const GridLayout& i_grid, const uint32_t i_row,
                        const uint32_t i_col) {
  const size_t index = static_cast<size_t>(i_row) * i_grid.cols + i_col;
  return index < i_grid.cells.size() ? i_grid.cells.at(index).get() : nullptr;
}

std::vector<float> rowHeights(const GridLayout& i_grid, const float i_width) {
  std::vector<float> heights(i_grid.rows, 0.0F);
  const float width = cellWidth(i_grid, i_width);
  for (uint32_t row = 0U; row < i_grid.rows; ++row) {
    for (uint32_t col = 0U; col < i_grid.cols; ++col) {
      if (const Component* const cell = cellAt(i_grid, row, col)) {
        heights.at(row) =
            std::max(heights.at(row), Layout::heightOf(*cell, width));
      }
    }
  }
  return heights;
}

// The left of a part of a fixed width in a cell: in the middle, or at the
// left of the cell if the part is wider. A plugin draws from the left of its
// area, so what does not fit is cut at the right, not the left.
float leftIn(const Rect& i_cell, const float i_width) {
  return i_cell.x + std::max(0.0F, (i_cell.width - i_width) / 2.0F);
}

// Puts a component in a cell, in the middle of it, and what is in it.
void place(const Component& i_component, const Rect& i_cell,
           std::vector<Placed>& o_items) {
  const float height = Layout::heightOf(i_component, i_cell.width);
  Rect rect{i_cell.x, i_cell.y + (i_cell.height - height) / 2.0F, i_cell.width,
            height};
  if (const auto* const rotary =
          std::get_if<RotaryControl>(&i_component.node)) {
    rect.x = leftIn(i_cell, rotary->size);
    rect.width = rotary->size;
  } else if (const auto* const custom =
                 std::get_if<Custom>(&i_component.node)) {
    rect.x = leftIn(i_cell, custom->width);
    rect.width = custom->width;
  }
  o_items.push_back({&i_component, rect});
  const auto* const grid = std::get_if<GridLayout>(&i_component.node);
  if (grid == nullptr) {
    return;
  }
  const std::vector<float> heights = rowHeights(*grid, rect.width);
  const float width = cellWidth(*grid, rect.width);
  float top = rect.y + topOf(*grid);
  for (uint32_t row = 0U; row < grid->rows; ++row) {
    for (uint32_t col = 0U; col < grid->cols; ++col) {
      if (const Component* const cell = cellAt(*grid, row, col)) {
        place(*cell,
              {rect.x + inset(*grid) +
                   static_cast<float>(col) * (width + GRID_GAP),
               top, width, heights.at(row)},
              o_items);
      }
    }
    top += heights.at(row) + GRID_GAP;
  }
}

}  // namespace

float Layout::heightOf(const Component& i_component, const float i_width) {
  if (std::holds_alternative<IconButton>(i_component.node)) {
    return ICON_BUTTON_HEIGHT;
  }
  if (const auto* const rotary =
          std::get_if<RotaryControl>(&i_component.node)) {
    return rotary->size;
  }
  if (const auto* const custom = std::get_if<Custom>(&i_component.node)) {
    return custom->height;
  }
  if (std::holds_alternative<Slider>(i_component.node)) {
    return SLIDER_HEIGHT;
  }
  const auto& grid = std::get<GridLayout>(i_component.node);
  float total = topOf(grid) + inset(grid);
  for (const float height : rowHeights(grid, i_width)) {
    total += height;
  }
  if (grid.rows > 1U) {
    total += GRID_GAP * static_cast<float>(grid.rows - 1U);
  }
  return total;
}

Arranged Layout::arrange(const Component& i_root, const Point& i_origin,
                         const float i_width) {
  Arranged arranged;
  arranged.height = heightOf(i_root, i_width);
  place(i_root, {i_origin.x, i_origin.y, i_width, arranged.height},
        arranged.items);
  return arranged;
}

float Layout::narrowestButton(const Component& i_root, const float i_width) {
  float narrowest = std::numeric_limits<float>::max();
  for (const Placed& item : arrange(i_root, {}, i_width).items) {
    if (std::holds_alternative<IconButton>(item.component->node)) {
      narrowest = std::min(narrowest, item.rect.width);
    }
  }
  return narrowest;
}

bool Layout::contains(const Component& i_outer, const Component& i_inner) {
  if (&i_outer == &i_inner) {
    return true;
  }
  const auto* const grid = std::get_if<GridLayout>(&i_outer.node);
  if (grid == nullptr) {
    return false;
  }
  return std::ranges::any_of(
      grid->cells, [&i_inner](const std::shared_ptr<Component>& i_cell) {
        return i_cell && contains(*i_cell, i_inner);
      });
}

}  // namespace iv::plugin
