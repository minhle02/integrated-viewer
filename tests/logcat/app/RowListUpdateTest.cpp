#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/app/rows/RowList.h"
#include "iv/logcat/app/rows/RowListUpdate.h"
#include "iv/logcat/app/rows/SelectedLines.h"
#include "iv/mvu/Compose.h"

namespace iv::logcat {
namespace {

constexpr uint64_t MANY = 100'000U;
// What the table says a screen holds.
constexpr uint64_t SCREEN = 40U;

// The row a fetch starts at.
uint64_t rowOf(const RowsWanted& i_wanted) {
  return std::get<uint64_t>(i_wanted.start);
}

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

// Rows that say which they are by their line number. Their marks say it too: a
// row is marked by the filter with its own number.
RowsArrived rowsFrom(const uint64_t i_ticket, const ui::RowRange& i_range,
                     const uint64_t i_rowCount = MANY) {
  std::vector<Row> rows(static_cast<size_t>(i_range.count));
  std::vector<std::vector<FilterId>> marks(rows.size());
  for (size_t index = 0U; index < rows.size(); ++index) {
    rows[index].lineNumber = i_range.first + index;
    rows[index].id = {0U, i_range.first + index};
    rows[index].line = std::to_string(i_range.first + index);
    // Not logcat, so it is copied as it is.
    rows[index].message = {0U, static_cast<uint32_t>(rows[index].line.size())};
    marks[index] = {static_cast<FilterId>(i_range.first + index)};
  }
  return {i_ticket, i_range.first, i_rowCount, rows, std::nullopt, marks};
}

RowsArrived answer(const RowsWanted& i_wanted) {
  return rowsFrom(i_wanted.ticket, {rowOf(i_wanted), i_wanted.count});
}

bool shows(const RowListState& i_state, const uint64_t i_row) {
  const Row* const row = RowList::at(i_state, i_row);
  return row != nullptr && row->lineNumber == i_row;
}

// Whether the row is held with the marks rowsFrom gives it.
bool marked(const RowListState& i_state, const uint64_t i_row) {
  const std::span<const FilterId> marks = RowList::marksAt(i_state, i_row);
  return marks.size() == 1U && marks.front() == i_row;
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
  REQUIRE(rowOf(wanted) == 0U);
  REQUIRE(wanted.count == SCREEN);
  // Asked once, however often the table says the same.
  REQUIRE(!apply(state, at(0U)).has_value());
}

TEST_CASE("The screen is fetched first, and the margin around it after") {
  RowListState state;
  apply(state, RowsCounted{MANY});
  const RowsWanted screen = asks(state, at(5000U));
  const RowsWanted margin = asks(state, answer(screen));
  REQUIRE(rowOf(margin) == 5000U - SCREEN);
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
  REQUIRE(rowOf(more) == 0U);
  REQUIRE(more.count == 30U + 2U * SCREEN);
  // Nothing further while that is on its way.
  REQUIRE(!apply(state, at(35U)).has_value());
}

TEST_CASE("A jump asks for the screen alone, and older answers do no harm") {
  RowListState state = settled();
  const RowsWanted near = asks(state, at(30U));
  const RowsWanted far = asks(state, at(50'000U));
  REQUIRE(rowOf(far) == 50'000U);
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
  REQUIRE(state.marks.empty());
  REQUIRE(!state.pending.has_value());
  apply(state, RowsCounted{MANY});
  REQUIRE(asks(state, at(0U)).ticket > last);
}

TEST_CASE("Marks are held with the rows they came with") {
  RowListState state = settled();  // holds rows 0 to 79
  REQUIRE(state.marks.size() == state.held.size());
  REQUIRE(marked(state, 0U));
  REQUIRE(marked(state, 79U));
  REQUIRE(RowList::marksAt(state, 80U).empty());

  // Rows far away take the place of those held, marks and all.
  const RowsWanted far = asks(state, at(50'000U));
  const RowsWanted margin = asks(state, answer(far));
  apply(state, answer(margin));
  REQUIRE(state.marks.size() == state.held.size());
  REQUIRE(marked(state, 50'000U));
  REQUIRE(RowList::marksAt(state, 0U).empty());
}

TEST_CASE("Rows that are not given up keep their marks") {
  RowListState state = settled();
  REQUIRE(!apply(state, rowsFrom(1U, {3000U, SCREEN})).has_value());
  REQUIRE(marked(state, 0U));
  REQUIRE(RowList::marksAt(state, 3000U).empty());
}

TEST_CASE("New marks replace those of the rows held, and no row is asked for") {
  RowListState state = settled();
  const std::vector<Row> held = state.held;
  std::vector<std::vector<FilterId>> marks(state.held.size());
  marks[3] = {7U, 9U};

  REQUIRE(!apply(state, RowsMarked{marks}).has_value());

  CHECK(RowList::marksAt(state, 3U).size() == 2U);
  CHECK(RowList::marksAt(state, 3U).front() == 7U);
  CHECK(RowList::marksAt(state, 0U).empty());
  CHECK(state.held.size() == held.size());
  CHECK(shows(state, 3U));
  CHECK(!state.pending.has_value());
}

TEST_CASE("A row without marks, as when none came, has none") {
  RowListState state;
  apply(state, RowsCounted{10U});
  asks(state, at(0U, 10U));
  RowsArrived arrived = rowsFrom(1U, {0U, 10U}, 10U);
  arrived.marks.clear();
  apply(state, arrived);

  REQUIRE(shows(state, 4U));
  REQUIRE(RowList::marksAt(state, 4U).empty());
}

// A long list with row 500 at the top, and a bit above the edge.
RowListState at500() {
  RowListState state = settled();
  const RowsReported report{{{500U, 0.5}, false}, {500U, SCREEN}, std::nullopt};
  const RowsWanted screen = asks(state, report);
  apply(state, answer(asks(state, answer(screen))));
  return state;
}

// The answer to a fetch of a line: it is at i_row now.
RowsArrived found(const RowsWanted& i_wanted, const uint64_t i_row,
                  const uint64_t i_rowCount) {
  RowsArrived arrived =
      rowsFrom(i_wanted.ticket, {i_row, i_wanted.count}, i_rowCount);
  arrived.anchorRow = i_row;
  return arrived;
}

TEST_CASE("A reload looks for the line at the top, and drops the old rows") {
  RowListState state = at500();
  state.selection = ui::TableSelection{501U, 501U};
  const RowsWanted wanted = asks(state, RowsReload{});
  REQUIRE(std::get<LineId>(wanted.start).line == 500U);
  REQUIRE(wanted.count == 2U * SCREEN);
  REQUIRE(!state.selection.has_value());
  // They are of the old filters, so none is drawn while the line is sought.
  REQUIRE(state.held.empty());
  REQUIRE(state.marks.empty());

  // News of the new rows changes nothing yet, and nothing else is asked for,
  // since it would take the place of the fetch of the line.
  REQUIRE(!apply(state, RowsCounted{0U}).has_value());
  REQUIRE(!apply(state, RowsCounted{300U}).has_value());
  REQUIRE(state.rowCount == MANY);  // the scrollbar stays where it was
  // A change of size is not scrolling, and a click selects no new row.
  REQUIRE(!apply(state, RowsReported{{{500U, 0.5}, false},
                                     {500U, SCREEN + 1U},
                                     ui::TableSelection{502U, 502U}})
               .has_value());
  REQUIRE(!state.selection.has_value());
  // An older answer is not the one waited for.
  REQUIRE(!apply(state, rowsFrom(1U, {0U, SCREEN})).has_value());
  REQUIRE(std::holds_alternative<RowsSeeking>(state.phase));
}

TEST_CASE("The line found goes where it was, at the top") {
  RowListState state = at500();
  const RowsWanted wanted = asks(state, RowsReload{});
  const std::optional<RowsWanted> margin =
      apply(state, found(wanted, 120U, 900U));

  REQUIRE(std::holds_alternative<RowsShowing>(state.phase));
  REQUIRE(state.rowCount == 900U);
  REQUIRE(state.scroll.position.row == 120U);
  REQUIRE(state.scroll.position.offset == 0.5);
  REQUIRE(!state.scroll.following);
  REQUIRE(shows(state, 120U));
  REQUIRE(marked(state, 120U));
  // The rows above it are fetched next.
  REQUIRE(margin.has_value());
}

TEST_CASE("With no line left at or after it, a reload shows the end") {
  RowListState state = at500();
  const RowsWanted wanted = asks(state, RowsReload{});
  apply(state, rowsFrom(wanted.ticket, {220U, wanted.count}, 300U));
  REQUIRE(state.rowCount == 300U);
  REQUIRE(state.scroll.position.row == 300U - SCREEN);
  REQUIRE(std::holds_alternative<RowsShowing>(state.phase));
}

TEST_CASE("Scrolling gives up the line, and shows the new rows") {
  RowListState state = at500();
  asks(state, RowsReload{});
  apply(state, RowsCounted{300U});
  const RowsWanted wanted = asks(state, at(40U));
  REQUIRE(std::holds_alternative<RowsShowing>(state.phase));
  REQUIRE(state.rowCount == 300U);
  REQUIRE(state.held.empty());
  REQUIRE(rowOf(wanted) == 40U);
}

TEST_CASE("A second reload looks for the same line") {
  RowListState state = at500();
  const RowsWanted first = asks(state, RowsReload{});
  const RowsWanted second = asks(state, RowsReload{});
  REQUIRE(std::get<LineId>(second.start).line == 500U);
  REQUIRE(second.ticket > first.ticket);
  REQUIRE(!apply(state, found(first, 9U, 900U)).has_value());
  REQUIRE(std::holds_alternative<RowsSeeking>(state.phase));
}

TEST_CASE("A reload while following starts over, and keeps following") {
  RowListState state = at500();
  apply(state, RowsReported{{{500U, 0.0}, true}, {500U, SCREEN}, std::nullopt});
  REQUIRE(!apply(state, RowsReload{}).has_value());
  REQUIRE(std::holds_alternative<RowsShowing>(state.phase));
  REQUIRE(state.rowCount == 0U);
  REQUIRE(state.held.empty());
  REQUIRE(state.scroll.following);
}

TEST_CASE("A reload with nothing shown has nowhere to return to") {
  RowListState state;
  REQUIRE(!apply(state, RowsReload{}).has_value());
  REQUIRE(std::holds_alternative<RowsShowing>(state.phase));
}

// The row the selection ends at, failing the test if there is none.
uint64_t cursorOf(const RowListState& i_state) {
  if (!i_state.selection) {
    throw std::logic_error("no selection");
  }
  return i_state.selection->cursor;
}

RowsReveal reveal(const uint64_t i_line) { return {{0U, i_line}}; }

TEST_CASE("A reveal asks for the line, selects it and brings it into view") {
  RowListState state = at500();
  const RowsWanted wanted = asks(state, reveal(9000U));
  REQUIRE(std::get<LineId>(wanted.start).line == 9000U);
  REQUIRE(std::holds_alternative<RowsSeeking>(state.phase));

  const RowsWanted around = asks(state, found(wanted, 9000U, MANY));
  REQUIRE(std::holds_alternative<RowsShowing>(state.phase));
  REQUIRE(cursorOf(state) == 9000U);
  REQUIRE(state.jumpTo == std::optional<uint64_t>(9000U));
  // The screen the table is about to show, with the line in its middle.
  REQUIRE(rowOf(around) == 9000U - SCREEN / 2U);

  apply(state, at(8980U));
  REQUIRE(!state.jumpTo.has_value());
}

TEST_CASE("A line already in view is revealed without moving") {
  RowListState state = at500();
  const RowsWanted wanted = asks(state, reveal(510U));
  apply(state, found(wanted, 510U, MANY));
  REQUIRE(state.visible.first == 500U);
  REQUIRE(state.scroll.position.row == 500U);
  REQUIRE(cursorOf(state) == 510U);
}

TEST_CASE("A reveal stops following, so that new rows do not move the view") {
  RowListState state = at500();
  apply(state, RowsReported{{{500U, 0.0}, true}, {500U, SCREEN}, std::nullopt});
  asks(state, reveal(9000U));
  REQUIRE(!state.scroll.following);
  // The rows there are can still grow while the line is sought.
  apply(state, RowsCounted{MANY + 5U});
  REQUIRE(state.rowCount == MANY + 5U);
  REQUIRE(
      !apply(state,
             RowsReported{{{500U, 0.0}, false}, {500U, SCREEN}, std::nullopt})
           .has_value());
  REQUIRE(std::holds_alternative<RowsSeeking>(state.phase));
}

TEST_CASE("Scrolling or clicking gives up a reveal, and keeps the rows") {
  RowListState state = at500();
  asks(state, reveal(9000U));
  apply(state, at(510U));
  REQUIRE(std::holds_alternative<RowsShowing>(state.phase));
  REQUIRE(shows(state, 510U));

  asks(state, reveal(9000U));
  RowsReported clicked = at(510U);
  clicked.selection = ui::TableSelection{512U, 512U};
  apply(state, clicked);
  REQUIRE(std::holds_alternative<RowsShowing>(state.phase));
  REQUIRE(cursorOf(state) == 512U);
}

TEST_CASE("With no line left at or after it, a reveal selects nothing") {
  RowListState state = at500();
  const RowsWanted wanted = asks(state, reveal(9000U));
  apply(state, rowsFrom(wanted.ticket, {220U, wanted.count}, 300U));
  REQUIRE(!state.selection.has_value());
  REQUIRE(!state.jumpTo.has_value());
}

TEST_CASE("A reveal during a reload waits for the new rows") {
  RowListState state = at500();
  asks(state, RowsReload{});
  const RowsWanted wanted = asks(state, reveal(9000U));
  // The rows shown are still the old ones, whose numbers mean nothing now.
  RowsReported clicked = at(500U);
  clicked.scroll.position.offset = 0.5;
  clicked.selection = ui::TableSelection{512U, 512U};
  REQUIRE(!apply(state, clicked).has_value());
  REQUIRE(!state.selection.has_value());
  apply(state, found(wanted, 40U, 900U));
  REQUIRE(cursorOf(state) == 40U);
  REQUIRE(state.rowCount == 900U);
}

// A report of a screen from i_view with these rows selected.
RowsReported selecting(const uint64_t i_view,
                       const ui::TableSelection& i_selection) {
  RowsReported report = at(i_view);
  report.selection = i_selection;
  return report;
}

// What copying a range of rows asks of the parent.
RowsCopy copyOf(RowListState& o_state, const ui::RowRange& i_rows) {
  const auto out =
      mvu::Compose::child<RowListUpdate>(o_state, RowsCopyPressed{{i_rows}});
  REQUIRE(out.size() == 1U);
  return std::get<RowsCopy>(out.front());
}

TEST_CASE("Selected lines are kept as they are seen, while they stay so") {
  RowListState state = settled();  // holds rows 0 to 79
  apply(state, selecting(0U, {10U, 12U}));
  REQUIRE(state.picked.size() == 3U);
  REQUIRE(state.picked.at(11U).line == "11");

  // Scrolled far away, the lines are still there.
  const RowsWanted far = asks(state, selecting(50'000U, {10U, 12U}));
  apply(state, answer(far));
  REQUIRE(state.picked.size() == 3U);

  apply(state, selecting(50'000U, {11U, 11U}));
  REQUIRE(state.picked.size() == 1U);
  apply(state, at(50'000U));
  REQUIRE(state.picked.empty());
}

TEST_CASE("A copy has the lines kept, and says which rows it lacks") {
  RowListState state = settled();
  apply(state, selecting(0U, {10U, 12U}));
  // The selection is extended to a row far off, as Shift-click does.
  const RowsWanted far = asks(state, selecting(5000U, {10U, 5020U}));
  apply(state, answer(far));

  const RowsCopy copy = copyOf(state, {10U, 5011U});
  REQUIRE(!copy.cut);
  // Rows 10 to 79 were held, and the screen at 5000.
  REQUIRE(copy.rows.size() == 70U + 21U);
  REQUIRE(copy.missing.size() == 1U);
  REQUIRE(copy.missing[0].first == 80U);
  REQUIRE(copy.missing[0].count == 5000U - 80U);
}

TEST_CASE("A copy takes ten thousand rows at most") {
  RowListState state = settled();
  apply(state, selecting(0U, {0U, 25'000U}));
  const RowsCopy copy = copyOf(state, {0U, 25'001U});
  REQUIRE(copy.cut);
  uint64_t rows = copy.rows.size();
  for (const RowSpan& span : copy.missing) {
    rows += span.count;
  }
  REQUIRE(rows == 10'000U);
}

TEST_CASE("The ends of a selection are at hand, however long it is") {
  RowListState state = settled();
  apply(state, selecting(0U, {10U, 10U}));
  const RowsWanted far = asks(state, selecting(50'000U, {10U, 50'020U}));
  apply(state, answer(far));
  // Back at the top, the last line is out of view.
  const RowsWanted near = asks(state, selecting(0U, {10U, 50'020U}));
  apply(state, answer(near));
  REQUIRE(RowList::at(state, 50'020U) == nullptr);

  const Row* const first = SelectedLines::at(state, 10U);
  const Row* const last = SelectedLines::at(state, 50'020U);
  REQUIRE(first != nullptr);
  REQUIRE(last != nullptr);
  CHECK(first->line == "10");
  CHECK(last->line == "50020");
  // Only the last one of those past what a copy takes.
  CHECK(SelectedLines::at(state, 50'019U) == nullptr);
  CHECK(copyOf(state, {10U, 50'011U}).rows.contains(50'020U) == false);
}

TEST_CASE("Nothing is copied while the rows are being read again") {
  RowListState state = at500();
  asks(state, RowsReload{});
  REQUIRE(state.picked.empty());
  REQUIRE(!apply(state, RowsCopyPressed{{{500U, 3U}}}).has_value());
}

// What the table reports while it follows a list of i_rowCount rows.
RowsReported tailOf(const uint64_t i_rowCount) {
  const uint64_t first = i_rowCount - SCREEN;
  return {{{first, 0.0}, true}, {first, SCREEN}, std::nullopt};
}

// A list followed at its end, with the rows there held.
RowListState following() {
  RowListState state;
  apply(state, RowsFollow{true});
  apply(state, RowsCounted{1000U});
  const RowsWanted screen = asks(state, tailOf(1000U));
  const RowsWanted margin = asks(
      state, rowsFrom(screen.ticket, {rowOf(screen), screen.count}, 1000U));
  apply(state, rowsFrom(margin.ticket, {rowOf(margin), margin.count}, 1000U));
  return state;
}

// Whether every row the following table would draw is held.
bool showsTail(const RowListState& i_state) {
  for (uint64_t row = i_state.rowCount - SCREEN; row < i_state.rowCount;
       ++row) {
    if (!shows(i_state, row)) {
      return false;
    }
  }
  return true;
}

TEST_CASE("While following, the list grows only once its new end has arrived") {
  RowListState state = following();
  // Far more than a screen is added between one answer and the next.
  const RowsWanted tail = asks(state, RowsCounted{50'000U});
  CHECK(state.rowCount == 1000U);
  CHECK(showsTail(state));
  CHECK(rowOf(tail) + tail.count == 50'000U);
  // Later counts do not take the place of the fetch on its way.
  CHECK(!apply(state, RowsCounted{90'000U}).has_value());
  CHECK(state.rowCount == 1000U);

  const RowsWanted next =
      asks(state, rowsFrom(tail.ticket, {rowOf(tail), tail.count}, 90'000U));
  CHECK(state.rowCount == 50'000U);
  CHECK(showsTail(state));
  CHECK(rowOf(next) + next.count == 90'000U);
  // The table moving to the new end asks for nothing else.
  CHECK(!apply(state, tailOf(50'000U)).has_value());

  apply(state, rowsFrom(next.ticket, {rowOf(next), next.count}, 90'000U));
  CHECK(state.rowCount == 90'000U);
  CHECK(showsTail(state));
}

TEST_CASE("Leaving the end shows every row there is") {
  RowListState state = following();
  asks(state, RowsCounted{50'000U});
  apply(state, at(900U));
  CHECK(state.rowCount == 50'000U);

  state = following();
  asks(state, RowsCounted{50'000U});
  apply(state, RowsFollow{false});
  CHECK(state.rowCount == 50'000U);
}

TEST_CASE("A new end that cannot be read is counted all the same") {
  RowListState state = following();
  const RowsWanted tail = asks(state, RowsCounted{50'000U});
  CHECK(!apply(state, rowsFrom(tail.ticket, {rowOf(tail), 0U}, 50'000U))
             .has_value());
  CHECK(state.rowCount == 50'000U);
}

TEST_CASE("With few tall rows in view, as many are asked for as could be") {
  RowListState state;
  apply(state, RowsCounted{MANY});
  RowsReported tall = at(5000U, 6U);
  tall.fits = 50U;
  const RowsWanted first = asks(state, tall);
  CHECK(rowOf(first) == 5000U);
  CHECK(first.count == 6U);
  // Then 50 more on each side, and not 6.
  const RowsWanted more = asks(state, answer(first));
  CHECK(rowOf(more) == 4950U);
  CHECK(more.count == 106U);
  CHECK_FALSE(apply(state, answer(more)));

  // Without the number, as many as are in view.
  RowListState other;
  apply(other, RowsCounted{MANY});
  const RowsWanted again = asks(other, answer(asks(other, at(5000U, 6U))));
  CHECK(rowOf(again) == 4994U);
  CHECK(again.count == 18U);
}

}  // namespace
}  // namespace iv::logcat
