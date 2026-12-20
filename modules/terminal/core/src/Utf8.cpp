#include "iv/terminal/core/Utf8.h"

#include <cstdint>

namespace iv::terminal {
namespace {

constexpr char32_t REPLACEMENT = 0xFFFDU;
constexpr char32_t LAST_CHAR = 0x10FFFFU;
constexpr char32_t SURROGATE_FIRST = 0xD800U;
constexpr char32_t SURROGATE_LAST = 0xDFFFU;

}  // namespace

void Utf8::append(std::string& o_text, const char32_t i_char) {
  char32_t value = i_char;
  if (value > LAST_CHAR ||
      (value >= SURROGATE_FIRST && value <= SURROGATE_LAST)) {
    value = REPLACEMENT;
  }
  if (value < 0x80U) {
    o_text.push_back(static_cast<char>(value));
  } else if (value < 0x800U) {
    o_text.push_back(static_cast<char>(0xC0U | (value >> 6U)));
    o_text.push_back(static_cast<char>(0x80U | (value & 0x3FU)));
  } else if (value < 0x10000U) {
    o_text.push_back(static_cast<char>(0xE0U | (value >> 12U)));
    o_text.push_back(static_cast<char>(0x80U | ((value >> 6U) & 0x3FU)));
    o_text.push_back(static_cast<char>(0x80U | (value & 0x3FU)));
  } else {
    o_text.push_back(static_cast<char>(0xF0U | (value >> 18U)));
    o_text.push_back(static_cast<char>(0x80U | ((value >> 12U) & 0x3FU)));
    o_text.push_back(static_cast<char>(0x80U | ((value >> 6U) & 0x3FU)));
    o_text.push_back(static_cast<char>(0x80U | (value & 0x3FU)));
  }
}

char32_t Utf8::next(const std::string_view i_text, size_t& o_at) {
  const auto lead = static_cast<uint8_t>(i_text[o_at]);
  size_t extra = 0U;
  char32_t value = 0U;
  if (lead < 0x80U) {
    ++o_at;
    return lead;
  }
  if ((lead & 0xE0U) == 0xC0U) {
    extra = 1U;
    value = lead & 0x1FU;
  } else if ((lead & 0xF0U) == 0xE0U) {
    extra = 2U;
    value = lead & 0x0FU;
  } else if ((lead & 0xF8U) == 0xF0U) {
    extra = 3U;
    value = lead & 0x07U;
  } else {
    ++o_at;
    return REPLACEMENT;
  }
  if (o_at + extra >= i_text.size()) {
    ++o_at;
    return REPLACEMENT;
  }
  for (size_t index = 1U; index <= extra; ++index) {
    const auto follow = static_cast<uint8_t>(i_text[o_at + index]);
    if ((follow & 0xC0U) != 0x80U) {
      ++o_at;
      return REPLACEMENT;
    }
    value = (value << 6U) | (follow & 0x3FU);
  }
  o_at += extra + 1U;
  return value;
}

}  // namespace iv::terminal
