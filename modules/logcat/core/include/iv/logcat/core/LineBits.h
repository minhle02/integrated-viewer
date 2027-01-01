#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace iv::logcat {

// One bit per line, such as "this line is visible", packed into 64-bit words.
class LineBits {
 public:
  // Bits for i_lineCount lines, all clear.
  static std::vector<uint64_t> create(const uint64_t i_lineCount);

  // As above, all set.
  static std::vector<uint64_t> createSet(const uint64_t i_lineCount);

  // i_line must be within the lines the bits were created for.
  static void set(std::vector<uint64_t>& o_bits, const uint64_t i_line);
  static bool test(const std::span<const uint64_t> i_bits,
                   const uint64_t i_line);

  // The number of set bits among the lines before i_line.
  static uint64_t countBefore(const std::span<const uint64_t> i_bits,
                              const uint64_t i_line);
  // The number of set bits.
  static uint64_t count(const std::span<const uint64_t> i_bits);

  // The line of the set bit with this index, counting from 0.
  static std::optional<uint64_t> findNth(const std::span<const uint64_t> i_bits,
                                         const uint64_t i_index);
};

}  // namespace iv::logcat
