#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/engine/BlockReader.h"

namespace iv::logcat {

// A block, and the file it is from.
struct FileBlock {
  uint32_t fileIndex = 0U;  // position of the file in the list, from 0
  uint64_t fileSize = 0U;
  Block block;
};

// Why a file could not be read.
struct FileError {
  uint32_t fileIndex = 0U;
  base::Error error;
};

// Where a load gets its blocks: files, or a capture that is still growing. One
// thread at a time may use it.
class BlockSource {
 public:
  virtual ~BlockSource() = default;

  /**
   * @brief Reads the next block.
   *
   * @param[out] o_buffer Holds the block afterwards, as with BlockReader.
   *
   * @return The block, or `std::nullopt` when there is none to give now. After
   *         an error the next call goes on with what can still be read.
   */
  virtual std::expected<std::optional<FileBlock>, FileError> next(
      std::vector<std::byte>& o_buffer) = 0;

  // For a source that grows: from now on it may read up to i_size bytes, which
  // end where a line does, or where the source ends for good.
  virtual void extendTo(const uint64_t /*i_size*/) {}
};

}  // namespace iv::logcat
