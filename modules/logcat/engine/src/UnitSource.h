#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "cache/BlockRecord.h"
#include "iv/base/Error.h"

namespace iv::logcat {

// What a load reads at a time, of one file: a block of its text, or a block
// of its cache. A unit of no bytes is the end of a file whose cache is written,
// with no block: its cache is sealed at its offset.
struct Unit {
  uint32_t fileIndex = 0U;  // position of the file in the list, from 0
  uint64_t fileSize = 0U;
  uint64_t offset = 0U;  // where the block starts in the file
  // Whole lines of text, or for a packed unit the block's frames in the pack.
  std::span<const std::byte> bytes;
  // Where the block is in the cache, for a packed unit.
  std::shared_ptr<const BlockRecord> packed;
  // A block of text that reaches the end of the file as it was read.
  bool endsFile = false;
  // The open tail of a capture that grows: it is read again, longer, as the
  // capture grows, and each time replaces the block before.
  bool tail = false;
};

// Why a file could not be read.
struct FileError {
  uint32_t fileIndex = 0U;
  base::Error error;
};

// Where a load gets its units: files, their caches, or a capture that is still
// growing. One thread at a time may use it.
class UnitSource {
 public:
  virtual ~UnitSource() = default;

  /**
   * @brief Reads the next unit.
   *
   * @param[out] o_buffer Holds the unit's bytes afterwards, at its start.
   *
   * @return The unit, or `std::nullopt` when there is none to give now. After
   *         an error the next call goes on with what can still be read.
   */
  virtual std::expected<std::optional<Unit>, FileError> next(
      std::vector<std::byte>& o_buffer) = 0;

  // Whether, having given nothing, it waits for more rather than being done:
  // for a capture that grows, or a cache that another engine writes.
  virtual bool isWaiting() const { return false; }

  // For a source that grows: from now on it may read up to i_size bytes, which
  // end where a line does, or where the source ends for good.
  virtual void extendTo(const uint64_t /*i_size*/) {}

  // For a source that grows: it has ended at the size given last.
  virtual void end() {}
};

}  // namespace iv::logcat
