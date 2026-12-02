#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "iv/ui/TableWheel.h"

namespace iv::ui {
namespace {

TEST_CASE("A notch of a mouse wheel scrolls three rows") {
  WheelState state;
  REQUIRE(TableWheel::rows({-1.0F, 10.0}, state) == Catch::Approx(3.0));
  REQUIRE(TableWheel::rows({1.0F, 10.01}, state) == Catch::Approx(-3.0));
}

TEST_CASE("A trackpad follows the fingers") {
  WheelState state;
  // 2 units of finger movement is a tenth of a row of 20.
  REQUIRE(TableWheel::rows({-0.2F, 10.0}, state) == Catch::Approx(0.1));
}

TEST_CASE("A whole value within a trackpad gesture is not taken for a notch") {
  WheelState state;
  TableWheel::rows({-0.3F, 10.0}, state);
  REQUIRE(TableWheel::rows({-4.0F, 10.1}, state) == Catch::Approx(2.0));
  // The gesture goes on for as long as movements keep coming.
  REQUIRE(TableWheel::rows({-4.0F, 10.35}, state) == Catch::Approx(2.0));
  // After a pause it is a wheel's again.
  REQUIRE(TableWheel::rows({-1.0F, 11.0}, state) == Catch::Approx(3.0));
}

}  // namespace
}  // namespace iv::ui
