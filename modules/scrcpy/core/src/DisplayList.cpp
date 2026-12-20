#include "iv/scrcpy/core/DisplayList.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string_view>

namespace iv::scrcpy {
namespace {

constexpr std::string_view ID_MARK = "--display-id=";
constexpr std::string_view ERROR_MARK = "[server] ERROR: ";

// Reads digits from the start of i_text, and takes them off it.
std::optional<uint32_t> number(std::string_view& o_text) {
  uint64_t value = 0U;
  size_t digits = 0U;
  while (digits < o_text.size() && o_text[digits] >= '0' &&
         o_text[digits] <= '9') {
    value = value * 10U + static_cast<uint64_t>(o_text[digits] - '0');
    if (value > std::numeric_limits<uint32_t>::max()) {
      return std::nullopt;
    }
    ++digits;
  }
  if (digits == 0U) {
    return std::nullopt;
  }
  o_text.remove_prefix(digits);
  return static_cast<uint32_t>(value);
}

bool take(std::string_view& o_text, const char i_letter) {
  if (o_text.empty() || o_text.front() != i_letter) {
    return false;
  }
  o_text.remove_prefix(1U);
  return true;
}

}  // namespace

std::optional<Display> DisplayList::parse(const std::string_view i_line) {
  const size_t found = i_line.find(ID_MARK);
  if (found == std::string_view::npos) {
    return std::nullopt;
  }
  std::string_view rest = i_line.substr(found + ID_MARK.size());
  const auto id = number(rest);
  if (!id) {
    return std::nullopt;
  }
  const size_t open = rest.find('(');
  if (open == std::string_view::npos) {
    return std::nullopt;
  }
  rest.remove_prefix(open + 1U);
  const auto width = number(rest);
  if (!width || !take(rest, 'x')) {
    return std::nullopt;
  }
  const auto height = number(rest);
  if (!height || !take(rest, ')')) {
    return std::nullopt;
  }
  return Display{*id, *width, *height};
}

std::optional<std::string> DisplayList::serverError(
    const std::string_view i_line) {
  const size_t found = i_line.find(ERROR_MARK);
  if (found == std::string_view::npos) {
    return std::nullopt;
  }
  std::string_view message = i_line.substr(found + ERROR_MARK.size());
  while (!message.empty() &&
         (message.back() == '\r' || message.back() == '\n')) {
    message.remove_suffix(1U);
  }
  return std::string(message);
}

}  // namespace iv::scrcpy
