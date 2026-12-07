#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace iv::logcat {

// Where to read to reach a line. Offsets count from the first byte fed.
struct LineLocation {
  uint64_t offset = 0U;     // where the line's group starts
  uint64_t endOffset = 0U;  // where the group ends
  uint32_t skipCount = 0U;  // lines to pass inside the group
};

// Finds lines in text delivered in chunks of any size. Only the start of every
// 64th line is stored, to save memory. A final line without '\n' still counts.
class LineIndex {
 public:
  // The index of lines of these lengths, each with its line ending, such as
  // a block decoded from the cache has. Every line counts as ended.
  static LineIndex fromLengths(const std::span<const uint32_t> i_lengths);

  void feed(const std::span<const std::byte> i_chunk);

  uint64_t lineCount() const;

  /**
   * @brief Locates a line.
   *
   * Read the bytes from `offset` to `endOffset`, pass `skipCount` newlines,
   * and the line asked for starts there.
   *
   * @param[in] i_lineNumber Line number, starting at 0.
   *
   * @return The location, or `std::nullopt` if there is no such line.
   */
  std::optional<LineLocation> locate(const uint64_t i_lineNumber) const;

 private:
  std::vector<uint64_t> m_checkpoints{0U};  // starts of lines 0, 64, 128, ...
  uint64_t m_byteCount = 0U;
  uint64_t m_newlineCount = 0U;
  bool m_hasPartialLine = false;
};

}  // namespace iv::logcat
