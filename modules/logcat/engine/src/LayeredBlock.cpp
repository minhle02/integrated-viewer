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

BlockTimes LayeredBlocks::timesOf(const LayeredBlock& i_block) {
  if (i_block.packed) {
    return timesOf(*i_block.packed);
  }
  if (i_block.times) {
    return *i_block.times;
  }
  return BlockTimes{.days = {}, .known = false, .hasOther = false};
}

BlockTimes LayeredBlocks::timesOf(const BlockRecord& i_record) {
  BlockTimes times;
  times.hasOther = (i_record.summary.levels & (1U << LOG_LEVEL_UNKNOWN)) != 0U;
  if (!i_record.date.empty()) {
    times.known = i_record.earliestMs >= 0;
    times.days.push_back(
        DayTimes{i_record.date, i_record.earliestMs, i_record.latestMs});
  }
  return times;
}

FilteredBlock LayeredBlocks::filtered(const LayeredBlock& i_block,
                                      const Layer i_top) {
  return FilteredBlock{i_block.position, i_block.byteCount, i_block.lines,
                       i_block.passed[i_top], i_block.packed};
}

}  // namespace iv::logcat
