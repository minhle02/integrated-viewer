#include "iv/scrcpy/core/DisplayList.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace iv::scrcpy {
namespace {

constexpr std::string_view ERROR_MARK = "[server] ERROR: ";
constexpr std::string_view DISPLAY_MARK = "Display ";
constexpr std::string_view ID_MARK = "mDisplayId=";
constexpr std::string_view BASE_MARK = "mBaseDisplayInfo=";
constexpr std::string_view OVERRIDE_MARK = "mOverrideDisplayInfo=";
constexpr std::string_view DEVICE_MARK = "mPrimaryDisplayDevice=";
constexpr std::string_view VIRTUAL_MARK = "(virtual:";
constexpr std::string_view REAL_MARK = ", real ";
constexpr std::string_view BY_MARK = " x ";

// The size in the "real <w> x <h>" of a "DisplayInfo{...}".
struct Size {
  uint32_t width = 0U;
  uint32_t height = 0U;
};

// A block "Display <n>:" of `dumpsys display`, as far as it is read. Only the
// first line of each kind counts: the text after the last block has lines of
// other kinds of blocks, and some of them look the same.
struct Block {
  std::optional<uint32_t> id;
  std::optional<Size> base;
  std::optional<Size> override;
  std::optional<std::string> device;
  bool isVirtual = false;
};

// Reads digits from the start of o_text, and takes them off it. Nothing if
// there is none, or if the number does not fit in 32 bits.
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

// "Display 3:", the start of a block.
bool isHeader(std::string_view i_line) {
  if (!take(i_line, DISPLAY_MARK)) {
    return false;
  }
  return number(i_line) && i_line == ":";
}

// "mDisplayId=3".
std::optional<uint32_t> displayId(std::string_view i_line) {
  if (!take(i_line, ID_MARK)) {
    return std::nullopt;
  }
  const auto id = number(i_line);
  return i_line.empty() ? id : std::nullopt;
}

// "DisplayInfo{"Built-in Screen", displayId 0, ..., real 1920 x 1200, ...}".
std::optional<Size> realSize(std::string_view i_line) {
  const size_t found = i_line.find(REAL_MARK);
  if (found == std::string_view::npos) {
    return std::nullopt;
  }
  i_line.remove_prefix(found + REAL_MARK.size());
  const auto width = number(i_line);
  if (!width || !take(i_line, BY_MARK)) {
    return std::nullopt;
  }
  const auto height = number(i_line);
  if (!height) {
    return std::nullopt;
  }
  return Size{*width, *height};
}

// "mPrimaryDisplayDevice=Built-in Screen(local:4627039422300187648)": the text
// from the "=" up to the "(", or to the end of the line if there is none.
// Nothing if the text is empty.
std::optional<std::string> deviceName(std::string_view i_line) {
  i_line.remove_prefix(DEVICE_MARK.size());
  i_line = i_line.substr(0U, i_line.find('('));
  while (!i_line.empty() && i_line.back() == ' ') {
    i_line.remove_suffix(1U);
  }
  if (i_line.empty()) {
    return std::nullopt;
  }
  return std::string(i_line);
}

// Where a display goes in the list: the built-in screen, then the displays with
// another device name, then the ones with none.
int rank(const Display& i_display) {
  if (i_display.isBuiltIn()) {
    return 0;
  }
  return i_display.device ? 1 : 2;
}

// Reads one line of a block.
void read(std::string_view i_line, Block& o_block) {
  if (!o_block.id) {
    o_block.id = displayId(i_line);
  }
  if (i_line.starts_with(DEVICE_MARK)) {
    if (i_line.find(VIRTUAL_MARK) != std::string_view::npos) {
      o_block.isVirtual = true;
    }
    if (!o_block.device) {
      o_block.device = deviceName(i_line);
    }
  } else if (i_line.starts_with(BASE_MARK) && !o_block.base) {
    o_block.base = realSize(i_line);
  } else if (i_line.starts_with(OVERRIDE_MARK) && !o_block.override) {
    o_block.override = realSize(i_line);
  }
}

}  // namespace

std::vector<Display> DisplayList::parse(const std::string_view i_text) {
  std::vector<Block> blocks;
  std::string_view rest = i_text;
  while (!rest.empty()) {
    const size_t end = rest.find('\n');
    const std::string_view line = trimmed(rest.substr(0U, end));
    rest = end == std::string_view::npos ? std::string_view{}
                                         : rest.substr(end + 1U);
    if (isHeader(line)) {
      blocks.emplace_back();
    } else if (!blocks.empty()) {
      read(line, blocks.back());
    }
  }
  std::vector<Display> displays;
  for (const Block& block : blocks) {
    if (!block.id || block.isVirtual) {
      continue;
    }
    // The override is what the display shows now, such as after "wm size".
    const Size size = block.override ? *block.override
                      : block.base   ? *block.base
                                     : Size{};
    displays.push_back({*block.id, size.width, size.height, block.device});
  }
  std::ranges::sort(displays, [](const Display& i_a, const Display& i_b) {
    return std::pair(rank(i_a), i_a.id) < std::pair(rank(i_b), i_b.id);
  });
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
