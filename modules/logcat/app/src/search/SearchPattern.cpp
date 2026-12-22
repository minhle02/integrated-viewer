#include "iv/logcat/app/search/SearchPattern.h"

#include <cstdint>
#include <vector>

namespace iv::logcat {
namespace {

// One or more of what is between two words: whitespace, as RE2 reads "\s", and
// the separators, each escaped.
constexpr std::string_view BETWEEN_WORDS =
    R"([\s`~!@#$%^&*()\-=+\[{\]}\\|;:'",.<>/?]+)";

// The whitespace of "\s" in RE2.
bool isSpace(const char i_char) {
  return i_char == ' ' || i_char == '\t' || i_char == '\n' || i_char == '\f' ||
         i_char == '\r';
}

bool endsWord(const char i_char) {
  return isSpace(i_char) || SearchPattern::isSeparator(i_char);
}

// The words of a text, in order, with no empty ones.
std::vector<std::string_view> wordsOf(const std::string_view i_text) {
  std::vector<std::string_view> words;
  size_t start = 0U;
  for (size_t at = 0U; at <= i_text.size(); ++at) {
    if (at == i_text.size() || endsWord(i_text[at])) {
      if (at > start) {
        words.push_back(i_text.substr(start, at - start));
      }
      start = at + 1U;
    }
  }
  return words;
}

}  // namespace

// ASCII punctuation, which a backslash makes literal in RE2. "_" is a letter of
// a word there, and a backslash before it would not be a plain escape.
bool SearchPattern::isSeparator(const char i_char) {
  const auto code = static_cast<uint8_t>(i_char);
  const bool punctuation =
      (code >= '!' && code <= '/') || (code >= ':' && code <= '@') ||
      (code >= '[' && code <= '`') || (code >= '{' && code <= '~');
  return punctuation && i_char != '_';
}

// A word has no ASCII punctuation, so it needs no escape.
std::string SearchPattern::words(const std::string_view i_text) {
  const std::vector<std::string_view> words = wordsOf(i_text);
  if (words.empty()) {
    return literal(i_text);
  }
  std::string pattern(words.front());
  for (size_t index = 1U; index < words.size(); ++index) {
    pattern += BETWEEN_WORDS;
    pattern += words[index];
  }
  return pattern;
}

std::string SearchPattern::literal(const std::string_view i_text) {
  std::string pattern;
  pattern.reserve(i_text.size() * 2U);
  for (const char one : i_text) {
    if (isSeparator(one)) {
      pattern += '\\';
    }
    pattern += one;
  }
  return pattern;
}

}  // namespace iv::logcat
