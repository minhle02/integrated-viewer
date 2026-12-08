#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

#include "RowView.h"

namespace iv::logcat {

// One panel of a run: a list of rows, and how far it has got in building it.
// It is made again, with a higher view number, when a layer it shows changes.
struct PanelState {
  uint64_t view = 0U;
  RowView rows;
  size_t added = 0U;  // blocks taken, which are the first ones of the run
  // The number of blocks the panel covers, if it is limited: that of its top
  // layer.
  std::optional<uint64_t> limit;
  uint64_t linesChecked = 0U;  // those that passed the layer below, in blocks
                               // taken
  // What the last block taken adds to linesChecked, which a tail replaced by a
  // longer one, or taken back, changes.
  uint64_t lastChecked = 0U;
  uint64_t linesToCheck = 0U;  // the same, in the blocks to take
  bool finished = false;
};

}  // namespace iv::logcat
