#pragma once

#include <cstdint>

#include "iv/logcat/app/rows/RowListState.h"
#include "iv/logcat/engine/Row.h"

namespace iv::logcat {

class RowList {
 public:
  // The row at a place in the list, or nullptr if it is not held.
  static const Row* at(const RowListState& i_state, const uint64_t i_row);
};

}  // namespace iv::logcat
