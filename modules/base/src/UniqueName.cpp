#include "iv/base/UniqueName.h"

#include <algorithm>
#include <cstdint>
#include <format>

namespace iv::base {
namespace {

char folded(const char i_letter) {
  return i_letter >= 'A' && i_letter <= 'Z'
             ? static_cast<char>(i_letter - 'A' + 'a')
             : i_letter;
}

// Whether a byte of UTF-8 starts a character.
bool startsCharacter(const char i_byte) {
  return (static_cast<uint8_t>(i_byte) & 0xC0U) != 0x80U;
}

// The first i_most characters of i_text.
std::string_view firstCharacters(const std::string_view i_text,
                                 const size_t i_most) {
  size_t characters = 0U;
  for (size_t at = 0U; at < i_text.size(); ++at) {
    if (startsCharacter(i_text[at]) && ++characters > i_most) {
      return i_text.substr(0U, at);
    }
  }
  return i_text;
}

std::string_view trimmed(std::string_view i_text) {
  const size_t first = i_text.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos) {
    return {};
  }
  return i_text.substr(first, i_text.find_last_not_of(" \t\r\n") - first + 1U);
}

}  // namespace

bool UniqueName::same(const std::string_view i_left,
                      const std::string_view i_right) {
  return std::ranges::equal(i_left, i_right, {}, folded, folded);
}

std::string UniqueName::tidy(const std::string_view i_name) {
  return std::string(trimmed(firstCharacters(trimmed(i_name), MOST_CHARS)));
}

std::string UniqueName::free(const std::string_view i_name,
                             const std::span<const std::string> i_taken) {
  const auto isTaken = [i_taken](const std::string_view i_candidate) {
    return std::ranges::any_of(i_taken,
                               [i_candidate](const std::string& i_one) {
                                 return same(i_one, i_candidate);
                               });
  };
  std::string name(i_name);
  for (uint32_t number = 2U; isTaken(name); ++number) {
    const std::string suffix = std::format(" ({})", number);
    name = std::string(firstCharacters(i_name, MOST_CHARS - suffix.size())) +
           suffix;
  }
  return name;
}

std::vector<std::optional<size_t>> UniqueName::pairs(
    const std::span<const std::string> i_have,
    const std::span<const std::string> i_wanted) {
  std::vector<std::optional<size_t>> pairs(i_wanted.size());
  std::vector<bool> used(i_have.size(), false);
  for (size_t wanted = 0U; wanted < i_wanted.size(); ++wanted) {
    for (size_t have = 0U; have < i_have.size(); ++have) {
      if (!used[have] && same(i_have[have], i_wanted[wanted])) {
        used[have] = true;
        pairs[wanted] = have;
        break;
      }
    }
  }
  return pairs;
}

}  // namespace iv::base
