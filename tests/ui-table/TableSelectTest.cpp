#include <catch2/catch_test_macros.hpp>
#include <optional>
#include <stdexcept>

#include "iv/ui/TableSelect.h"

namespace iv::ui {
namespace {

constexpr TableExtent TEN{10U, 4.0};

// The value, failing the test if there is none.
template <class T>
T got(const std::optional<T>& i_value) {
  if (!i_value) {
    throw std::logic_error("no value");
  }
  return *i_value;
}

TEST_CASE("A click selects one row") {
  const TableSelection one = TableSelect::click(std::nullopt, 5U, false);
  REQUIRE(TableSelect::rows(one).first == 5U);
  REQUIRE(TableSelect::rows(one).count == 1U);

  const TableSelection other = TableSelect::click(one, 8U, false);
  REQUIRE(!TableSelect::contains(other, 5U));
  REQUIRE(TableSelect::contains(other, 8U));
}

TEST_CASE("Shift-click selects from where it started, either way") {
  TableSelection selection = TableSelect::click(std::nullopt, 5U, false);
  selection = TableSelect::click(selection, 8U, true);
  REQUIRE(TableSelect::rows(selection).first == 5U);
  REQUIRE(TableSelect::rows(selection).count == 4U);

  selection = TableSelect::click(selection, 2U, true);
  REQUIRE(TableSelect::rows(selection).first == 2U);
  REQUIRE(TableSelect::rows(selection).count == 4U);
  REQUIRE(selection.cursor == 2U);
  REQUIRE(!TableSelect::contains(selection, 6U));
  REQUIRE(!TableSelect::contains(selection, 1U));
}

TEST_CASE("Shift-click with nothing selected selects that row") {
  const TableSelection selection = TableSelect::click(std::nullopt, 3U, true);
  REQUIRE(TableSelect::rows(selection).count == 1U);
}

TEST_CASE("The arrow keys move the selection, or extend it with Shift") {
  const TableSelection start{4U, 4U};
  const TableSelection down =
      got(TableSelect::step(start, SELECT_STEP_DOWN, false, TEN));
  REQUIRE(down.anchor == 5U);
  REQUIRE(down.cursor == 5U);

  const TableSelection longer =
      got(TableSelect::step(down, SELECT_STEP_UP, true, TEN));
  REQUIRE(longer.anchor == 5U);
  REQUIRE(longer.cursor == 4U);
  REQUIRE(TableSelect::rows(longer).count == 2U);
}

TEST_CASE("The selection stays within the rows") {
  const TableSelection top = got(
      TableSelect::step(TableSelection{0U, 0U}, SELECT_STEP_UP, false, TEN));
  REQUIRE(top.cursor == 0U);
  const TableSelection bottom = got(
      TableSelect::step(TableSelection{9U, 9U}, SELECT_STEP_DOWN, false, TEN));
  REQUIRE(bottom.cursor == 9U);

  const TableSelection clamped =
      got(TableSelect::clamp(TableSelection{3U, 50U}, TEN));
  REQUIRE(clamped.anchor == 3U);
  REQUIRE(clamped.cursor == 9U);
}

TEST_CASE("With nothing selected or no rows there is no selection") {
  REQUIRE(!TableSelect::step(std::nullopt, SELECT_STEP_DOWN, false, TEN));
  REQUIRE(!TableSelect::clamp(TableSelection{1U, 2U}, {0U, 4.0}));
}

}  // namespace
}  // namespace iv::ui
