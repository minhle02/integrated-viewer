#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <optional>
#include <vector>

#include "iv/logcat/client/TableControl.h"
#include "iv/ui/TableSelect.h"

namespace iv::logcat {
namespace {

// A hundred rows, of which ten fit, in a track of 100 with a thumb of 20 at
// least.
class Table {
 public:
  Table() {
    list.rowCount = 100U;
    apply(TableResized{10.0, {100.0, 20.0}});
  }

  // Does it, and lets the list take what it reports.
  TableOutcome apply(const TableGesture& i_gesture) {
    const TableOutcome outcome = control.apply(list, i_gesture);
    take(outcome.report);
    return outcome;
  }
  void settle() { take(control.settle(list)); }

  uint64_t top() const { return list.scroll.position.row; }
  // Zeros where there is none.
  ui::ScrollThumb thumb() const {
    return control.thumb(list).value_or(ui::ScrollThumb{});
  }
  uint64_t anchor() const { return selection().anchor; }
  uint64_t cursor() const { return selection().cursor; }
  // Every selected row, as runs.
  std::vector<ui::RowRange> ranges() const {
    return ui::TableSelect::ranges(selection());
  }

  RowListState list;
  TableControl control;

 private:
  using Selection = decltype(RowListState::selection)::value_type;
  Selection selection() const { return list.selection.value_or(Selection{}); }

