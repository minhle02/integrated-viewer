#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <variant>
#include <vector>

#include "iv/logcat/app/rows/RowList.h"
#include "iv/logcat/app/rows/RowListUpdate.h"
#include "iv/mvu/Compose.h"

namespace iv::logcat {
namespace {

constexpr uint64_t MANY = 100'000U;
// What the table says a screen holds.
constexpr uint64_t SCREEN = 40U;

// What a message asks for, if anything.
std::optional<RowsWanted> apply(RowListState& o_state,
                                const RowListMsg& i_msg) {
  const auto out = mvu::Compose::child<RowListUpdate>(o_state, i_msg);
  REQUIRE(out.size() <= 1U);
  if (out.empty()) {
    return std::nullopt;
  }
  return std::get<RowsWanted>(out.front());
}

// The same, failing the test if nothing is asked for.
RowsWanted asks(RowListState& o_state, const RowListMsg& i_msg) {
  const std::optional<RowsWanted> wanted = apply(o_state, i_msg);
  if (!wanted) {
    throw std::logic_error("nothing was asked for");
  }
  return *wanted;
}

// A screen of rows from i_first.
RowsReported at(const uint64_t i_first, const uint64_t i_count = SCREEN) {
  return {{{i_first, 0.0}, false}, {i_first, i_count}, std::nullopt};
}

// Rows that say which they are by their line number.
RowsArrived rowsFrom(const uint64_t i_ticket, const ui::RowRange& i_range,
                     const uint64_t i_rowCount = MANY) {
  std::vector<Row> rows(static_cast<size_t>(i_range.count));
  for (size_t index = 0U; index < rows.size(); ++index) {
    rows[index].lineNumber = i_range.first + index;
  }
  return {i_ticket, i_range.first, i_rowCount, rows};
}

RowsArrived answer(const RowsWanted& i_wanted) {
  return rowsFrom(i_wanted.ticket, {i_wanted.first, i_wanted.count});
}

bool shows(const RowListState& i_state, const uint64_t i_row) {
  const Row* const row = RowList::at(i_state, i_row);
  return row != nullptr && row->lineNumber == i_row;
}

// A long list at its top, with the screen and its margin held.
RowListState settled() {
  RowListState state;
  apply(state, RowsCounted{MANY});
  const RowsWanted screen = asks(state, at(0U));
  const RowsWanted margin = asks(state, answer(screen));
  apply(state, answer(margin));
  return state;
}

TEST_CASE("Nothing is asked until the table says what is in view") {
  RowListState state;
  REQUIRE(!apply(state, RowsCounted{MANY}).has_value());
  const RowsWanted wanted = asks(state, at(0U));
  REQUIRE(wanted.first == 0U);
  REQUIRE(wanted.count == SCREEN);
  // Asked once, however often the table says the same.
  REQUIRE(!apply(state, at(0U)).has_value());
}

TEST_CASE("The screen is fetched first, and the margin around it after") {
  RowListState state;
  apply(state, RowsCounted{MANY});
  const RowsWanted screen = asks(state, at(5000U));
  const RowsWanted margin = asks(state, answer(screen));
  REQUIRE(margin.first == 5000U - SCREEN);
  REQUIRE(margin.count == 3U * SCREEN);
  REQUIRE(margin.ticket > screen.ticket);
  REQUIRE(shows(state, 5000U));
  REQUIRE(!apply(state, answer(margin)).has_value());
  REQUIRE(shows(state, 4960U));
  REQUIRE(shows(state, 5079U));
  REQUIRE(RowList::at(state, 4959U) == nullptr);
  REQUIRE(RowList::at(state, 5080U) == nullptr);
}

TEST_CASE("Scrolling asks again only near the edge of what is held") {
  RowListState state = settled();  // holds rows 0 to 79
  REQUIRE(!apply(state, at(15U)).has_value());
  const RowsWanted more = asks(state, at(30U));
  REQUIRE(more.first == 0U);
  REQUIRE(more.count == 30U + 2U * SCREEN);
  // Nothing further while that is on its way.
  REQUIRE(!apply(state, at(35U)).has_value());
}

TEST_CASE("A jump asks for the screen alone, and older answers do no harm") {
  RowListState state = settled();
  const RowsWanted near = asks(state, at(30U));
  const RowsWanted far = asks(state, at(50'000U));
  REQUIRE(far.first == 50'000U);
  REQUIRE(far.count == SCREEN);
  // The fetch still on its way arrives: nothing new is asked.
  REQUIRE(!apply(state, answer(near)).has_value());
  asks(state, answer(far));  // the margin
  REQUIRE(shows(state, 50'000U));
}

TEST_CASE("Rows that fill the screen are not given up for others") {
  RowListState state = settled();
  REQUIRE(!apply(state, rowsFrom(1U, {3000U, SCREEN})).has_value());
  REQUIRE(shows(state, 0U));
  REQUIRE(RowList::at(state, 3000U) == nullptr);
}

TEST_CASE("A list shorter than the screen is asked for whole, as it grows") {
  RowListState state;
  apply(state, RowsCounted{10U});
  const RowsWanted ten = asks(state, at(0U, 10U));
  REQUIRE(ten.count == 10U);
  REQUIRE(!apply(state, rowsFrom(ten.ticket, {0U, 10U}, 10U)).has_value());
  apply(state, RowsCounted{25U});
  // The table now has more to show.
  const RowsWanted more = asks(state, at(0U, 25U));
  REQUIRE(more.count == 25U);
}

TEST_CASE("Rows that cannot be read are not asked for again at once") {
  RowListState state;
  apply(state, RowsCounted{MANY});
  const RowsWanted wanted = asks(state, at(0U));
  // Only some of them arrive.
  REQUIRE(!apply(state, rowsFrom(wanted.ticket, {0U, 7U})).has_value());
  REQUIRE(shows(state, 6U));
  // The next move asks.
  REQUIRE(apply(state, at(1U)).has_value());
}

TEST_CASE("An answer that is ahead of the count raises it") {
  RowListState state;
  apply(state, RowsCounted{50U});
  const RowsWanted wanted = asks(state, at(0U));
  apply(state, rowsFrom(wanted.ticket, {0U, SCREEN}, 900U));
  REQUIRE(state.rowCount == 900U);
}

TEST_CASE("A view too tall for one fetch is not asked for for ever") {
  RowListState state;
  apply(state, RowsCounted{MANY});
  const RowsWanted screen = asks(state, at(20'000U, 50'000U));
  REQUIRE(screen.count <= 10'000U);
  const RowsWanted margin = asks(state, answer(screen));
  REQUIRE(margin.count <= 10'000U);
  REQUIRE(!apply(state, answer(margin)).has_value());
}

TEST_CASE("Clearing forgets the rows, and does not reuse a ticket") {
  RowListState state = settled();
  const uint64_t last = state.lastTicket;
  REQUIRE(!apply(state, RowsClear{}).has_value());
  REQUIRE(state.rowCount == 0U);
  REQUIRE(state.held.empty());
  REQUIRE(!state.pending.has_value());
  apply(state, RowsCounted{MANY});
  REQUIRE(asks(state, at(0U)).ticket > last);
}

}  // namespace
}  // namespace iv::logcat
