#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "iv/logcat/core/LineIndex.h"

namespace iv::logcat {

// Where a block of a file starts.
struct BlockPosition {
  uint32_t fileIndex = 0U;  // position of the file in the list, from 0
  uint64_t offset = 0U;     // where the block starts in the file
  uint64_t firstLine = 0U;  // line number of its first line in the file
};

// What is kept of a processed block: no text, only where the lines are and
// which of them are rows. It does not change once published.
//
// The rows of the log are the lines shown. A search keeps blocks of the same
// kind, whose rows are the lines it found.
struct FilteredBlock {
  BlockPosition position;
  uint64_t byteCount = 0U;
  // Offsets count from the block's start. Shared with the blocks of searches.
  std::shared_ptr<const LineIndex> lines;
  std::vector<uint64_t> visibleBits;  // one bit per line, see LineBits
};

}  // namespace iv::logcat
