#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "FilteredBlock.h"
#include "LayerSet.h"
#include "iv/logcat/core/Filter.h"
#include "iv/logcat/core/LineIndex.h"

namespace iv::logcat {

// A loaded block, with which of its lines pass each layer. It does not change
// once published: a recheck makes a new one.
struct LayeredBlock {
  BlockPosition position;
  uint64_t byteCount = 0U;
  std::shared_ptr<const LineIndex> lines;
  // The lines that pass layers 1 to k + 1. Every line can pass, also one that
  // is not logcat. An empty layer shares the bits below it, and costs no
  // memory.
  std::array<BlockBits, LAYER_MAX> passed;
  std::array<uint64_t, LAYER_MAX> counts{};  // set bits of each
  // The versions of the layers the bits were computed with.
  std::array<uint64_t, LAYER_MAX> versions{};
  // Where it is in the cache, if it is there: it is read from it again. A
  // block from text has none.
  std::shared_ptr<const BlockRecord> packed;
};

class LayeredBlocks {
 public:
  // The lowest layer the block is not current for, or LAYER_MAX if it is
  // current for all of them.
  static Layer firstStale(const LayeredBlock& i_block,
                          const LayerSet& i_layers);

  // The summary of a block of the cache, or null for one that has none.
  static const BlockSummary* summaryOf(const LayeredBlock& i_block);

  // What a panel keeps of the block, if its top layer is i_top.
  static FilteredBlock filtered(const LayeredBlock& i_block, const Layer i_top);
};

}  // namespace iv::logcat
