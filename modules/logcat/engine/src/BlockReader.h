#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <vector>

#include "iv/base/Error.h"
#include "iv/ports/ByteSource.h"

namespace iv::logcat {

// Whole lines read from a source.
struct Block {
  uint64_t offset = 0U;  // where the bytes start in the source
  std::span<const std::byte> bytes;
};

// Reads a source from the start in blocks that end on line boundaries. The
// caller owns the buffers, so several blocks can be alive at once.
class BlockReader {
 public:
  // Reads in blocks of 4 MB. i_source must outlive the reader.
  explicit BlockReader(ports::ByteSource& i_source);
  // i_blockSize must not be 0. Reading starts at i_offset, which must be the
  // start of a line. With i_splitDates, a block also ends before a line of
  // another date than the logcat lines before it, so that the logcat lines of
  // a block are all of one date, as the cache keeps them.
  BlockReader(ports::ByteSource& i_source, const size_t i_blockSize,
              const uint64_t i_offset = 0U, const bool i_splitDates = false);

  /**
   * @brief Reads the next block into a buffer.
   *
   * A block ends with '\n', except for the last line of a source that has none.
   * A line longer than the block size is still returned whole.
   *
   * @param[out] o_buffer Holds the block afterwards. It is resized to the
   *             block size, or more for a long line. Reusing one avoids
   *             allocating.
   *
   * @return The block, `std::nullopt` at the end of the source, or the error of
   *         the source. Do not call again after an error.
   *
   * @warning The block's bytes point into o_buffer, at its start.
   */
  std::expected<std::optional<Block>, base::Error> next(
      std::vector<std::byte>& o_buffer);

 private:
  // Reads from i_offset until o_space is full or the source has no more, and
  // returns the number of bytes read.
  std::expected<size_t, base::Error> fill(const uint64_t i_offset,
                                          const std::span<std::byte> o_space);

  // Where a block that starts with these bytes must end for its logcat lines
  // to be of one date.
  static size_t dateEnd(const std::span<const std::byte> i_bytes);

  ports::ByteSource& m_source;
  size_t m_blockSize;
  bool m_splitDates;
  std::vector<std::byte> m_carry;  // read, and not given yet
  uint64_t m_offset = 0U;          // source offset of the next block
};

}  // namespace iv::logcat
