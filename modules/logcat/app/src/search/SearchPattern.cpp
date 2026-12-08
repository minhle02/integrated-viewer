#include "iv/logcat/app/search/SearchPattern.h"

#include <cstdint>

namespace iv::logcat {
namespace {

// ASCII punctuation, which a backslash makes literal in RE2. "_" is a letter of
// a word there, and a backslash before it would not be a plain escape.
bool isPunctuation(const char i_char) {
  const auto code = static_cast<uint8_t>(i_char);
  const bool punctuation = (code >= '!' && code <= '/') ||
                           (code >= ':' && code <= '@') ||
                           (code >= '[' && code <= '`') ||
                           (code >= '{' && code <= '~');
  return punctuation && i_char != '_';
}

}  // namespace

std::string SearchPattern::literal(const std::string_view i_text) {
  std::string pattern;
  pattern.reserve(i_text.size() * 2U);
  for (const char one : i_text) {
    if (isPunctuation(one)) {
      pattern += '\\';
    }
    pattern += one;
  }
  return pattern;
}

}  // namespace iv::logcat
