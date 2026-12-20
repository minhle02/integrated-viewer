#include "iv/scrcpy/core/DisplayList.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace iv::scrcpy {
namespace {

constexpr std::string_view ERROR_MARK = "[server] ERROR: ";
constexpr std::string_view DISPLAY_MARK = "Display ";
constexpr std::string_view HWC_MARK = " (HWC display ";
constexpr std::string_view NAME_MARK = "displayName=\"";
constexpr std::string_view PRIMARY_MARK = "mPrimaryDisplayDevice=";
constexpr std::string_view LOCAL_MARK = "(local:";

// An HWC display of `dumpsys SurfaceFlinger --display-id`.
struct HwcLine {
  uint64_t surfaceFlingerId = 0U;
  uint32_t hwcId = 0U;
  std::string name;
};

// Reads digits from the start of o_text, and takes them off it. Nothing if
// there is none, or if the number does not fit.
std::optional<uint64_t> number(std::string_view& o_text) {
  uint64_t value = 0U;
  size_t digits = 0U;
  while (digits < o_text.size() && o_text[digits] >= '0' &&
         o_text[digits] <= '9') {
    const auto digit = static_cast<uint64_t>(o_text[digits] - '0');
    if (value > (std::numeric_limits<uint64_t>::max() - digit) / 10U) {
      return std::nullopt;
    }
    value = value * 10U + digit;
    ++digits;
  }
  if (digits == 0U) {
    return std::nullopt;
  }
  o_text.remove_prefix(digits);
  return value;
}

bool take(std::string_view& o_text, const std::string_view i_mark) {
  if (!o_text.starts_with(i_mark)) {
    return false;
  }
  o_text.remove_prefix(i_mark.size());
  return true;
}

std::string_view trimmed(std::string_view i_line) {
  while (!i_line.empty() && (i_line.back() == '\r' || i_line.back() == ' ')) {
    i_line.remove_suffix(1U);
  }
  while (!i_line.empty() && i_line.front() == ' ') {
    i_line.remove_prefix(1U);
  }
  return i_line;
}

// "Display 4627039422300187648 (HWC display 0): port=0 ...". A virtual display
// has "(Virtual display)" instead, and is not one.
std::optional<HwcLine> hwcLine(std::string_view i_line) {
  std::string_view rest = i_line;
  if (!take(rest, DISPLAY_MARK)) {
    return std::nullopt;
  }
  const auto surfaceFlingerId = number(rest);
  if (!surfaceFlingerId || !take(rest, HWC_MARK)) {
    return std::nullopt;
  }
  const auto hwcId = number(rest);
  if (!hwcId || *hwcId > std::numeric_limits<uint32_t>::max() ||
      !take(rest, ")")) {
    return std::nullopt;
  }
  HwcLine line;
  line.surfaceFlingerId = *surfaceFlingerId;
  line.hwcId = static_cast<uint32_t>(*hwcId);
  if (const size_t found = rest.find(NAME_MARK);
      found != std::string_view::npos) {
    rest.remove_prefix(found + NAME_MARK.size());
    line.name = std::string(rest.substr(0U, rest.find('"')));
  }
  return line;
}

// "Display 3:", the start of a logical display of `dumpsys display`.
std::optional<uint32_t> logicalHeader(std::string_view i_line) {
  std::string_view rest = i_line;
  if (!take(rest, DISPLAY_MARK)) {
    return std::nullopt;
  }
  const auto id = number(rest);
  if (!id || *id > std::numeric_limits<uint32_t>::max() || rest != ":") {
    return std::nullopt;
  }
  return static_cast<uint32_t>(*id);
}

// "mPrimaryDisplayDevice=Built-in Screen(local:4627039422300187648)": the
// SurfaceFlinger id.
std::optional<uint64_t> primaryDevice(std::string_view i_line) {
  std::string_view rest = i_line;
  if (!take(rest, PRIMARY_MARK) || !rest.ends_with(')')) {
    return std::nullopt;
  }
  const size_t found = rest.rfind(LOCAL_MARK);
  if (found == std::string_view::npos) {
    return std::nullopt;
  }
  rest.remove_prefix(found + LOCAL_MARK.size());
  const auto id = number(rest);
  if (!id || rest != ")") {
    return std::nullopt;
  }
  return id;
}

}  // namespace

std::vector<Display> DisplayList::parse(const std::string_view i_text) {
  std::vector<HwcLine> hwcLines;
  std::map<uint64_t, uint32_t> logicalOf;  // by SurfaceFlinger id
  std::optional<uint32_t> logical;         // the block that the text is in
  std::string_view rest = i_text;
  while (!rest.empty()) {
    const size_t end = rest.find('\n');
    const std::string_view line = trimmed(rest.substr(0U, end));
    rest = end == std::string_view::npos ? std::string_view{}
                                         : rest.substr(end + 1U);
    if (const auto hwc = hwcLine(line)) {
      hwcLines.push_back(*hwc);
    } else if (const auto header = logicalHeader(line)) {
      logical = header;
    } else if (const auto device = primaryDevice(line); device && logical) {
      logicalOf.emplace(*device, *logical);  // the first one stays
    }
  }
  std::vector<Display> displays;
  for (const HwcLine& line : hwcLines) {
    const auto found = logicalOf.find(line.surfaceFlingerId);
    if (found != logicalOf.end()) {
      displays.push_back(
          {line.hwcId, line.surfaceFlingerId, found->second, line.name});
    }
  }
  std::ranges::sort(displays, {}, &Display::hwcId);
  return displays;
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
