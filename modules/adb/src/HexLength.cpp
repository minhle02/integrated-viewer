#include "HexLength.h"

#include <cassert>
#include <charconv>
#include <cstdint>
#include <format>
#include <memory>
#include <system_error>

namespace iv::adb {

std::string HexLength::write(const size_t i_length) {
  assert(i_length <= LARGEST);
  return std::format("{:04x}", i_length);
}

std::optional<size_t> HexLength::parse(const std::string_view i_text) {
  if (i_text.size() != DIGITS) {
    return std::nullopt;
  }
  uint32_t value = 0U;
  // A string_view is not null-terminated: from_chars needs both ends.
  const char* const begin = std::to_address(i_text.begin());
  const char* const end = std::to_address(i_text.end());
  const auto [stop, error] = std::from_chars(begin, end, value, 16);
  if (error != std::errc{} || stop != end) {
    return std::nullopt;
  }
  return value;
}

}  // namespace iv::adb
