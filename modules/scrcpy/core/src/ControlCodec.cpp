#include "iv/scrcpy/core/ControlCodec.h"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <variant>

#include "iv/scrcpy/core/Geometry.h"

namespace iv::scrcpy {
namespace {

// The numbers of the message types, in the server's order.
constexpr uint8_t TYPE_KEYCODE = 0U;
constexpr uint8_t TYPE_TEXT = 1U;
constexpr uint8_t TYPE_TOUCH = 2U;
constexpr uint8_t TYPE_SCROLL = 3U;
constexpr uint8_t TYPE_BACK_OR_SCREEN_ON = 4U;
constexpr uint8_t TYPE_RESET_VIDEO = 17U;  // as in the server of version 4.1

// A scroll value is from -SCROLL_RANGE to SCROLL_RANGE.
constexpr float SCROLL_RANGE = 16.0F;

void put8(std::vector<std::byte>& o_out, const uint8_t i_value) {
  o_out.push_back(static_cast<std::byte>(i_value));
}

void put16(std::vector<std::byte>& o_out, const uint16_t i_value) {
  put8(o_out, static_cast<uint8_t>(i_value >> 8U));
  put8(o_out, static_cast<uint8_t>(i_value & 0xFFU));
}

void put32(std::vector<std::byte>& o_out, const uint32_t i_value) {
  put16(o_out, static_cast<uint16_t>(i_value >> 16U));
  put16(o_out, static_cast<uint16_t>(i_value & 0xFFFFU));
}

void put64(std::vector<std::byte>& o_out, const uint64_t i_value) {
  put32(o_out, static_cast<uint32_t>(i_value >> 32U));
  put32(o_out, static_cast<uint32_t>(i_value & 0xFFFFFFFFU));
}

// A point, and the size of the video it is a point of. The server takes the
// size in 16 bits.
void putPosition(std::vector<std::byte>& o_out, const VideoPoint& i_point,
                 const VideoSize& i_size) {
  put32(o_out, i_point.x);
  put32(o_out, i_point.y);
  put16(o_out, static_cast<uint16_t>(std::min(i_size.width, 0xFFFFU)));
  put16(o_out, static_cast<uint16_t>(std::min(i_size.height, 0xFFFFU)));
}

// 0 to 1 as 16 bits, where 1 is 0xFFFF.
uint16_t unsignedFixed(const float i_value) {
  const float clamped = std::clamp(i_value, 0.0F, 1.0F);
  return static_cast<uint16_t>(std::min(clamped * 65536.0F, 65535.0F));
}

// -1 to 1 as 16 bits with a sign, where 1 is 0x7FFF and -1 is 0x8000.
uint16_t signedFixed(const float i_value) {
  const float clamped = std::clamp(i_value, -1.0F, 1.0F);
  const auto scaled = static_cast<int32_t>(clamped * 32768.0F);
  return static_cast<uint16_t>(
      static_cast<int16_t>(std::clamp(scaled, -32768, 32767)));
}

// The bytes of the text that fit, cut between characters of UTF-8.
std::string_view truncated(const std::string_view i_text, const size_t i_most) {
  if (i_text.size() <= i_most) {
    return i_text;
  }
  size_t length = i_most;
  // A byte that starts with 10 continues a character.
  while (length > 0U &&
         (static_cast<uint8_t>(i_text[length]) & 0xC0U) == 0x80U) {
    --length;
  }
  return i_text.substr(0U, length);
}

}  // namespace

std::vector<std::byte> ControlCodec::encode(const ControlMessage& i_message) {
  std::vector<std::byte> out;
  if (const auto* const touch = std::get_if<Touch>(&i_message)) {
    put8(out, TYPE_TOUCH);
    put8(out, touch->action);
    put64(out, touch->pointerId);
    putPosition(out, {touch->x, touch->y},
                {touch->videoWidth, touch->videoHeight});
    put16(out, unsignedFixed(touch->action == TOUCH_ACTION_UP ? 0.0F : 1.0F));
    put32(out, 0U);  // the button of the action
    put32(out, 0U);  // the buttons that are down
  } else if (const auto* const scroll = std::get_if<Scroll>(&i_message)) {
    put8(out, TYPE_SCROLL);
    putPosition(out, {scroll->x, scroll->y},
                {scroll->videoWidth, scroll->videoHeight});
    // The values are from -16 to 16: the fixed-point number takes -1 to 1.
    put16(out, signedFixed(scroll->dx / SCROLL_RANGE));
    put16(out, signedFixed(scroll->dy / SCROLL_RANGE));
    put32(out, scroll->buttons);
  } else if (const auto* const key = std::get_if<InjectKeycode>(&i_message)) {
    put8(out, TYPE_KEYCODE);
    put8(out, key->action);
    put32(out, key->keycode);
    put32(out, key->repeat);
    put32(out, key->meta);
  } else if (const auto* const text = std::get_if<InjectText>(&i_message)) {
    const std::string_view cut = truncated(text->utf8, LARGEST_TEXT);
    put8(out, TYPE_TEXT);
    put32(out, static_cast<uint32_t>(cut.size()));
    for (const char letter : cut) {
      put8(out, static_cast<uint8_t>(letter));
    }
  } else if (const auto* const back = std::get_if<BackOrScreenOn>(&i_message)) {
    put8(out, TYPE_BACK_OR_SCREEN_ON);
    put8(out, back->action);
  }
  return out;
}

std::vector<std::byte> ControlCodec::resetVideo() {
  std::vector<std::byte> out;
  put8(out, TYPE_RESET_VIDEO);
  return out;
}

}  // namespace iv::scrcpy