  void take(const std::optional<RowsReported>& i_report) {
    if (i_report) {
      list.scroll = i_report->scroll;
      list.visible = i_report->visible;
      list.selection = i_report->selection;
      list.jumpTo.reset();
    }
  }
};

TEST_CASE("Nothing is reported until the table's size is known") {
  RowListState list;
  list.rowCount = 100U;
  TableControl control;
  REQUIRE_FALSE(control.settle(list));
  REQUIRE_FALSE(control.apply(list, TableScrolled{5.0}).report);
  REQUIRE_FALSE(control.thumb(list));
  const TableOutcome sized =
      control.apply(list, TableResized{10.0, {100.0, 20.0}});
  REQUIRE(sized.report);
  REQUIRE(sized.report.value_or(RowsReported{}).visible.count == 10U);
}

TEST_CASE("Scrolling moves the view within the rows, and pages a screen") {
  Table table;
  table.apply(TableScrolled{2.5});
  REQUIRE(table.top() == 2U);
  REQUIRE(table.list.scroll.position.offset == 0.5);
  REQUIRE(table.list.visible.count == 11U);  // one more, partly
  table.apply(TableScrolled{-10.0});
  REQUIRE(table.top() == 0U);
  table.apply(TablePaged{false});
  REQUIRE(table.top() == 9U);
  table.apply(TablePaged{true});
  REQUIRE(table.top() == 0U);
  // Nothing to say when it cannot move.
  REQUIRE_FALSE(table.apply(TableScrolled{-1.0}).report);
}

TEST_CASE("A view at the end follows the rows as they come") {
  Table table;
  table.apply(TableToEnd{true});
  REQUIRE(table.top() == 90U);
  REQUIRE(table.list.scroll.following);
  table.list.rowCount = 150U;
  table.settle();
  REQUIRE(table.top() == 140U);
  table.apply(TableScrolled{-1.0});
  REQUIRE_FALSE(table.list.scroll.following);
  table.list.rowCount = 160U;
  table.settle();
  REQUIRE(table.top() == 139U);
  table.apply(TableToEnd{false});
  REQUIRE(table.top() == 0U);
}

TEST_CASE("A jump asked for is made, and a view past the rows comes back") {
  Table table;
  table.list.jumpTo = 50U;
  table.settle();
  REQUIRE(table.top() == 45U);  // the row in the middle
  table.list.rowCount = 20U;
  table.settle();
  REQUIRE(table.top() == 10U);
}

TEST_CASE("The thumb is dragged by the rows there were when it was taken") {
  Table table;
  REQUIRE(table.thumb().height == 20.0);
  table.apply(ThumbDragged{40.0});
  REQUIRE(table.top() == 45U);
  REQUIRE(table.thumb().top == 40.0);
  // More rows come: the drag still means what it meant.
  table.list.rowCount = 1000U;
  table.apply(ThumbDragged{20.0});
  REQUIRE(table.top() == 22U);
  // Dragged to the bottom means the newest row.
  table.apply(ThumbDragged{80.0});
  REQUIRE(table.top() == 990U);
  REQUIRE(table.list.scroll.following);
  table.apply(ThumbReleased{});
  table.apply(ThumbDragged{0.0});
  REQUIRE(table.top() == 0U);
}

TEST_CASE("A click selects, extends with Shift, and stops following") {
  Table table;
  table.apply(TableToEnd{true});
  TableOutcome outcome = table.apply(RowPressed{92U, false});
  REQUIRE(outcome.pressed == 92U);
  REQUIRE_FALSE(table.list.scroll.following);
  REQUIRE(table.anchor() == 92U);
  table.apply(RowPressed{95U, true});
  REQUIRE(table.anchor() == 92U);
  REQUIRE(table.cursor() == 95U);
  // With Shift it is not a press, which in the results would open the line.
  outcome = table.apply(RowPressed{95U, true});
  REQUIRE_FALSE(outcome.pressed);
  REQUIRE_FALSE(outcome.report);
  // A click on the same row again is still a click, with no news.
  outcome = table.apply(RowPressed{95U, false});
  REQUIRE(outcome.pressed == 95U);
  REQUIRE(table.apply(RowPressed{95U, false}).pressed == 95U);
  REQUIRE_FALSE(table.apply(RowPressed{100U, false}).pressed);
}

TEST_CASE("Ctrl-click adds a row, and takes a selected one out") {
  Table table;
  table.apply(RowPressed{10U, false});
  table.apply(RowPressed{12U, true});
  const TableOutcome outcome = table.apply(RowPressed{20U, false, true});
  REQUIRE_FALSE(outcome.pressed);
  REQUIRE(table.ranges() == std::vector<ui::RowRange>{{10U, 3U}, {20U, 1U}});
  table.apply(RowPressed{11U, false, true});
  REQUIRE(table.ranges() ==
          std::vector<ui::RowRange>{{10U, 1U}, {12U, 1U}, {20U, 1U}});
  // A drag from the row taken out selects nothing more.
  table.apply(RowDragged{15U});
  REQUIRE(table.ranges().size() == 3U);
}

TEST_CASE("A drag extends the selection without pressing") {
  Table table;
  table.apply(RowPressed{3U, false});
  const TableOutcome outcome = table.apply(RowDragged{500U});
  REQUIRE_FALSE(outcome.pressed);
  REQUIRE(table.anchor() == 3U);
  REQUIRE(table.cursor() == 99U);
}

TEST_CASE("A right-click keeps a selection that has the row") {
  Table table;
  table.apply(RowPressed{3U, false});
  table.apply(RowPressed{5U, true});
  table.apply(RowMenuOpened{4U});
  REQUIRE(table.anchor() == 3U);
  table.apply(RowMenuOpened{8U});
  REQUIRE(table.anchor() == 8U);
  REQUIRE(table.cursor() == 8U);
}

TEST_CASE("The arrows move the selection and keep it in view") {
  Table table;
  table.apply(SelectionStepped{false, false});  // nothing selected: scrolls
  REQUIRE(table.top() == 1U);
  table.apply(RowPressed{10U, false});
  table.apply(SelectionStepped{false, false});
  REQUIRE(table.cursor() == 11U);
  REQUIRE(table.top() == 2U);
  table.apply(SelectionStepped{false, true});
  REQUIRE(table.anchor() == 11U);
  REQUIRE(table.cursor() == 12U);
}

}  // namespace
}  // namespace iv::logcat
