#include "iv/logcat/capture/JoinFinder.h"

#include <algorithm>
#include <string_view>

namespace iv::logcat {
namespace {

// How logcat starts the lines it writes between its buffers, such as
// "--------- beginning of main" and "--------- switch to main".
constexpr std::string_view DIVIDER = "--------- ";

constexpr std::byte NEW_LINE{'\n'};

}  // namespace

bool JoinFinder::isDivider(const std::span<const std::byte> i_line) {
  const auto prefix = std::as_bytes(std::span(DIVIDER));
  return i_line.size() >= prefix.size() &&
         std::ranges::equal(i_line.first(prefix.size()), prefix);
}

std::span<const std::byte> JoinFinder::firstLine(
    const std::span<const std::byte> i_lines) {
  std::span<const std::byte> rest = i_lines;
  while (!rest.empty()) {
    const auto end = std::ranges::find(rest, NEW_LINE);
    if (end == rest.end()) {
      break;  // not whole: none is expected
    }
    const auto length = static_cast<size_t>(end - rest.begin()) + 1U;
    const std::span<const std::byte> line = rest.first(length);
    if (!isDivider(line)) {
      return line;
    }
    rest = rest.subspan(length);
  }
  return {};
}

std::optional<uint64_t> JoinFinder::lastAt(
    const std::span<const std::byte> i_line,
    const std::span<const std::byte> i_piece, const uint64_t i_offset) {
  if (i_line.empty() || i_piece.size() < i_line.size()) {
    return std::nullopt;
  }
  // From the end: the newest lines of a capture are there.
  for (size_t at = i_piece.size() - i_line.size() + 1U; at-- > 0U;) {
    const bool startsLine =
        at > 0U ? i_piece[at - 1U] == NEW_LINE : i_offset == 0U;
    if (startsLine && i_piece[at] == i_line.front() &&
        std::ranges::equal(i_piece.subspan(at, i_line.size()), i_line)) {
      return i_offset + at;
    }
  }
  return std::nullopt;
}

}  // namespace iv::logcat
