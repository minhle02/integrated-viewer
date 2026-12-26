#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <variant>
#include <vector>

#include "iv/host/ProgressPacer.h"
#include "support/Required.h"

namespace iv::host {
namespace {

using std::chrono::milliseconds;
using Clock = ProgressPacer::Clock;

constexpr Clock::time_point START = Clock::time_point{} + std::chrono::hours{1};

logcat::Event panel(const logcat::Panel i_panel, const uint64_t i_rows) {
  return logcat::PanelProgress{1U, i_panel, 1U, i_rows, i_rows, 100U};
}

logcat::Event load(const uint64_t i_lines) {
  return logcat::LoadProgress{1U, 0U, 1U, i_lines, 100U, i_lines};
}

std::vector<logcat::Event> events(std::initializer_list<logcat::Event> i_all) {
  return i_all;
}

uint64_t rowsOf(const logcat::Event& i_event) {
  return std::get<logcat::PanelProgress>(i_event).rowCount;
}

}  // namespace

TEST_CASE("ProgressPacer: progress goes at once after a rest, then waits",
          "[host][pacer]") {
  ProgressPacer pacer(milliseconds{200});
  CHECK(pacer.take(events({panel(logcat::PANEL_LOG, 1U)}), START).size() == 1U);
  CHECK_FALSE(pacer.due());

  // Within the interval: held, and the newest of the panel replaces the older.
  CHECK(pacer
            .take(events({panel(logcat::PANEL_LOG, 2U)}),
                  START + milliseconds{10})
            .empty());
  CHECK(pacer
            .take(events({panel(logcat::PANEL_LOG, 3U)}),
                  START + milliseconds{50})
            .empty());
  REQUIRE(pacer.due());
  CHECK(testsupport::Required::of(pacer.due()) == START + milliseconds{200});

  const auto sent = pacer.take({}, START + milliseconds{200});
  REQUIRE(sent.size() == 1U);
  CHECK(rowsOf(sent[0]) == 3U);
  CHECK_FALSE(pacer.due());
}

TEST_CASE("ProgressPacer: each panel, and the load, keep their newest",
          "[host][pacer]") {
  ProgressPacer pacer(milliseconds{200});
  pacer.take(events({load(1U)}), START);
  pacer.take(events({panel(logcat::PANEL_LOG, 1U), load(2U),
                     panel(logcat::PANEL_SEARCH, 5U),
                     panel(logcat::PANEL_LOG, 2U), load(3U)}),
             START + milliseconds{1});
  const auto sent = pacer.take({}, START + milliseconds{200});
  REQUIRE(sent.size() == 3U);
  CHECK(rowsOf(sent[0]) == 5U);
  CHECK(rowsOf(sent[1]) == 2U);
  CHECK(std::get<logcat::LoadProgress>(sent[2]).lineCount == 3U);
}

TEST_CASE("ProgressPacer: any other event goes at once, after what waits",
          "[host][pacer]") {
  ProgressPacer pacer(milliseconds{200});
  pacer.take(events({panel(logcat::PANEL_LOG, 1U)}), START);
  pacer.take(events({panel(logcat::PANEL_LOG, 2U)}), START + milliseconds{5});
  const auto sent =
      pacer.take(events({logcat::PanelFinished{1U, logcat::PANEL_LOG, 1U}}),
                 START + milliseconds{6});
  REQUIRE(sent.size() == 2U);
  CHECK(rowsOf(sent[0]) == 2U);
  CHECK(std::holds_alternative<logcat::PanelFinished>(sent[1]));
  CHECK_FALSE(pacer.due());

  // Rows answer a scroll: never held, even right after a send.
  CHECK(pacer.take(events({logcat::RowsReady{}}), START + milliseconds{7})
            .size() == 1U);
}

TEST_CASE("ProgressPacer: an interval of 0 holds nothing", "[host][pacer]") {
  ProgressPacer pacer(milliseconds{0});
  for (uint64_t rows = 1U; rows <= 3U; ++rows) {
    CHECK(pacer.take(events({panel(logcat::PANEL_LOG, rows)}), START).size() ==
          1U);
  }
  CHECK_FALSE(pacer.due());
}

}  // namespace iv::host
