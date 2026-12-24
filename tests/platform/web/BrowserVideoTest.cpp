#include <array>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <thread>
#include <utility>

#include "iv/platform/BrowserVideo.h"

// In FakeVideo.js.
extern "C" {
void ivTestAddVideo();
void ivTestRemoveVideo();
int32_t ivTestVideoLog(char* o_target, int32_t i_size);
int32_t ivTestVideoStyle(char* o_target, int32_t i_size);
int32_t ivTestVideoClip(char* o_target, int32_t i_size);
int32_t ivTestVideoCanvases(char* o_target, int32_t i_size);
}

namespace iv::platform {
namespace {

constexpr std::chrono::milliseconds SHORT{10};
constexpr std::chrono::milliseconds LONG{10000};
constexpr size_t TEXT_SIZE = 1024U;

std::string textOf(int32_t (*const i_read)(char*, int32_t)) {
  std::array<char, TEXT_SIZE> text{};
  i_read(text.data(), static_cast<int32_t>(text.size()));
  return text.data();
}

// The main thread works in its own time: wait until the log is what is wanted.
bool logBecomes(const std::string& i_wanted) {
  const auto deadline = std::chrono::steady_clock::now() + LONG;
  while (textOf(ivTestVideoLog) != i_wanted &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(SHORT);
  }
  return textOf(ivTestVideoLog) == i_wanted;
}

ports::VideoPacket packet(const bool i_key, const uint64_t i_pts,
                          const std::string& i_codec = "avc1.42c01f",
                          const std::byte i_first = std::byte{1}) {
  ports::VideoPacket result;
  result.bytes = {i_first, std::byte{2}, std::byte{3}};
  result.pts = i_pts;
  result.isKeyFrame = i_key;
  result.codec = i_codec;
  result.width = 64U;
  result.height = 48U;
  return result;
}

// Sets the fake browser up, and takes it away.
struct Fake {
  Fake() { ivTestAddVideo(); }
  ~Fake() { ivTestRemoveVideo(); }
  Fake(const Fake&) = delete;
  Fake& operator=(const Fake&) = delete;
};

TEST_CASE("BrowserVideo knows whether the browser has a decoder") {
  CHECK_FALSE(BrowserVideo::isOffered());
  const Fake fake;

  CHECK(BrowserVideo::isOffered());
}

TEST_CASE("BrowserVideo drops delta packets before the first key packet") {
  const Fake fake;
  BrowserVideo video;

  REQUIRE(video.push(packet(false, 1U)).has_value());
  REQUIRE(video.push(packet(false, 2U)).has_value());
  REQUIRE(video.push(packet(true, 3U)).has_value());
  REQUIRE(video.push(packet(false, 4U)).has_value());

  CHECK(
      logBecomes("new|configure avc1.42c01f|decode key 3 3|decode delta 4 3"));
}

TEST_CASE("BrowserVideo sizes the canvas to the pictures") {
  const Fake fake;
  BrowserVideo video;
  REQUIRE(video.push(packet(true, 1U)).has_value());

  const auto deadline = std::chrono::steady_clock::now() + LONG;
  while (!textOf(ivTestVideoStyle).ends_with(" 64x48") &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(SHORT);
  }

  CHECK(textOf(ivTestVideoStyle).ends_with(" 64x48"));
}

TEST_CASE("BrowserVideo configures again for a new codec") {
  const Fake fake;
  BrowserVideo video;

  REQUIRE(video.push(packet(true, 1U, "avc1.42c01f")).has_value());
  REQUIRE(video.push(packet(true, 2U, "avc1.640028")).has_value());

  CHECK(
      logBecomes("new|configure avc1.42c01f|decode key 1 3|close|new|configure "
                 "avc1.640028|decode key 2 3"));
}

TEST_CASE("BrowserVideo closes the decoder on reset, and drops deltas after") {
  const Fake fake;
  BrowserVideo video;
  REQUIRE(video.push(packet(true, 1U)).has_value());

  video.reset();
  REQUIRE(video.push(packet(false, 2U)).has_value());
  REQUIRE(video.push(packet(true, 3U)).has_value());

  CHECK(
      logBecomes("new|configure avc1.42c01f|decode key 1 3|close|new|configure "
                 "avc1.42c01f|decode key 3 3"));
}

TEST_CASE("BrowserVideo gives a decoder error to the next push") {
  const Fake fake;
  BrowserVideo video;
  REQUIRE(
      video.push(packet(true, 1U, "avc1.42c01f", std::byte{255})).has_value());

  std::expected<void, base::Error> result;
  const auto deadline = std::chrono::steady_clock::now() + LONG;
  do {
    std::this_thread::sleep_for(SHORT);
    result = video.push(packet(false, 2U));
  } while (result.has_value() && std::chrono::steady_clock::now() < deadline);

  REQUIRE_FALSE(result.has_value());
  CHECK(result.error().message == "could not decode");
}

TEST_CASE("BrowserVideo gives a failed configure to the next push") {
  const Fake fake;
  BrowserVideo video;
  REQUIRE(video.push(packet(true, 1U, "bad")).has_value());

  std::expected<void, base::Error> result;
  const auto deadline = std::chrono::steady_clock::now() + LONG;
  do {
    std::this_thread::sleep_for(SHORT);
    result = video.push(packet(false, 2U));
  } while (result.has_value() && std::chrono::steady_clock::now() < deadline);

  REQUIRE_FALSE(result.has_value());
  CHECK(result.error().message == "this codec is not supported");
}

TEST_CASE("BrowserVideo puts the canvas over the page's canvas") {
  const Fake fake;
  BrowserVideo video;

  video.place(100.0F, 50.0F, 200.0F, 100.0F, 400.0F, 200.0F);

  // The page's canvas is 800 x 400 CSS pixels at (10, 20): 2 pixels per unit.
  CHECK(textOf(ivTestVideoStyle) ==
        "iv-video-1 block fixed none 210px 120px 400px 200px 0x0");

  video.hide();

  CHECK(textOf(ivTestVideoStyle) ==
        "iv-video-1 none fixed none 210px 120px 400px 200px 0x0");
}

// The page's canvas is 2 pixels per unit, so the video at (100, 50) of 200 x
// 100 units is 400 x 200 pixels, and a hole is as far from its corner as it is
// from the video's, doubled.
TEST_CASE("BrowserVideo has no clip-path without a hole") {
  const Fake fake;
  BrowserVideo video;
  video.place(100.0F, 50.0F, 200.0F, 100.0F, 400.0F, 200.0F);
  CHECK(textOf(ivTestVideoClip).empty());
}

TEST_CASE("BrowserVideo cuts a hole out of the canvas") {
  const Fake fake;
  BrowserVideo video;
  const std::array<VideoHole, 1> holes{{{150.0F, 70.0F, 20.0F, 10.0F}}};
  video.place(100.0F, 50.0F, 200.0F, 100.0F, 400.0F, 200.0F, holes);
  // The hole is at (100, 40) of 40 x 20 pixels, in a canvas of 400 x 200. What
  // is left is above it, below it, left of it, and right of it.
  CHECK(textOf(ivTestVideoClip) ==
        "path('M0 0h400v40h-400Z"
        "M0 60h400v140h-400Z"
        "M0 40h100v20h-100Z"
        "M140 40h260v20h-260Z')");
}

TEST_CASE("BrowserVideo keeps holes that overlap from showing the video") {
  const Fake fake;
  BrowserVideo video;
  // Two holes with a part in common, and one past the video's edge.
  const std::array<VideoHole, 3> holes{{{100.0F, 50.0F, 100.0F, 100.0F},
                                        {150.0F, 50.0F, 150.0F, 100.0F},
                                        {290.0F, 140.0F, 50.0F, 50.0F}}};
  video.place(100.0F, 50.0F, 200.0F, 100.0F, 400.0F, 200.0F, holes);
  // The first two cover the video, so nothing of it shows.
  CHECK(textOf(ivTestVideoClip) == "inset(100%)");
}

TEST_CASE("BrowserVideo ignores a hole that does not touch the canvas") {
  const Fake fake;
  BrowserVideo video;
  const std::array<VideoHole, 1> holes{{{0.0F, 0.0F, 50.0F, 20.0F}}};
  video.place(100.0F, 50.0F, 200.0F, 100.0F, 400.0F, 200.0F, holes);
  CHECK(textOf(ivTestVideoClip).empty());
}

TEST_CASE("BrowserVideo takes a hole away at the next place") {
  const Fake fake;
  BrowserVideo video;
  const std::array<VideoHole, 1> holes{{{150.0F, 70.0F, 20.0F, 10.0F}}};
  video.place(100.0F, 50.0F, 200.0F, 100.0F, 400.0F, 200.0F, holes);
  video.place(100.0F, 50.0F, 200.0F, 100.0F, 400.0F, 200.0F);
  CHECK(textOf(ivTestVideoClip).empty());
}

}  // namespace
TEST_CASE("BrowserVideo: each video has a canvas of its own") {
  const Fake fake;
  {
    BrowserVideo first;
    BrowserVideo second;
    first.place(100.0F, 50.0F, 200.0F, 100.0F, 400.0F, 200.0F);
    second.place(0.0F, 0.0F, 50.0F, 50.0F, 400.0F, 200.0F);
    second.hide();
    // The page's canvas is at (10, 20), with 2 pixels to a unit.
    CHECK(textOf(ivTestVideoCanvases) ==
          "iv-video-1 block 210px kept|iv-video-2 none 10px kept");
  }
  // Both are gone, and so are their canvases.
  CHECK(textOf(ivTestVideoCanvases) ==
        "iv-video-1 block 210px removed|iv-video-2 none 10px removed");
  // A new video takes the lowest number that is free.
  BrowserVideo third;
  third.place(0.0F, 0.0F, 50.0F, 50.0F, 400.0F, 200.0F);
  CHECK(textOf(ivTestVideoCanvases).ends_with("|iv-video-1 block 10px kept"));
}

TEST_CASE("BrowserVideo: the videos are numbered in the order they are made") {
  const Fake fake;
  BrowserVideo first;
  BrowserVideo second;
  // The second is placed first, and still has the second number.
  second.place(0.0F, 0.0F, 50.0F, 50.0F, 400.0F, 200.0F);
  first.place(100.0F, 50.0F, 200.0F, 100.0F, 400.0F, 200.0F);
  CHECK(textOf(ivTestVideoCanvases) ==
        "iv-video-2 block 10px kept|iv-video-1 block 210px kept");
}

TEST_CASE("BrowserVideo: each video has a decoder of its own") {
  const Fake fake;
  BrowserVideo first;
  BrowserVideo second;
  // Each has its own queue to the main thread, so each step waits for the one
  // before.
  const std::string firstKey = "new|configure avc1.42c01f|decode key 1 3";
  REQUIRE(first.push(packet(true, 1U)).has_value());
  REQUIRE(logBecomes(firstKey));
  const std::string secondKey =
      firstKey + "|new|configure avc1.42c01f|decode key 2 3";
  REQUIRE(second.push(packet(true, 2U)).has_value());
  REQUIRE(logBecomes(secondKey));
  // A reset of the second does not close the decoder of the first.
  second.reset();
  REQUIRE(logBecomes(secondKey + "|close"));
  REQUIRE(first.push(packet(false, 3U)).has_value());
  CHECK(logBecomes(secondKey + "|close|decode delta 3 3"));
}

}  // namespace iv::platform
