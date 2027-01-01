#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "FilteredBlock.h"
#include "LayerSet.h"
#include "iv/logcat/core/BlockTimes.h"
#include "iv/logcat/core/Filter.h"
#include "iv/logcat/core/LineIndex.h"

namespace iv::logcat {

// A loaded block, with which of its lines pass each layer. It does not change
// once published: a recheck makes a new one.
struct LayeredBlock {
  BlockPosition position;
  uint64_t byteCount = 0U;
  std::shared_ptr<const LineIndex> lines;
  // The lines that pass the layers up to this one. Every line can pass, also
  // one that is not logcat. An empty layer shares the bits below it, and costs
  // no memory. Those of the time layer are null if it lets every line through;
  // the layers above it always have some.
  std::array<BlockBits, LAYER_MAX> passed;
  std::array<uint64_t, LAYER_MAX> counts{};  // set bits of each
  // The versions of the layers the bits were computed with.
  std::array<uint64_t, LAYER_MAX> versions{};
  // Where it is in the cache, if it is there: it is read from it again. A
  // block from text has none.
  std::shared_ptr<const BlockRecord> packed;
  // The times of a block from text. One of the cache has them in its record.
  std::shared_ptr<const BlockTimes> times;
};

class LayeredBlocks {
 public:
  // The lowest layer the block is not current for, or LAYER_MAX if it is
  // current for all of them.
  static Layer firstStale(const LayeredBlock& i_block,
                          const LayerSet& i_layers);

  // The summary of a block of the cache, or null for one that has none.
  static const BlockSummary* summaryOf(const LayeredBlock& i_block);

  // What is known of the times of the block. i_record is that of a block of
  // the cache.
  static BlockTimes timesOf(const LayeredBlock& i_block);
  static BlockTimes timesOf(const BlockRecord& i_record);

  // What a panel keeps of the block, if its top layer is i_top.
  static FilteredBlock filtered(const LayeredBlock& i_block, const Layer i_top);
};

}  // namespace iv::logcat
