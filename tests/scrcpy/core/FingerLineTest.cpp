#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "iv/scrcpy/core/FingerLine.h"

namespace iv::scrcpy {
namespace {

using Fingers = std::array<VideoPoint, FingerLine::FINGERS>;

constexpr VideoSize VIDEO{800U, 1600U};

}  // namespace

TEST_CASE(
    "FingerLine: a drag tells its direction after 1 in 100 of the video") {
  // The long side is 1600: 16 pixels.
  CHECK_FALSE(FingerLine::knowsDirection({400U, 400U}, {415U, 400U}, VIDEO));
  CHECK(FingerLine::knowsDirection({400U, 400U}, {416U, 400U}, VIDEO));
  CHECK(FingerLine::knowsDirection({400U, 400U}, {400U, 384U}, VIDEO));
  // A small video needs 1 pixel at least.
  CHECK_FALSE(FingerLine::knowsDirection({5U, 5U}, {5U, 5U}, {50U, 50U}));
  CHECK(FingerLine::knowsDirection({5U, 5U}, {6U, 5U}, {50U, 50U}));
}

TEST_CASE("FingerLine: the fingers are across the drag") {
  // Down or up: a row.
  CHECK(FingerLine::across({400U, 400U}, {400U, 500U}) ==
        VideoStep{FingerLine::SPACING, 0.0F});
  CHECK(FingerLine::across({400U, 400U}, {400U, 300U}) ==
        VideoStep{FingerLine::SPACING, 0.0F});
  // To a side: a column.
  CHECK(FingerLine::across({400U, 400U}, {500U, 400U}) ==
        VideoStep{0.0F, FingerLine::SPACING});
  CHECK(FingerLine::across({400U, 400U}, {300U, 400U}) ==
        VideoStep{0.0F, FingerLine::SPACING});
  // A slant: the other slant, as long as a step.
  const VideoStep slant = FingerLine::across({400U, 400U}, {500U, 500U});
  CHECK(slant.x == Catch::Approx(FingerLine::SPACING / 1.41421356F));
  CHECK(slant.y == Catch::Approx(-FingerLine::SPACING / 1.41421356F));
  // No drag: a row.
  CHECK(FingerLine::across({400U, 400U}, {400U, 400U}) ==
        VideoStep{FingerLine::SPACING, 0.0F});
}

TEST_CASE("FingerLine: a line that fits is not moved") {
  CHECK(FingerLine::fit({400U, 800U}, {100.0F, 0.0F}, VIDEO) == VideoStep{});
  CHECK(FingerLine::fingers({400U, 800U}, {100.0F, 0.0F}, {}, VIDEO) ==
        Fingers{{{300U, 800U}, {400U, 800U}, {500U, 800U}}});
  CHECK(FingerLine::fingers({400U, 800U}, {0.0F, 100.0F}, {}, VIDEO) ==
        Fingers{{{400U, 700U}, {400U, 800U}, {400U, 900U}}});
}

TEST_CASE("FingerLine: a line at an edge moves inside, all of it") {
  const VideoStep row{100.0F, 0.0F};
  const VideoStep left = FingerLine::fit({30U, 800U}, row, VIDEO);
  CHECK(left == VideoStep{70.0F, 0.0F});
  CHECK(FingerLine::fingers({30U, 800U}, row, left, VIDEO) ==
        Fingers{{{0U, 800U}, {100U, 800U}, {200U, 800U}}});
  const VideoStep right = FingerLine::fit({790U, 800U}, row, VIDEO);
  CHECK(FingerLine::fingers({790U, 800U}, row, right, VIDEO) ==
        Fingers{{{599U, 800U}, {699U, 800U}, {799U, 800U}}});
  const VideoStep column{0.0F, 100.0F};
  const VideoStep top = FingerLine::fit({400U, 10U}, column, VIDEO);
  CHECK(FingerLine::fingers({400U, 10U}, column, top, VIDEO) ==
        Fingers{{{400U, 0U}, {400U, 100U}, {400U, 200U}}});
}

TEST_CASE("FingerLine: a line longer than the video goes to its middle") {
  const VideoSize narrow{101U, 1600U};
  const VideoStep row{100.0F, 0.0F};
  const VideoStep shift = FingerLine::fit({90U, 800U}, row, narrow);
  CHECK(shift.x == Catch::Approx(-40.0F));
  // The outer fingers are kept at the edges.
  CHECK(FingerLine::fingers({90U, 800U}, row, shift, narrow) ==
        Fingers{{{0U, 800U}, {50U, 800U}, {100U, 800U}}});
}

TEST_CASE("FingerLine: the moved line follows the mouse, kept inside") {
  const VideoStep row{100.0F, 0.0F};
  const VideoStep shift{70.0F, 0.0F};  // from a press at x 30
  // Later in the drag, past the bottom edge and further left.
  CHECK(FingerLine::fingers({0U, 1700U}, row, shift, VIDEO) ==
        Fingers{{{0U, 1599U}, {70U, 1599U}, {170U, 1599U}}});
}

}  // namespace iv::scrcpy
