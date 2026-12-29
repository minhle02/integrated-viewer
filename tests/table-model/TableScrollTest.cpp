#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <map>
#include <optional>
#include <stdexcept>
#include <utility>

#include "iv/ui/RowHeights.h"
#include "iv/ui/TableScroll.h"

namespace iv::ui {
namespace {

constexpr uint64_t HUGE_COUNT = 75'000'000U;
// 40 whole rows and half of another.
constexpr TableExtent HUGE_LOG{HUGE_COUNT, 40.5};
constexpr ScrollTrack TRACK{1000.0, 20.0};

ScrollState at(const uint64_t i_row) { return {{i_row, 0.0}, false}; }

// Rows of one line, but for some that are taller.
class Heights final : public RowHeights {
 public:
  explicit Heights(std::map<uint64_t, double> i_tall)
      : m_tall(std::move(i_tall)) {}
  double of(const uint64_t i_row) const override {
    const auto found = m_tall.find(i_row);
    return found == m_tall.end() ? 1.0 : found->second;
  }

 private:
  std::map<uint64_t, double> m_tall;
};

// The value, failing the test if there is none.
template <class T>
T got(const std::optional<T>& i_value) {
  if (!i_value) {
    throw std::logic_error("no value");
  }
  return *i_value;
}

TEST_CASE("The end shows the last row at the bottom edge") {
  const ScrollPosition end = TableScroll::end(HUGE_LOG);
  REQUIRE(end.row == HUGE_COUNT - 41U);
  REQUIRE(end.offset == Catch::Approx(0.5));
  const RowRange seen = TableScroll::visible(end, HUGE_LOG);
  REQUIRE(seen.first + seen.count == HUGE_COUNT);
}

TEST_CASE("Small movements add up, far into a huge log") {
  ScrollState state = at(60'000'000U);
  for (uint32_t i = 0U; i < 10U; ++i) {
    state = TableScroll::move(state, 0.25, HUGE_LOG);
  }
  REQUIRE(state.position.row == 60'000'002U);
  REQUIRE(state.position.offset == Catch::Approx(0.5));
}

TEST_CASE("Scrolling stops at both ends") {
  REQUIRE(TableScroll::move(at(3U), -100.0, HUGE_LOG).position.row == 0U);
  const ScrollState bottom = TableScroll::move(at(0U), 1e12, HUGE_LOG);
  REQUIRE(TableScroll::isAtEnd(bottom.position, HUGE_LOG));
}

TEST_CASE("The rows in view include those partly in view") {
  const RowRange seen = TableScroll::visible({10U, 0.75}, {1000U, 4.0});
  REQUIRE(seen.first == 10U);
  REQUIRE(seen.count == 5U);
  const RowRange whole = TableScroll::visible({10U, 0.0}, {1000U, 4.0});
  REQUIRE(whole.count == 4U);
}

TEST_CASE("With fewer rows than fit there is nothing to scroll") {
  constexpr TableExtent FEW{5U, 40.0};
  REQUIRE(!TableScroll::canScroll(FEW));
  REQUIRE(!TableScroll::thumb({}, FEW, TRACK).has_value());
  const ScrollState moved = TableScroll::move({}, 10.0, FEW);
  REQUIRE(moved.position.row == 0U);
  REQUIRE(TableScroll::visible(moved.position, FEW).count == 5U);
  // Scrolling here must not start following the rows still loading.
  REQUIRE(!moved.following);
  REQUIRE(TableScroll::move({{}, true}, -1.0, FEW).following);
}

TEST_CASE("An empty or collapsed table has no rows in view") {
  REQUIRE(TableScroll::visible({}, {0U, 40.0}).count == 0U);
  REQUIRE(TableScroll::visible({}, {100U, 0.0}).count == 0U);
  REQUIRE(!TableScroll::thumb({}, {100U, 0.0}, TRACK).has_value());
}

TEST_CASE("Rows added below do not move a view that is not following") {
  const ScrollState state = at(100U);
  const ScrollState after = TableScroll::settle(state, {5000U, 40.0});
  REQUIRE(after.position.row == 100U);
  REQUIRE(!after.following);
}

TEST_CASE("Reaching the end follows it, and scrolling up stops") {
  constexpr TableExtent BEFORE{1000U, 40.0};
  constexpr TableExtent AFTER{2000U, 40.0};

  ScrollState state = TableScroll::moveTo({}, TableScroll::end(BEFORE), BEFORE);
  REQUIRE(state.following);
  state = TableScroll::settle(state, AFTER);
  REQUIRE(state.position.row == 1960U);

  state = TableScroll::move(state, -3.0, AFTER);
  REQUIRE(!state.following);
  REQUIRE(state.position.row == 1957U);

  state = TableScroll::move(state, 3.0, AFTER);
  REQUIRE(state.following);
}

TEST_CASE("Scrolling up while following starts from the end shown") {
  // Rows were added since the position was last settled.
  const ScrollState stale{{960U, 0.0}, true};
  const ScrollState moved = TableScroll::move(stale, -1.0, {2000U, 40.0});
  REQUIRE(moved.position.row == 1959U);
  REQUIRE(!moved.following);
}

TEST_CASE("A view past the last row is brought back") {
  const ScrollState state = TableScroll::settle(at(5000U), {100U, 40.0});
  REQUIRE(state.position.row == 60U);
}

TEST_CASE("Revealing a row moves as little as needed") {
  constexpr TableExtent EXTENT{1000U, 10.5};
  const ScrollState start = at(100U);
  REQUIRE(TableScroll::reveal(start, 105U, EXTENT).position.row == 100U);
  REQUIRE(TableScroll::reveal(start, 50U, EXTENT).position.row == 50U);

  const ScrollState below = TableScroll::reveal(start, 120U, EXTENT);
  REQUIRE(below.position.row == 110U);
  REQUIRE(below.position.offset == Catch::Approx(0.5));
}

TEST_CASE("A jump puts a row out of view in the middle") {
  constexpr TableExtent EXTENT{1000U, 11.0};
  const ScrollState jumped = TableScroll::jump(at(0U), 500U, EXTENT);
  REQUIRE(jumped.position.row == 495U);
  REQUIRE(jumped.position.offset == 0.0);

  REQUIRE(TableScroll::jump(at(0U), 0U, {1000U, 11.0}).position.row == 0U);
  REQUIRE(TableScroll::jump(at(500U), 2U, EXTENT).position.row == 0U);
}

TEST_CASE("A jump to a row in view does not move, and stops following") {
  constexpr TableExtent EXTENT{1000U, 11.0};
  REQUIRE(TableScroll::jump(at(100U), 109U, EXTENT).position.row == 100U);

  const ScrollState atEnd =
      TableScroll::jump({{989U, 0.0}, true}, 995U, EXTENT);
  REQUIRE(atEnd.position.row == 989U);
  REQUIRE(!atEnd.following);
  // A row past the last is taken as the last.
  REQUIRE(TableScroll::jump(at(0U), 5000U, EXTENT).position.row == 989U);
  REQUIRE(TableScroll::jump(at(0U), 5U, {0U, 11.0}).position.row == 0U);
}

TEST_CASE("The thumb covers the whole track from the first row to the last") {
  const ScrollThumb top = got(TableScroll::thumb({}, HUGE_LOG, TRACK));
  REQUIRE(top.top == 0.0);
  // Never too small to grab.
  REQUIRE(top.height == TRACK.minimumThumb);

  const ScrollThumb bottom =
      got(TableScroll::thumb(TableScroll::end(HUGE_LOG), HUGE_LOG, TRACK));
  REQUIRE(bottom.top + bottom.height == Catch::Approx(TRACK.length));
}

TEST_CASE("The thumb shows how much of a short log is in view") {
  const ScrollThumb half = got(TableScroll::thumb({}, {80U, 40.0}, TRACK));
  REQUIRE(half.height == Catch::Approx(500.0));
}

TEST_CASE("Dragging reaches the first and the last of 75 million rows") {
  REQUIRE(TableScroll::atThumb(0.0, HUGE_LOG, TRACK).row == 0U);
  REQUIRE(TableScroll::atThumb(-50.0, HUGE_LOG, TRACK).row == 0U);

  const double travel = TRACK.length - TRACK.minimumThumb;
  const ScrollPosition last = TableScroll::atThumb(travel, HUGE_LOG, TRACK);
  REQUIRE(TableScroll::isAtEnd(last, HUGE_LOG));

  const ScrollPosition middle =
      TableScroll::atThumb(travel / 2.0, HUGE_LOG, TRACK);
  REQUIRE(middle.row == (HUGE_COUNT - 41U) / 2U);
}

TEST_CASE("A track shorter than the thumb does not break the arithmetic") {
  constexpr ScrollTrack SHORT{10.0, 20.0};
  const ScrollThumb thumb =
      got(TableScroll::thumb({500U, 0.0}, {1000U, 40.0}, SHORT));
  REQUIRE(thumb.height == SHORT.length);
  REQUIRE(thumb.top == 0.0);
  REQUIRE(TableScroll::atThumb(5.0, {1000U, 40.0}, SHORT).row == 0U);
}

TEST_CASE("With tall rows, the end shows the last row at the bottom edge") {
  constexpr TableExtent EXTENT{100U, 10.0};
  // 4 for the last, 1 for the one before, and 5 of the 8 of row 97.
  const Heights heights({{99U, 4.0}, {97U, 8.0}});
  const ScrollPosition end = TableScroll::end(EXTENT, heights);
  CHECK(end.row == 97U);
  CHECK(end.offset == Catch::Approx(3.0 / 8.0));
  CHECK(TableScroll::visible(end, EXTENT, heights) == RowRange{97U, 3U});

  const Heights exact({{99U, 6.0}, {98U, 4.0}});
  CHECK(TableScroll::end(EXTENT, exact).row == 98U);
  CHECK(TableScroll::end(EXTENT, exact).offset == 0.0);
}

TEST_CASE("A few tall rows can be more than fit") {
  constexpr TableExtent FEW{5U, 10.0};
  CHECK_FALSE(TableScroll::canScroll(FEW));
  const Heights heights({{1U, 8.0}});
  CHECK(TableScroll::canScroll(FEW, heights));
  CHECK(TableScroll::move({}, 100.0, FEW, heights).following);
  CHECK(TableScroll::end(FEW, heights).row == 1U);
}

TEST_CASE("Moving down and back up over tall rows changes nothing") {
  constexpr TableExtent EXTENT{100U, 10.0};
  const Heights heights({{3U, 8.2}, {4U, 1.8}, {9U, 5.0}});
  ScrollState state = at(2U);
  for (uint32_t i = 0U; i < 40U; ++i) {
    state = TableScroll::move(state, 0.7, EXTENT, heights);
  }
  // 28 down: the rest of 1, 8.2 and 1.8, 4 more, 5, and 8 of one.
  CHECK(static_cast<double>(state.position.row) + state.position.offset ==
        Catch::Approx(18.0));
  for (uint32_t i = 0U; i < 40U; ++i) {
    state = TableScroll::move(state, -0.7, EXTENT, heights);
  }
  CHECK(static_cast<double>(state.position.row) + state.position.offset ==
        Catch::Approx(2.0));
}

TEST_CASE("A row is found by its height") {
  constexpr TableExtent EXTENT{6U, 10.0};
  const Heights heights({{1U, 4.0}});
  CHECK(TableScroll::rowAt({}, 0.5, EXTENT, heights) == 0U);
  CHECK(TableScroll::rowAt({}, 1.0, EXTENT, heights) == 1U);
  CHECK(TableScroll::rowAt({}, 4.9, EXTENT, heights) == 1U);
  CHECK(TableScroll::rowAt({}, 5.0, EXTENT, heights) == 2U);
  // From half of the tall row.
  CHECK(TableScroll::rowAt({1U, 0.5}, 2.1, EXTENT, heights) == 2U);
  CHECK(TableScroll::rowAt({}, 9.5, EXTENT, heights) == 6U);
  CHECK(TableScroll::rowAt({}, -3.0, EXTENT, heights) == 0U);
}

TEST_CASE("Revealing shows all of a tall row, or its top") {
  constexpr TableExtent EXTENT{100U, 10.0};
  const Heights heights({{20U, 6.0}, {40U, 15.0}});
  const ScrollState below = TableScroll::reveal(at(12U), 20U, EXTENT, heights);
  CHECK(below.position.row == 16U);
  CHECK(below.position.offset == 0.0);
  CHECK(TableScroll::isInView(below.position, 20U, EXTENT, heights));

  CHECK(TableScroll::reveal(at(35U), 40U, EXTENT, heights).position.row == 40U);
  CHECK(TableScroll::reveal(at(60U), 40U, EXTENT, heights).position.row == 40U);
}

TEST_CASE("A jump puts the middle of a tall row in the middle") {
  constexpr TableExtent EXTENT{100U, 10.0};
  const Heights heights({{50U, 4.0}, {49U, 2.0}, {70U, 12.0}});
  const ScrollState jumped = TableScroll::jump(at(0U), 50U, EXTENT, heights);
  CHECK(jumped.position.row == 48U);
  CHECK(jumped.position.offset == 0.0);
  CHECK(TableScroll::jump(at(0U), 70U, EXTENT, heights).position.row == 70U);
}

TEST_CASE("The thumb reaches the bottom of its track with tall rows") {
  constexpr TableExtent EXTENT{100U, 10.0};
  const Heights heights({{99U, 8.0}});
  const ScrollPosition end = TableScroll::end(EXTENT, heights);
  const ScrollThumb thumb = got(TableScroll::thumb(end, EXTENT, TRACK, end));
  CHECK(thumb.top + thumb.height == Catch::Approx(TRACK.length));
  const ScrollPosition last =
      TableScroll::atThumb(thumb.top, EXTENT, TRACK, end);
  CHECK(TableScroll::isAtEnd(last, EXTENT, heights));
}

}  // namespace
}  // namespace iv::ui
