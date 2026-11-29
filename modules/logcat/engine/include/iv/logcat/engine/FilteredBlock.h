#pragma once

#include <cstdint>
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
// which of them are shown. It does not change once published.
struct FilteredBlock {
  BlockPosition position;
  uint64_t byteCount = 0U;
  LineIndex lines;                    // offsets count from the block's start
  std::vector<uint64_t> visibleBits;  // one bit per line, see LineBits
};

}  // namespace iv::logcat
