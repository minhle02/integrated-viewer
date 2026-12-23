#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <memory>

#include "iv/plugin/core/Layout.h"

namespace iv::plugin {
namespace {

using Catch::Approx;

std::shared_ptr<Component> button() {
  auto component = std::make_shared<Component>();
  component->node = IconButton{};
  return component;
}

std::shared_ptr<Component> knob(const float i_size = 160.0F) {
  auto component = std::make_shared<Component>();
  RotaryControl rotary;
  rotary.size = i_size;
  component->node = rotary;
  return component;
}

std::shared_ptr<Component> custom(const float i_width, const float i_height) {
  auto component = std::make_shared<Component>();
  Custom area;
  area.width = i_width;
  area.height = i_height;
  component->node = area;
  return component;
}

std::shared_ptr<Component> grid(const uint32_t i_rows, const uint32_t i_cols,
                                const std::string& i_title = {}) {
  auto component = std::make_shared<Component>();
  GridLayout layout;
  layout.rows = i_rows;
  layout.cols = i_cols;
  layout.title = i_title;
  layout.cells.resize(static_cast<size_t>(i_rows) * i_cols);
  component->node = layout;
  return component;
}

void put(Component& o_grid, const uint32_t i_row, const uint32_t i_col,
         std::shared_ptr<Component> i_cell) {
  auto& layout = std::get<GridLayout>(o_grid.node);
  layout.cells.at(static_cast<size_t>(i_row) * layout.cols + i_col) =
      std::move(i_cell);
}

}  // namespace

TEST_CASE("Layout: cells of a grid have equal width") {
  const auto root = grid(1U, 3U);
  for (uint32_t col = 0U; col < 3U; ++col) {
    put(*root, 0U, col, button());
  }
  const Arranged arranged = Layout::arrange(*root, {10.0F, 20.0F}, 216.0F);
  REQUIRE(arranged.items.size() == 4U);
  // (216 - 2 gaps of 6) / 3 = 68
  for (size_t index = 1U; index < 4U; ++index) {
    CHECK(arranged.items.at(index).rect.width == Approx(68.0F));
    CHECK(arranged.items.at(index).rect.height == Approx(ICON_BUTTON_HEIGHT));
    CHECK(arranged.items.at(index).rect.x ==
          Approx(10.0F + 74.0F * static_cast<float>(index - 1U)));
    CHECK(arranged.items.at(index).rect.y == Approx(20.0F));
  }
  CHECK(arranged.height == Approx(ICON_BUTTON_HEIGHT));
}

TEST_CASE("Layout: a grid in a grid") {
  const auto inner = grid(1U, 2U);
  put(*inner, 0U, 0U, button());
  put(*inner, 0U, 1U, button());
  const auto root = grid(2U, 1U);
  put(*root, 0U, 0U, knob(100.0F));
  put(*root, 1U, 0U, inner);
  const Arranged arranged = Layout::arrange(*root, {0.0F, 0.0F}, 200.0F);
  // root, knob, inner, 2 buttons
  REQUIRE(arranged.items.size() == 5U);
  CHECK(arranged.items.at(1).rect.x == Approx(50.0F));  // centered in 200
  CHECK(arranged.items.at(1).rect.width == Approx(100.0F));
  CHECK(arranged.items.at(1).rect.y == Approx(0.0F));
  CHECK(arranged.items.at(2).rect.y == Approx(106.0F));  // 100 + gap
  CHECK(arranged.items.at(2).rect.width == Approx(200.0F));
  CHECK(arranged.items.at(3).rect.width == Approx(97.0F));
  CHECK(arranged.items.at(4).rect.x == Approx(103.0F));
  CHECK(arranged.height == Approx(100.0F + GRID_GAP + ICON_BUTTON_HEIGHT));
}

TEST_CASE(
    "Layout: a row is as high as its highest cell, and cells are centered") {
  const auto root = grid(2U, 2U);
  put(*root, 0U, 0U, button());
  put(*root, 0U, 1U, custom(20.0F, 100.0F));
  put(*root, 1U, 0U, custom(10.0F, 10.0F));
  const Arranged arranged = Layout::arrange(*root, {0.0F, 0.0F}, 206.0F);
  REQUIRE(arranged.items.size() == 4U);
  CHECK(arranged.items.at(1).rect.y == Approx(22.0F));  // 56 in 100
  CHECK(arranged.items.at(2).rect.y == Approx(0.0F));
  CHECK(arranged.items.at(2).rect.x == Approx(146.0F));
  // The second row starts after the first (100) and the gap.
  CHECK(arranged.items.at(3).rect.y == Approx(106.0F));
  CHECK(arranged.height == Approx(116.0F));
}

TEST_CASE("Layout: a part wider than its cell starts at the left of the cell") {
  const auto root = grid(1U, 2U);
  put(*root, 0U, 0U, custom(268.0F, 74.0F));
  put(*root, 0U, 1U, knob(160.0F));
  // Cells of 100, from 10 and from 116.
  const Arranged arranged = Layout::arrange(*root, {10.0F, 0.0F}, 206.0F);
  REQUIRE(arranged.items.size() == 3U);
  CHECK(arranged.items.at(1).rect.x == Approx(10.0F));
  CHECK(arranged.items.at(1).rect.width == Approx(268.0F));
  CHECK(arranged.items.at(2).rect.x == Approx(116.0F));
  CHECK(arranged.items.at(2).rect.width == Approx(160.0F));
}

TEST_CASE("Layout: an empty cell is empty space") {
  const auto root = grid(2U, 2U);
  put(*root, 1U, 1U, button());
  const Arranged arranged = Layout::arrange(*root, {0.0F, 0.0F}, 206.0F);
  REQUIRE(arranged.items.size() == 2U);
  // Row 0 is empty: no height, and a gap.
  CHECK(arranged.items.at(1).rect.y == Approx(GRID_GAP));
  CHECK(arranged.items.at(1).rect.x == Approx(106.0F));
}

TEST_CASE("Layout: a title adds padding, and a line for the title") {
  const auto root = grid(1U, 2U, "SWHL");
  put(*root, 0U, 0U, button());
  put(*root, 0U, 1U, button());
  const Arranged arranged = Layout::arrange(*root, {0.0F, 0.0F}, 200.0F);
  const float inner = 200.0F - 2.0F * GRID_PADDING;
  CHECK(arranged.items.at(1).rect.x == Approx(GRID_PADDING));
  CHECK(arranged.items.at(1).rect.y ==
        Approx(GRID_PADDING + GRID_TITLE_HEIGHT));
  CHECK(arranged.items.at(1).rect.width == Approx((inner - GRID_GAP) / 2.0F));
  CHECK(arranged.height ==
        Approx(2.0F * GRID_PADDING + GRID_TITLE_HEIGHT + ICON_BUTTON_HEIGHT));
  CHECK(arranged.items.at(0).rect.height == Approx(arranged.height));
}

TEST_CASE("Layout: the narrowest button of a tree") {
  const auto root = grid(1U, 4U, "T");
  for (uint32_t col = 0U; col < 4U; ++col) {
    put(*root, 0U, col, button());
  }
  CHECK(Layout::narrowestButton(*root, FIRST_CARD_WIDTH) >=
        ICON_BUTTON_MIN_WIDTH);
  CHECK(Layout::narrowestButton(*root, 150.0F) < ICON_BUTTON_MIN_WIDTH);
  CHECK(Layout::narrowestButton(*knob(), 100.0F) > 1000.0F);
}

TEST_CASE("Layout: a component is inside a tree if it is in a grid of it") {
  const auto inner = grid(1U, 1U);
  const auto leaf = button();
  put(*inner, 0U, 0U, leaf);
  const auto root = grid(1U, 1U);
  put(*root, 0U, 0U, inner);
  CHECK(Layout::contains(*root, *leaf));
  CHECK(Layout::contains(*root, *root));
  CHECK_FALSE(Layout::contains(*inner, *root));
  CHECK_FALSE(Layout::contains(*leaf, *inner));
}

}  // namespace iv::plugin
