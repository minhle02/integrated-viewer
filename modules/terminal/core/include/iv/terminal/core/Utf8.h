#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace iv::terminal {

// UTF-8, one character at a time.
class Utf8 {
 public:
  // Adds the character to the end of o_text. A value that is not a character
  // gives U+FFFD.
  static void append(std::string& o_text, const char32_t i_char);

  // The character that starts at i_at, and moves i_at past it. A byte that
  // does not start a character gives U+FFFD, and moves by one.
  static char32_t next(const std::string_view i_text, size_t& o_at);
};

}  // namespace iv::terminal
