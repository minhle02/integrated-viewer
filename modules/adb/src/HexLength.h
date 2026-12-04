#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace iv::adb {

// The 4 hex digits that the server's protocol puts before a text.
class HexLength {
 public:
  static constexpr size_t DIGITS = 4U;
  static constexpr size_t LARGEST = 0xFFFFU;

  // i_length must not be over LARGEST.
  static std::string write(const size_t i_length);

  // Nothing if i_text is not exactly 4 hex digits.
  static std::optional<size_t> parse(const std::string_view i_text);
};

}  // namespace iv::adb
