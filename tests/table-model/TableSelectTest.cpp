#include <catch2/catch_test_macros.hpp>
#include <optional>
#include <stdexcept>
#include <vector>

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
  REQUIRE(TableSelect::run(one).first == 5U);
  REQUIRE(TableSelect::run(one).count == 1U);

  const TableSelection other = TableSelect::click(one, 8U, false);
  REQUIRE(!TableSelect::contains(other, 5U));
  REQUIRE(TableSelect::contains(other, 8U));
}

TEST_CASE("Shift-click selects from where it started, either way") {
  TableSelection selection = TableSelect::click(std::nullopt, 5U, false);
  selection = TableSelect::click(selection, 8U, true);
  REQUIRE(TableSelect::run(selection).first == 5U);
  REQUIRE(TableSelect::run(selection).count == 4U);

  selection = TableSelect::click(selection, 2U, true);
  REQUIRE(TableSelect::run(selection).first == 2U);
  REQUIRE(TableSelect::run(selection).count == 4U);
  REQUIRE(selection.cursor == 2U);
  REQUIRE(!TableSelect::contains(selection, 6U));
  REQUIRE(!TableSelect::contains(selection, 1U));
}

TEST_CASE("Shift-click with nothing selected selects that row") {
  const TableSelection selection = TableSelect::click(std::nullopt, 3U, true);
  REQUIRE(TableSelect::run(selection).count == 1U);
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
  REQUIRE(TableSelect::run(longer).count == 2U);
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

// All the selected rows.
std::vector<RowRange> all(const std::optional<TableSelection>& i_selection) {
  return TableSelect::ranges(got(i_selection));
}

TEST_CASE("Ctrl-click adds a row, and keeps what was selected") {
  TableSelection selection = TableSelect::click(std::nullopt, 2U, false);
  selection = TableSelect::click(selection, 4U, true);
  selection = got(TableSelect::toggle(selection, 8U, false));
  REQUIRE(TableSelect::ranges(selection) ==
          std::vector<RowRange>{{2U, 3U}, {8U, 1U}});
  REQUIRE(TableSelect::count(selection) == 4U);
  REQUIRE(TableSelect::contains(selection, 3U));
  REQUIRE(!TableSelect::contains(selection, 6U));
  REQUIRE(TableSelect::contains(selection, 8U));

  // A row next to a kept run joins it.
  REQUIRE(all(TableSelect::toggle(selection, 5U, false)) ==
          std::vector<RowRange>{{2U, 4U}, {8U, 1U}});
}

TEST_CASE("Ctrl-click on a selected row takes it out") {
  const TableSelection five{2U, 6U};
  const TableSelection split = got(TableSelect::toggle(five, 4U, false));
  REQUIRE(TableSelect::ranges(split) ==
          std::vector<RowRange>{{2U, 2U}, {5U, 2U}});
  REQUIRE(!split.running);
  REQUIRE(split.cursor == 4U);
  // The last row out leaves nothing.
  REQUIRE(!TableSelect::toggle(TableSelection{3U, 3U}, 3U, false));
}

TEST_CASE("Shift-click goes on from the last Ctrl-click, keeping the rest") {
  TableSelection selection{1U, 2U};
  selection = got(TableSelect::toggle(selection, 6U, false));
  selection = TableSelect::click(selection, 8U, true);
  REQUIRE(TableSelect::ranges(selection) ==
          std::vector<RowRange>{{1U, 2U}, {6U, 3U}});
  // Again, from the same anchor: the run changes, the rest stays.
  selection = TableSelect::click(selection, 7U, true);
  REQUIRE(TableSelect::ranges(selection) ==
          std::vector<RowRange>{{1U, 2U}, {6U, 2U}});
  // Shift with the arrows does the same; a plain arrow leaves one row.
  REQUIRE(all(TableSelect::step(selection, SELECT_STEP_DOWN, true, TEN)) ==
          std::vector<RowRange>{{1U, 2U}, {6U, 3U}});
  REQUIRE(all(TableSelect::step(selection, SELECT_STEP_DOWN, false, TEN)) ==
          std::vector<RowRange>{{8U, 1U}});
  // A plain click leaves one row too.
  REQUIRE(TableSelect::ranges(TableSelect::click(selection, 0U, false)) ==
          std::vector<RowRange>{{0U, 1U}});
}

TEST_CASE("Ctrl+Shift-click adds the rows from the anchor") {
  TableSelection selection{1U, 1U};
  selection = got(TableSelect::toggle(selection, 4U, false));
  selection = got(TableSelect::toggle(selection, 6U, true));
  REQUIRE(TableSelect::ranges(selection) ==
          std::vector<RowRange>{{1U, 1U}, {4U, 3U}});
  // A drag moves the end of the run being made.
  REQUIRE(all(TableSelect::dragTo(selection, 8U)) ==
          std::vector<RowRange>{{1U, 1U}, {4U, 5U}});
}

TEST_CASE("Kept runs are brought within the rows too") {
  const TableSelection selection{9U, 9U, {{2U, 3U}, {7U, 6U}}, true};
  REQUIRE(all(TableSelect::clamp(selection, {8U, 4.0})) ==
          std::vector<RowRange>{{2U, 3U}, {7U, 1U}});
  const TableSelection gone{1U, 1U, {{12U, 2U}}, false};
  REQUIRE(!TableSelect::clamp(gone, TEN));
}

TEST_CASE("With nothing selected or no rows there is no selection") {
  REQUIRE(!TableSelect::step(std::nullopt, SELECT_STEP_DOWN, false, TEN));
  REQUIRE(!TableSelect::clamp(TableSelection{1U, 2U}, {0U, 4.0}));
}

}  // namespace
}  // namespace iv::ui
