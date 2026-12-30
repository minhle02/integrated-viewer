#include "iv/ui/LineBreak.h"

#include <algorithm>

namespace iv::ui {
namespace {

// All of one byte in UTF-8, so a break after one never cuts a character.
constexpr std::string_view SEPARATORS = ",;:/=&|)]}.";

bool isSeparator(const char i_char) {
  return SEPARATORS.find(i_char) != std::string_view::npos;
}

bool isDigit(const char i_char) { return i_char >= '0' && i_char <= '9'; }

// Whether a line can end before i_at because of a separator.
bool separates(const std::string_view i_text, const size_t i_at) {
  if (!isSeparator(i_text[i_at - 1U]) || isSeparator(i_text[i_at])) {
    return false;
  }
  return i_at < 2U || !isDigit(i_text[i_at - 2U]) || !isDigit(i_text[i_at]);
}

}  // namespace

size_t LineBreak::end(const std::string_view i_text, const size_t i_from,
                      const size_t i_fit) {
  if (i_text[i_fit] == ' ') {
    return std::min(i_text.find_first_not_of(' ', i_fit), i_text.size());
  }
  const size_t half = i_from + (i_fit - i_from) / 2U;
  for (size_t at = i_fit; at > half; --at) {
    if (i_text[at - 1U] == ' ') {
      return at;
    }
  }
  for (size_t at = i_fit; at > half; --at) {
    if (separates(i_text, at)) {
      return at;
    }
  }
  return i_fit;
}

}  // namespace iv::ui
