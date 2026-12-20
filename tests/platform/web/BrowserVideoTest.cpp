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
        "iv-video block fixed none 210px 120px 400px 200px 0x0");

  video.hide();

  CHECK(textOf(ivTestVideoStyle) ==
        "iv-video none fixed none 210px 120px 400px 200px 0x0");
}

}  // namespace
}  // namespace iv::platform
