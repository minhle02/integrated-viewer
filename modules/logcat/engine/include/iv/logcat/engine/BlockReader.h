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

// Reads a source from the start in blocks that end on line boundaries.
class BlockReader {
 public:
  // Reads in blocks of 4 MB. i_source must outlive the reader.
  explicit BlockReader(ports::ByteSource& i_source);
  // i_blockSize must not be 0.
  BlockReader(ports::ByteSource& i_source, const size_t i_blockSize);

  /**
   * @brief Reads the next block.
   *
   * A block ends with '\n', except for the last line of a source that has none.
   * A line longer than the block size is still returned whole.
   *
   * @return The block, `std::nullopt` at the end of the source, or the error of
   *         the source. Do not call again after an error.
   *
   * @warning The bytes are valid only until the next call.
   */
  std::expected<std::optional<Block>, base::Error> next();

 private:
  // Reads until the buffer is full or the source has no more.
  std::expected<void, base::Error> fill();

  ports::ByteSource& m_source;
  size_t m_blockSize;
  std::vector<std::byte> m_buffer;
  uint64_t m_offset = 0U;  // source offset of m_buffer[0]
  size_t m_filled = 0U;    // bytes of m_buffer holding data
  size_t m_returned = 0U;  // bytes handed out by the last call
};

}  // namespace iv::logcat
