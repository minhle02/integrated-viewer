// The expected bytes are those of scrcpy v4.1's own tests, app/tests/
// test_control_msg_serialize.c (tag v4.1 of github.com/Genymobile/scrcpy), with
// the same values. Where the app sends something else than that test, it says
// so: a touch is always the generic finger (pointer id -2) with no buttons, so
// its test uses that id and no buttons in the same layout.

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "iv/scrcpy/core/ControlCodec.h"

namespace iv::scrcpy {
namespace {

std::vector<std::byte> bytes(const std::vector<uint8_t>& i_values) {
  std::vector<std::byte> out;
  out.reserve(i_values.size());
  for (const uint8_t value : i_values) {
    out.push_back(static_cast<std::byte>(value));
  }
  return out;
}

}  // namespace

// test_serialize_inject_keycode: ENTER up, repeat 5, SHIFT_ON | SHIFT_LEFT_ON.
TEST_CASE("ControlCodec: a key") {
  const auto out =
      ControlCodec::encode(InjectKeycode{KEY_ACTION_UP, 0x42U, 5U, 0x41U});
  CHECK(out == bytes({0, 0x01, 0, 0, 0, 0x42, 0, 0, 0, 5, 0, 0, 0, 0x41}));
  CHECK(out.size() == 14U);
}

// test_serialize_inject_text: "hello, world!".
TEST_CASE("ControlCodec: text") {
  const auto out = ControlCodec::encode(InjectText{"hello, world!"});
  std::vector<uint8_t> expected = {1, 0, 0, 0, 0x0d};
  for (const char letter : std::string("hello, world!")) {
    expected.push_back(static_cast<uint8_t>(letter));
  }
  CHECK(out == bytes(expected));
  CHECK(out.size() == 18U);
}

// test_serialize_inject_text_long: 300 bytes is the most that is sent.
TEST_CASE("ControlCodec: text over 300 bytes is cut to 300") {
  const auto out = ControlCodec::encode(InjectText{std::string(400U, 'a')});
  REQUIRE(out.size() == 5U + 300U);
  CHECK(out[3] == std::byte{0x01});
  CHECK(out[4] == std::byte{0x2c});
}

TEST_CASE("ControlCodec: text is cut between characters, not in one") {
  // 299 letters, then a character of 3 bytes: it does not fit, so it goes.
  const std::string text = std::string(299U, 'a') + "\xE2\x82\xAC";
  const auto out = ControlCodec::encode(InjectText{text});
  CHECK(out.size() == 5U + 299U);
}

// test_serialize_inject_touch_event, with the finger and no buttons: the same
// positions, sizes and pressure, 100 200 on 1080 1920.
TEST_CASE("ControlCodec: a touch down is a finger with full pressure") {
  const auto out =
      ControlCodec::encode(Touch{TOUCH_ACTION_DOWN, 100U, 200U, 1080U, 1920U});
  CHECK(out == bytes({2,    0x00,                                      // down
                      0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xfe,  // -2
                      0,    0,    0,    0x64, 0,    0,    0,    0xc8,
                      0x04, 0x38, 0x07, 0x80, 0xff, 0xff,  // pressure 1
                      0,    0,    0,    0,    0,    0,    0,    0}));
  CHECK(out.size() == 32U);
}

TEST_CASE("ControlCodec: a touch writes its pointer id") {
  Touch touch{TOUCH_ACTION_DOWN, 100U, 200U, 1080U, 1920U};
  touch.pointerId = 3U;
  const auto out = ControlCodec::encode(touch);
  const std::vector<std::byte> id(out.begin() + 2, out.begin() + 10);
  CHECK(id == bytes({0, 0, 0, 0, 0, 0, 0, 3}));
}

TEST_CASE("ControlCodec: a touch up has no pressure, a move has full") {
  const auto up =
      ControlCodec::encode(Touch{TOUCH_ACTION_UP, 100U, 200U, 1080U, 1920U});
  CHECK(up[1] == std::byte{0x01});
  CHECK(up[22] == std::byte{0});
  CHECK(up[23] == std::byte{0});
  const auto move =
      ControlCodec::encode(Touch{TOUCH_ACTION_MOVE, 100U, 200U, 1080U, 1920U});
  CHECK(move[1] == std::byte{0x02});
  CHECK(move[22] == std::byte{0xff});
  CHECK(move[23] == std::byte{0xff});
}

// test_serialize_inject_scroll_event: 260 1026 on 1080 1920, 16 and -16,
// button 1. The values are from -16 to 16.
TEST_CASE("ControlCodec: the wheel") {
  Scroll scroll;
  scroll.x = 260U;
  scroll.y = 1026U;
  scroll.videoWidth = 1080U;
  scroll.videoHeight = 1920U;
  scroll.dx = 16.0F;
  scroll.dy = -16.0F;
  scroll.buttons = 1U;
  const auto out = ControlCodec::encode(scroll);
  CHECK(out ==
        bytes({3,    0,    0,    0x01, 0x04, 0,    0, 0x04, 0x02, 0x04, 0x38,
               0x07, 0x80, 0x7F, 0xFF, 0x80, 0x00, 0, 0,    0,    0x01}));
  CHECK(out.size() == 21U);
}

TEST_CASE("ControlCodec: the wheel is divided by 16 and kept in range") {
  Scroll scroll;
  scroll.dx = 8.0F;   // half: 0.5 as 16 bits is 0x4000
  scroll.dy = -1.0F;  // 1/16 down: -2048
  auto out = ControlCodec::encode(scroll);
  CHECK(out[13] == std::byte{0x40});
  CHECK(out[14] == std::byte{0x00});
  CHECK(out[15] == std::byte{0xF8});
  CHECK(out[16] == std::byte{0x00});

  scroll.dx = 100.0F;
  scroll.dy = -100.0F;
  out = ControlCodec::encode(scroll);
  CHECK(out[13] == std::byte{0x7F});
  CHECK(out[14] == std::byte{0xFF});
  CHECK(out[15] == std::byte{0x80});
  CHECK(out[16] == std::byte{0x00});
}

// test_serialize_back_or_screen_on: up.
TEST_CASE("ControlCodec: back or screen on") {
  CHECK(ControlCodec::encode(BackOrScreenOn{KEY_ACTION_UP}) ==
        bytes({4, 0x01}));
}

// The type of TYPE_RESET_VIDEO in the server of version 4.1, with no data.
TEST_CASE("ControlCodec: a reset of the video is one byte") {
  CHECK(ControlCodec::resetVideo() == bytes({17}));
}

}  // namespace iv::scrcpy
