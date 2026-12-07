#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "cache/BlockRecord.h"
#include "iv/logcat/core/LineIndex.h"

namespace iv::logcat {

// Where a block of a file starts.
struct BlockPosition {
  uint32_t fileIndex = 0U;  // position of the file in the list, from 0
  uint64_t offset = 0U;     // where the block starts in the file
  uint64_t firstLine = 0U;  // line number of its first line in the file
};

// One bit per line of a block, see LineBits. Blocks and panels share them.
using BlockBits = std::shared_ptr<const std::vector<uint64_t>>;

// What a panel keeps of a block: no text, only where the lines are and which of
// them are rows. It does not change once published.
struct FilteredBlock {
  BlockPosition position;
  uint64_t byteCount = 0U;
  // Offsets count from the block's start.
  std::shared_ptr<const LineIndex> lines;
  BlockBits visible;  // the lines that are rows
  // Where it is in the cache, if it is there: its rows are read from it.
  std::shared_ptr<const BlockRecord> packed;
};

}  // namespace iv::logcat
