#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "iv/platform/BrowserOverlay.h"
#include "iv/platform/BrowserVideo.h"

// In FakeVideo.js.
extern "C" {
void ivTestAddVideo();
void ivTestRemoveVideo();
void ivTestSetPixelRatio(double i_ratio);
int32_t ivTestOverlayLog(char* o_target, int32_t i_size);
int32_t ivTestOverlayStyle(char* o_target, int32_t i_size);
int32_t ivTestOverlayCanvases(char* o_target, int32_t i_size);
}

namespace iv::platform {
namespace {

constexpr size_t TEXT_SIZE = 4096U;
// IM_COL32(255, 0, 0, 255): red in the low byte.
constexpr double RED = 4278190335.0;

std::string textOf(int32_t (*const i_read)(char*, int32_t)) {
  std::array<char, TEXT_SIZE> text{};
  i_read(text.data(), static_cast<int32_t>(text.size()));
  return text.data();
}

struct Fake {
  Fake() { ivTestAddVideo(); }
  ~Fake() { ivTestRemoveVideo(); }
  Fake(const Fake&) = delete;
  Fake& operator=(const Fake&) = delete;
};

// A picture of 200 x 100 UI units, and a red line in it, 2 wide.
const std::vector<double>& line() {
  static const std::vector<double> picture = {200.0, 100.0, 0.0, 10.0, 20.0,
                                              30.0,  40.0,  RED, 2.0};
  return picture;
}

// The page's canvas is 800 x 400 CSS pixels for a display of 400 x 200 UI
// units: 2 CSS pixels to a unit.
void place(BrowserVideo& o_video, const std::vector<VideoHole>& i_holes = {}) {
  o_video.place(100.0F, 50.0F, 200.0F, 100.0F, 400.0F, 200.0F, i_holes);
}

}  // namespace

TEST_CASE("BrowserOverlay has the place of the video, at the device's pixels") {
  const Fake fake;
  ivTestSetPixelRatio(2.0);
  BrowserVideo video;
  place(video);

  BrowserOverlay::draw(video, line(), {});

  CHECK(textOf(ivTestOverlayStyle) ==
        "iv-overlay-1 block fixed none 210px 120px 400px 200px 800x400 -");
}

TEST_CASE("BrowserOverlay draws the commands in UI units") {
  const Fake fake;
  BrowserVideo video;
  place(video);

  BrowserOverlay::draw(video, line(), {});

  // 400 pixels for 200 units: a scale of 2.
  CHECK(textOf(ivTestOverlayLog) ==
        "transform 1 0 0 1 0 0|clear 0 0 400 200|transform 2 0 0 2 0 0|"
        "move 10 20|line 30 40|stroke rgba(255, 0, 0, 1) 2");
}

TEST_CASE("BrowserOverlay draws text, rectangles, circles and tags") {
  const Fake fake;
  BrowserVideo video;
  place(video);
  const std::vector<double> numbers = {
      200.0, 100.0,
      // RECT: a fill, no stroke, a radius of 3.
      1.0, 1.0, 2.0, 30.0, 40.0, RED, -1.0, 1.0, 3.0,
      // CIRCLE: a stroke only.
      2.0, 50.0, 60.0, 5.0, -1.0, RED, 1.5,
      // TEXT: size 14, strong.
      3.0, 7.0, 8.0, 14.0, 1.0, RED, 0.0,
      // TAG: right 100, top 10, height 18, padding 6, radius 2, size 12.
      4.0, 100.0, 10.0, 18.0, 6.0, 2.0, 12.0, 1.0, RED, RED, RED, 1.0};
  const std::vector<std::string> texts = {"a\nb", "12 x 34"};

  BrowserOverlay::draw(video, numbers, texts);

  const std::string log = textOf(ivTestOverlayLog);
  CHECK(log.find("round 1 2 30 40 3|fill rgba(255, 0, 0, 1)|arc 50 60 5|"
                 "stroke rgba(255, 0, 0, 1) 1.5|") != std::string::npos);
  // Each line of the text under the one before.
  CHECK(log.find("text a 7 8 600 14px sans-serif top|"
                 "text b 7 22 600 14px sans-serif top|") != std::string::npos);
  // The tag fits the text: 7 letters of 5 pixels, and 6 at each side.
  CHECK(log.find("round 53 10 47 18 2|fill") != std::string::npos);
  CHECK(log.find("text 12 x 34 59 13 600 12px sans-serif top") !=
        std::string::npos);
}

TEST_CASE("BrowserOverlay draws the last commands again at a new size") {
  const Fake fake;
  BrowserVideo video;
  place(video);
  BrowserOverlay::draw(video, line(), {});
  static_cast<void>(textOf(ivTestOverlayLog));

  video.place(0.0F, 0.0F, 100.0F, 50.0F, 400.0F, 200.0F);

  CHECK(textOf(ivTestOverlayLog) ==
        "transform 1 0 0 1 0 0|clear 0 0 200 100|transform 1 0 0 1 0 0|"
        "move 10 20|line 30 40|stroke rgba(255, 0, 0, 1) 2");
  // The same place again: nothing to draw.
  video.place(0.0F, 0.0F, 100.0F, 50.0F, 400.0F, 200.0F);
  CHECK(textOf(ivTestOverlayLog).empty());
}

TEST_CASE("BrowserOverlay has the holes of the video, and hides with it") {
  const Fake fake;
  BrowserVideo video;
  BrowserOverlay::draw(video, line(), {});
  CHECK(textOf(ivTestOverlayStyle).starts_with("iv-overlay-1 none "));

  place(video, {{150.0F, 50.0F, 200.0F, 200.0F}});
  CHECK(textOf(ivTestOverlayStyle) ==
        "iv-overlay-1 block fixed none 210px 120px 400px 200px 400x200 "
        "path('M0 0h100v200h-100Z')");

  video.hide();
  CHECK(textOf(ivTestOverlayStyle).starts_with("iv-overlay-1 none "));
}

TEST_CASE("BrowserOverlay has a canvas over each video, which follows it") {
  const Fake fake;
  BrowserVideo first;
  BrowserVideo second;
  place(first);
  second.place(250.0F, 50.0F, 100.0F, 100.0F, 400.0F, 200.0F);

  BrowserOverlay::draw(second, line(), {});
  BrowserOverlay::draw(first, line(), {});

  // Each is made at its first draw, named as its video.
  CHECK(textOf(ivTestOverlayCanvases) ==
        "iv-overlay-2 block 510px kept|iv-overlay-1 block 210px kept");

  second.hide();
  CHECK(textOf(ivTestOverlayCanvases) ==
        "iv-overlay-2 none 510px kept|iv-overlay-1 block 210px kept");
}

TEST_CASE("BrowserOverlay's canvas goes with its video") {
  const Fake fake;
  BrowserVideo first;
  auto second = std::make_unique<BrowserVideo>();
  place(first);
  place(*second);
  BrowserOverlay::draw(first, line(), {});
  BrowserOverlay::draw(*second, line(), {});

  second.reset();

  CHECK(textOf(ivTestOverlayCanvases) ==
        "iv-overlay-1 block 210px kept|iv-overlay-2 block 210px removed");
}

}  // namespace iv::platform
