#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "iv/scrcpy/core/Letterbox.h"

namespace iv::scrcpy {

TEST_CASE("Letterbox: a picture that is taller than the area has side bars") {
  // 800x1600 in 1000x800: scaled to 400x800, in the middle.
  const Rect picture =
      Letterbox::fit({0.0F, 0.0F, 1000.0F, 800.0F}, {800U, 1600U});
  CHECK(picture.x == Catch::Approx(300.0F));
  CHECK(picture.y == Catch::Approx(0.0F));
  CHECK(picture.width == Catch::Approx(400.0F));
  CHECK(picture.height == Catch::Approx(800.0F));
}

TEST_CASE("Letterbox: a picture that is wider than the area has bars above") {
  const Rect picture =
      Letterbox::fit({10.0F, 20.0F, 800.0F, 800.0F}, {1600U, 800U});
  CHECK(picture.x == Catch::Approx(10.0F));
  CHECK(picture.y == Catch::Approx(220.0F));
  CHECK(picture.width == Catch::Approx(800.0F));
  CHECK(picture.height == Catch::Approx(400.0F));
}

TEST_CASE("Letterbox: no video or no area gives an empty rectangle") {
  CHECK(Letterbox::fit({0.0F, 0.0F, 100.0F, 100.0F}, {0U, 0U}).width == 0.0F);
  CHECK(Letterbox::fit({0.0F, 0.0F, 0.0F, 100.0F}, {10U, 10U}).width == 0.0F);
}

TEST_CASE("Letterbox: a point on the picture is a pixel of the video") {
  const Rect area{0.0F, 0.0F, 1000.0F, 800.0F};  // the picture is 300..700
  const VideoSize video{800U, 1600U};
  CHECK(Letterbox::toVideo({300.0F, 0.0F}, area, video) == VideoPoint{0U, 0U});
  CHECK(Letterbox::toVideo({500.0F, 400.0F}, area, video) ==
        VideoPoint{400U, 800U});
  CHECK(Letterbox::toVideo({699.9F, 799.9F}, area, video) ==
        VideoPoint{799U, 1599U});
}

TEST_CASE("Letterbox: a point on a bar is nothing") {
  const Rect area{0.0F, 0.0F, 1000.0F, 800.0F};
  const VideoSize video{800U, 1600U};
  CHECK_FALSE(Letterbox::toVideo({299.0F, 400.0F}, area, video).has_value());
  CHECK_FALSE(Letterbox::toVideo({700.0F, 400.0F}, area, video).has_value());
  CHECK_FALSE(Letterbox::toVideo({500.0F, -1.0F}, area, video).has_value());
  CHECK_FALSE(Letterbox::toVideo({500.0F, 800.0F}, area, video).has_value());
  CHECK_FALSE(Letterbox::toVideo({1.0F, 1.0F}, area, {0U, 0U}).has_value());
}

TEST_CASE("Letterbox: a drag past each edge goes on at that edge") {
  const Rect area{0.0F, 0.0F, 1000.0F, 800.0F};
  const VideoSize video{800U, 1600U};
  CHECK(Letterbox::clampToVideo({-50.0F, 400.0F}, area, video) ==
        VideoPoint{0U, 800U});
  CHECK(Letterbox::clampToVideo({5000.0F, 400.0F}, area, video) ==
        VideoPoint{799U, 800U});
  CHECK(Letterbox::clampToVideo({500.0F, -30.0F}, area, video) ==
        VideoPoint{400U, 0U});
  CHECK(Letterbox::clampToVideo({500.0F, 9000.0F}, area, video) ==
        VideoPoint{400U, 1599U});
  CHECK(Letterbox::clampToVideo({-1.0F, -1.0F}, area, video) ==
        VideoPoint{0U, 0U});
  CHECK(Letterbox::clampToVideo({9000.0F, 9000.0F}, area, video) ==
        VideoPoint{799U, 1599U});
  CHECK(Letterbox::clampToVideo({1.0F, 1.0F}, area, {0U, 0U}) ==
        VideoPoint{0U, 0U});
}

TEST_CASE("Letterbox: the alignment puts the picture across its area") {
  // 800x1600 in 1000x800: 400x800, with 600 free across.
  const Rect area{10.0F, 20.0F, 1000.0F, 800.0F};
  const VideoSize video{800U, 1600U};
  const Rect left = Letterbox::fit(area, video, ALIGN_LEFT);
  const Rect center = Letterbox::fit(area, video, ALIGN_CENTER);
  const Rect right = Letterbox::fit(area, video, ALIGN_RIGHT);
  CHECK(left.x == Catch::Approx(10.0F));
  CHECK(center.x == Catch::Approx(310.0F));
  CHECK(right.x == Catch::Approx(610.0F));
  for (const Rect& picture : {left, center, right}) {
    CHECK(picture.y == Catch::Approx(20.0F));
    CHECK(picture.width == Catch::Approx(400.0F));
    CHECK(picture.height == Catch::Approx(800.0F));
  }
  // No alignment given: the middle, as before.
  CHECK(Letterbox::fit(area, video).x == Catch::Approx(310.0F));
}

TEST_CASE("Letterbox: the alignment does not move a picture as wide as it") {
  // 1600x800 in 800x800: bars above and under only.
  const Rect area{10.0F, 20.0F, 800.0F, 800.0F};
  const VideoSize video{1600U, 800U};
  for (const Align align : {ALIGN_LEFT, ALIGN_CENTER, ALIGN_RIGHT}) {
    const Rect picture = Letterbox::fit(area, video, align);
    CHECK(picture.x == Catch::Approx(10.0F));
    CHECK(picture.y == Catch::Approx(220.0F));
  }
}

TEST_CASE("Letterbox: the points follow the alignment") {
  const Rect area{0.0F, 0.0F, 1000.0F, 800.0F};  // at the right: 600..1000
  const VideoSize video{800U, 1600U};
  CHECK(Letterbox::toVideo({600.0F, 0.0F}, area, video, ALIGN_RIGHT) ==
        VideoPoint{0U, 0U});
  CHECK(Letterbox::toVideo({999.9F, 799.9F}, area, video, ALIGN_RIGHT) ==
        VideoPoint{799U, 1599U});
  // The middle's picture is on the bar now.
  CHECK_FALSE(Letterbox::toVideo({500.0F, 400.0F}, area, video, ALIGN_RIGHT)
                  .has_value());
  CHECK(Letterbox::clampToVideo({300.0F, 400.0F}, area, video, ALIGN_RIGHT) ==
        VideoPoint{0U, 800U});
  // At the left: 0..400.
  CHECK(Letterbox::toVideo({0.0F, 0.0F}, area, video, ALIGN_LEFT) ==
        VideoPoint{0U, 0U});
  CHECK(Letterbox::clampToVideo({700.0F, 400.0F}, area, video, ALIGN_LEFT) ==
        VideoPoint{799U, 800U});
}

TEST_CASE("Letterbox: a point moves across a rotation") {
  // Portrait to landscape: the same relative place in the new picture.
  CHECK(Letterbox::scale({400U, 800U}, {800U, 1600U}, {1600U, 800U}) ==
        VideoPoint{800U, 400U});
  CHECK(Letterbox::scale({0U, 0U}, {800U, 1600U}, {1600U, 800U}) ==
        VideoPoint{0U, 0U});
  // The last pixel stays inside the new picture.
  CHECK(Letterbox::scale({799U, 1599U}, {800U, 1600U}, {1600U, 800U}) ==
        VideoPoint{1598U, 799U});
  CHECK(Letterbox::scale({5U, 5U}, {0U, 0U}, {10U, 10U}) == VideoPoint{0U, 0U});
}

}  // namespace iv::scrcpy
