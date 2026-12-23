#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <vector>

#include "iv/plugin/core/CardFlow.h"

namespace iv::plugin {
namespace {

using Catch::Approx;

constexpr ColumnRule RULE{.least = 282.0F, .gap = 8.0F};

uint32_t countFor(const float i_width) {
  return CardFlow::columnsFor(i_width, RULE).count;
}

}  // namespace

TEST_CASE("CardFlow: one column until two of the least width fit") {
  CHECK(countFor(100.0F) == 1U);
  CHECK(countFor(284.0F) == 1U);
  CHECK(countFor(571.0F) == 1U);
  CHECK(countFor(572.0F) == 2U);
  CHECK(countFor(861.0F) == 2U);
  CHECK(countFor(862.0F) == 3U);
  CHECK(countFor(0.0F) == 1U);
}

TEST_CASE("CardFlow: the columns share the width, less the gaps") {
  CHECK(CardFlow::columnsFor(284.0F, RULE).width == Approx(284.0F));
  CHECK(CardFlow::columnsFor(572.0F, RULE).width == Approx(282.0F));
  CHECK(CardFlow::columnsFor(924.0F, RULE).width ==
        Approx(302.666F).margin(0.01));
  CHECK(CardFlow::columnsFor(924.0F, RULE).gap == Approx(8.0F));
  // One column narrower than the least, as a narrow window has.
  CHECK(CardFlow::columnsFor(100.0F, RULE).width == Approx(100.0F));
  CHECK(CardFlow::columnsFor(-4.0F, RULE).width == Approx(0.0F));
}

TEST_CASE("CardFlow: no rule is one column") {
  const Columns columns = CardFlow::columnsFor(500.0F, {});
  CHECK(columns.count == 1U);
  CHECK(columns.width == Approx(500.0F));
}

TEST_CASE("CardFlow: each card goes to the shortest column") {
  const std::vector<float> heights{400.0F, 100.0F, 120.0F, 50.0F, 60.0F};
  const Flowed flowed = CardFlow::flow(heights, {3U, 300.0F, 8.0F});
  REQUIRE(flowed.at.size() == 5U);
  // The first three fill the three columns.
  CHECK(flowed.at[0].x == Approx(0.0F));
  CHECK(flowed.at[0].y == Approx(0.0F));
  CHECK(flowed.at[1].x == Approx(308.0F));
  CHECK(flowed.at[2].x == Approx(616.0F));
  // The second column (108) is shorter than the third (128).
  CHECK(flowed.at[3].x == Approx(308.0F));
  CHECK(flowed.at[3].y == Approx(108.0F));
  // Now the third (128) is shorter than the second (166).
  CHECK(flowed.at[4].x == Approx(616.0F));
  CHECK(flowed.at[4].y == Approx(128.0F));
  CHECK(flowed.height == Approx(400.0F));
}

TEST_CASE("CardFlow: of two equally short columns, the left one") {
  const std::vector<float> heights{100.0F, 100.0F, 30.0F};
  const Flowed flowed = CardFlow::flow(heights, {2U, 200.0F, 8.0F});
  REQUIRE(flowed.at.size() == 3U);
  CHECK(flowed.at[2].x == Approx(0.0F));
  CHECK(flowed.at[2].y == Approx(108.0F));
  CHECK(flowed.height == Approx(138.0F));
}

TEST_CASE("CardFlow: one column puts the cards under each other") {
  const std::vector<float> heights{10.0F, 20.0F, 30.0F};
  const Flowed flowed = CardFlow::flow(heights, {1U, 284.0F, 8.0F});
  REQUIRE(flowed.at.size() == 3U);
  CHECK(flowed.at[1].y == Approx(18.0F));
  CHECK(flowed.at[2].y == Approx(46.0F));
  CHECK(flowed.height == Approx(76.0F));
}

TEST_CASE("CardFlow: no cards") {
  const Flowed flowed = CardFlow::flow({}, {3U, 300.0F, 8.0F});
  CHECK(flowed.at.empty());
  CHECK(flowed.height == Approx(0.0F));
}

}  // namespace iv::plugin
