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
  // i_blockSize must not be 0.
  BlockReader(ports::ByteSource& i_source, const size_t i_blockSize);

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

  ports::ByteSource& m_source;
  size_t m_blockSize;
  std::vector<std::byte> m_carry;  // the unfinished line of the last block
  uint64_t m_offset = 0U;          // source offset of the next block
};

}  // namespace iv::logcat
