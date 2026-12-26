#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "iv/plugin/core/Layout.h"
#include "iv/plugin/core/SliderGeometry.h"

namespace iv::plugin {
namespace {

using Catch::Approx;

}  // namespace

TEST_CASE("SliderGeometry: min must be less than max") {
  CHECK_FALSE(SliderGeometry::check(0.0, 10.0, 1.0).has_value());
  CHECK(SliderGeometry::check(10.0, 10.0, 1.0).has_value());
  CHECK(SliderGeometry::check(10.0, 0.0, 1.0).has_value());
  CHECK(SliderGeometry::check(-5.0, 5.0, 1.0) == std::nullopt);
}

TEST_CASE("SliderGeometry: step is more than 0 and at most max - min") {
  CHECK(SliderGeometry::check(0.0, 10.0, 0.0).has_value());
  CHECK(SliderGeometry::check(0.0, 10.0, -1.0).has_value());
  CHECK_FALSE(SliderGeometry::check(0.0, 10.0, 10.0).has_value());
  CHECK(SliderGeometry::check(0.0, 10.0, 10.5).has_value());
  // A sum that is a little off does not refuse the whole range as a step.
  CHECK_FALSE(SliderGeometry::check(0.4, 0.7, 0.7 - 0.4).has_value());
  CHECK_FALSE(SliderGeometry::check(0.1, 0.4, 0.3).has_value());
}

TEST_CASE("SliderGeometry: numbers that are not numbers are refused") {
  const double nan = std::numeric_limits<double>::quiet_NaN();
  const double inf = std::numeric_limits<double>::infinity();
  CHECK(SliderGeometry::check(nan, 1.0, 0.1).has_value());
  CHECK(SliderGeometry::check(0.0, inf, 0.1).has_value());
  CHECK(SliderGeometry::check(0.0, 1.0, nan).has_value());
  CHECK(SliderGeometry::check(0.0, 1e12, 1.0).has_value());
}

TEST_CASE("SliderGeometry: whole numbers make a whole slider") {
  const Slider whole = SliderGeometry::make(0.0, 100.0, 5.0);
  CHECK(whole.whole);
  CHECK(whole.decimals == 0U);
  CHECK(whole.value == 0.0);
  CHECK(SliderGeometry::make(-10.0, 10.0, 1.0).whole);
  CHECK_FALSE(SliderGeometry::make(0.0, 1.0, 0.1).whole);
  CHECK_FALSE(SliderGeometry::make(0.5, 10.0, 1.0).whole);
  CHECK_FALSE(SliderGeometry::make(0.0, 10.5, 1.0).whole);
}

TEST_CASE("SliderGeometry: the digits come from min, max and step") {
  CHECK(SliderGeometry::make(0.0, 1.0, 0.1).decimals == 1U);
  CHECK(SliderGeometry::make(0.0, 1.0, 0.05).decimals == 2U);
  CHECK(SliderGeometry::make(0.0, 1.0, 0.25).decimals == 2U);
  CHECK(SliderGeometry::make(0.125, 2.0, 0.5).decimals == 3U);
  // A float that is a whole step shows one digit: the user wrote a float.
  CHECK(SliderGeometry::make(0.0, 1.5, 0.5).decimals == 1U);
  // A step that has no end stops at 4.
  CHECK(SliderGeometry::make(0.0, 1.0, 1.0 / 3.0).decimals == 4U);
}

TEST_CASE("SliderGeometry: text of whole and not whole values") {
  const Slider whole = SliderGeometry::make(0.0, 100.0, 5.0);
  CHECK(SliderGeometry::text(whole, 35.0) == "35");
  CHECK(SliderGeometry::text(whole, -0.0) == "0");
  const Slider cents = SliderGeometry::make(0.0, 1.0, 0.05);
  CHECK(SliderGeometry::text(cents, 0.35) == "0.35");
  CHECK(SliderGeometry::text(cents, 1.0) == "1.00");
  CHECK(SliderGeometry::text(cents, -0.0) == "0.00");
  const Slider tenths = SliderGeometry::make(-1.0, 1.0, 0.1);
  CHECK(SliderGeometry::text(tenths, -0.5) == "-0.5");
}

TEST_CASE("SliderGeometry: snap keeps a value in range, on a step") {
  const Slider slider = SliderGeometry::make(0.0, 100.0, 5.0);
  CHECK(SliderGeometry::snap(slider, 37.0) == 35.0);
  CHECK(SliderGeometry::snap(slider, 38.0) == 40.0);
  CHECK(SliderGeometry::snap(slider, -20.0) == 0.0);
  CHECK(SliderGeometry::snap(slider, 500.0) == 100.0);
  CHECK(SliderGeometry::snap(slider,
                             std::numeric_limits<double>::quiet_NaN()) == 0.0);
}

TEST_CASE("SliderGeometry: the steps start at min") {
  const Slider slider =
      SliderGeometry::make(3.0, 20.0, 4.0);  // 3 7 11 15 19 20
  CHECK(SliderGeometry::snap(slider, 8.0) == 7.0);
  CHECK(SliderGeometry::snap(slider, 9.1) == 11.0);
}

TEST_CASE("SliderGeometry: max is a value when the last step falls short") {
  const Slider slider = SliderGeometry::make(0.0, 10.0, 4.0);  // 0 4 8 10
  CHECK(SliderGeometry::snap(slider, 8.9) == 8.0);
  CHECK(SliderGeometry::snap(slider, 9.1) == 10.0);
  CHECK(SliderGeometry::snap(slider, 10.0) == 10.0);
  CHECK(SliderGeometry::stepped(slider, 8.0, 1) == 10.0);
  CHECK(SliderGeometry::stepped(slider, 10.0, 1) == 10.0);
  CHECK(SliderGeometry::stepped(slider, 10.0, -1) == 8.0);
  CHECK(SliderGeometry::stepped(slider, 4.0, -1) == 0.0);
}

TEST_CASE("SliderGeometry: floats do not drift") {
  const Slider slider = SliderGeometry::make(0.0, 1.0, 0.1);
  double value = 0.0;
  for (int32_t index = 0; index < 3; ++index) {
    value = SliderGeometry::stepped(slider, value, 1);
  }
  CHECK(value == 0.3);  // not 0.30000000000000004
  CHECK(SliderGeometry::text(slider, value) == "0.3");
  for (int32_t index = 0; index < 20; ++index) {
    value = SliderGeometry::stepped(slider, value, 1);
  }
  CHECK(value == 1.0);
  CHECK(SliderGeometry::snap(slider, 0.7) == 0.7);
}

TEST_CASE("SliderGeometry: stepped stops at both ends") {
  const Slider slider = SliderGeometry::make(0.0, 10.0, 1.0);
  CHECK(SliderGeometry::stepped(slider, 0.0, -1) == 0.0);
  CHECK(SliderGeometry::stepped(slider, 0.0, 1) == 1.0);
  CHECK(SliderGeometry::stepped(slider, 10.0, 1) == 10.0);
  CHECK(SliderGeometry::stepped(slider, 10.0, -1) == 9.0);
  // From a value between steps, to the step in that direction.
  CHECK(SliderGeometry::stepped(slider, 3.4, 1) == 4.0);
  CHECK(SliderGeometry::stepped(slider, 3.4, -1) == 3.0);
}

TEST_CASE("SliderGeometry: a step as long as the range has two values") {
  const Slider slider = SliderGeometry::make(0.0, 10.0, 10.0);
  CHECK(SliderGeometry::snap(slider, 4.0) == 0.0);
  CHECK(SliderGeometry::snap(slider, 6.0) == 10.0);
  CHECK(SliderGeometry::stepped(slider, 0.0, 1) == 10.0);
  CHECK(SliderGeometry::stepped(slider, 10.0, -1) == 0.0);
}

TEST_CASE("SliderGeometry: a fraction is a value, and back") {
  const Slider slider = SliderGeometry::make(-50.0, 50.0, 1.0);
  CHECK(SliderGeometry::valueAt(slider, 0.0) == -50.0);
  CHECK(SliderGeometry::valueAt(slider, 0.5) == 0.0);
  CHECK(SliderGeometry::valueAt(slider, 1.0) == 50.0);
  CHECK(SliderGeometry::valueAt(slider, 1.7) == 50.0);
  CHECK(SliderGeometry::valueAt(slider, -3.0) == -50.0);
  CHECK(SliderGeometry::valueAt(slider, 0.753) == 25.0);
  CHECK(SliderGeometry::fractionOf(slider, 25.0) == Approx(0.75));
  CHECK(SliderGeometry::fractionOf(slider, 99.0) == 1.0);
}

TEST_CASE("SliderGeometry: the parts of a slider") {
  const Rect rect{10.0F, 100.0F, 268.0F, SLIDER_HEIGHT};
  const SliderParts parts = SliderGeometry::partsOf(rect);
  // The value is the first line. The buttons are the last, at both ends.
  CHECK(parts.value.y == Approx(100.0F));
  CHECK(parts.less.x == Approx(10.0F));
  CHECK(parts.more.x + parts.more.width == Approx(278.0F));
  CHECK(parts.less.y == Approx(100.0F + SLIDER_HEIGHT - SLIDER_ROW_HEIGHT));
  CHECK(parts.less.height == Approx(SLIDER_ROW_HEIGHT));
  CHECK(parts.value.y + parts.value.height <= parts.less.y);
  // The track is between the buttons, with a gap.
  CHECK(parts.track.x == Approx(parts.less.x + parts.less.width + SLIDER_GAP));
  CHECK(parts.track.x + parts.track.width == Approx(parts.more.x - SLIDER_GAP));
  // The thumb stays in the track.
  CHECK(parts.first == Approx(parts.track.x + SLIDER_THUMB_RADIUS));
  CHECK(parts.last ==
        Approx(parts.track.x + parts.track.width - SLIDER_THUMB_RADIUS));
  CHECK(SliderGeometry::thumbX(parts, 0.0) == Approx(parts.first));
  CHECK(SliderGeometry::thumbX(parts, 1.0) == Approx(parts.last));
}

TEST_CASE("SliderGeometry: the thumb follows the mouse in the track") {
  const SliderParts parts =
      SliderGeometry::partsOf({0.0F, 0.0F, 268.0F, SLIDER_HEIGHT});
  CHECK(SliderGeometry::fractionAtX(parts, parts.first) == 0.0);
  CHECK(SliderGeometry::fractionAtX(parts, parts.last) == 1.0);
  CHECK(SliderGeometry::fractionAtX(parts, parts.first - 50.0F) == 0.0);
  CHECK(SliderGeometry::fractionAtX(parts, parts.last + 50.0F) == 1.0);
  CHECK(SliderGeometry::fractionAtX(parts, (parts.first + parts.last) / 2.0F) ==
        Approx(0.5));
}

TEST_CASE("SliderGeometry: a very narrow slider does not divide by zero") {
  const SliderParts parts =
      SliderGeometry::partsOf({0.0F, 0.0F, 40.0F, SLIDER_HEIGHT});
  CHECK(parts.track.width >= 0.0F);
  CHECK(SliderGeometry::fractionAtX(parts, 20.0F) >= 0.0);
}

TEST_CASE("Layout: a slider is as wide as its cell, and has its own height") {
  const auto slider = std::make_shared<Component>();
  slider->node = SliderGeometry::make(0.0, 1.0, 0.1);
  CHECK(Layout::heightOf(*slider, 200.0F) == Approx(SLIDER_HEIGHT));
  const Arranged arranged = Layout::arrange(*slider, {0.0F, 0.0F}, 200.0F);
  REQUIRE(arranged.items.size() == 1U);
  CHECK(arranged.items[0].rect.width == Approx(200.0F));
}

}  // namespace iv::plugin
