#include "LayeredBlock.h"

namespace iv::logcat {

Layer LayeredBlocks::firstStale(const LayeredBlock& i_block,
                                const LayerSet& i_layers) {
  for (uint8_t layer = 0U; layer < LAYER_MAX; ++layer) {
    if (i_block.versions[layer] != i_layers.versions[layer]) {
      return static_cast<Layer>(layer);
    }
  }
  return LAYER_MAX;
}

const BlockSummary* LayeredBlocks::summaryOf(const LayeredBlock& i_block) {
  return i_block.packed ? &i_block.packed->summary : nullptr;
}

FilteredBlock LayeredBlocks::filtered(const LayeredBlock& i_block,
                                      const Layer i_top) {
  return FilteredBlock{i_block.position, i_block.byteCount, i_block.lines,
                       i_block.passed[i_top], i_block.packed};
}

}  // namespace iv::logcat
