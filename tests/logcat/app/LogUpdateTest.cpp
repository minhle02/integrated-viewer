#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <vector>

#include "iv/logcat/app/log/LogUpdate.h"
#include "iv/mvu/Compose.h"

namespace iv::logcat {
namespace {

void apply(LogState& o_state, const LogMsg& i_msg) {
  mvu::Compose::child<LogUpdate>(o_state, i_msg);
}

// Ten rows from i_first, which say which they are by their line number.
RowsArrived rowsFrom(const uint64_t i_first) {
  std::vector<Row> rows(10U);
  for (size_t index = 0U; index < rows.size(); ++index) {
    rows[index].lineNumber = i_first + index;
  }
  return {0U, i_first, 1000U, rows};
}

// A screen from i_first with i_row selected.
RowsReported selected(const uint64_t i_first, const uint64_t i_row) {
  return {{{i_first, 0.0}, false},
          {i_first, 10U},
          ui::TableSelection{i_row, i_row}};
}

// The line number of the row shown in the detail panel.
std::optional<uint64_t> detail(const LogState& i_state) {
  if (!i_state.detail) {
    return std::nullopt;
  }
  return i_state.detail->line.lineNumber;
}

TEST_CASE("The detail is the selected row, and stays while scrolled away") {
  LogState state;
  apply(state, rowsFrom(0U));
  REQUIRE(!detail(state).has_value());
  apply(state, selected(0U, 3U));
  REQUIRE(detail(state) == 3U);

  apply(state, selected(500U, 3U));
  apply(state, rowsFrom(500U));
  REQUIRE(detail(state) == 3U);
}

TEST_CASE("A row selected before it arrives is shown when it does") {
  LogState state;
  apply(state, rowsFrom(0U));
  apply(state, selected(0U, 3U));
  // Such as the End key, which selects a row not here yet.
  apply(state, selected(990U, 999U));
  REQUIRE(!detail(state).has_value());
  apply(state, rowsFrom(990U));
  REQUIRE(detail(state) == 999U);
}

TEST_CASE("No selection, or other files, empty the detail") {
  LogState state;
  apply(state, rowsFrom(0U));
  apply(state, selected(0U, 3U));
  apply(state, RowsReported{{}, {0U, 10U}, std::nullopt});
  REQUIRE(!detail(state).has_value());
  apply(state, selected(0U, 4U));
  apply(state, RowsClear{});
  REQUIRE(!detail(state).has_value());
}

}  // namespace
}  // namespace iv::logcat
