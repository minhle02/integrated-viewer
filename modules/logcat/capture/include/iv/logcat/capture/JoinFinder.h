#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace iv::logcat {

// Where one log goes on from another: it finds a whole line, byte for byte, in
// a piece of another capture. It knows nothing of what a line says, but for the
// divider lines that logcat writes between its buffers. It does no I/O.
class JoinFinder {
 public:
  // Whether i_line is a divider of logcat, such as "--------- beginning of
  // main". A capture has those wherever a stream starts, so they tell nothing
  // of where it is.
  static bool isDivider(const std::span<const std::byte> i_line);

  // The first whole line of i_lines that is not a divider, with its '\n', or an
  // empty span if there is none yet. i_lines holds whole lines only.
  static std::span<const std::byte> firstLine(
      const std::span<const std::byte> i_lines);

  // The offset in the capture of the last place where i_line, with its '\n',
  // starts a line, or nothing. i_piece is the part of the capture from
  // i_offset. A line starts at offset 0, or after a '\n' that is in i_piece:
  // so a piece that starts one byte before where it is to be looked at finds a
  // line at its own second byte.
  static std::optional<uint64_t> lastAt(
      const std::span<const std::byte> i_line,
      const std::span<const std::byte> i_piece, const uint64_t i_offset);
};

}  // namespace iv::logcat
