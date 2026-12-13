#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "iv/logcat/api/Row.h"
#include "iv/logcat/app/rows/RowListMsg.h"
#include "iv/logcat/app/rows/RowListState.h"
#include "iv/logcat/core/Filter.h"

namespace iv::logcat {

class RowList {
 public:
  // The row at a place in the list, or nullptr if it is not held.
  static const Row* at(const RowListState& i_state, const uint64_t i_row);

  // The ids of the filters that match the row at a place in the list. None if
  // the row is not held.
  static std::span<const FilterId> marksAt(const RowListState& i_state,
                                           const uint64_t i_row);

  // What a table is to say to the list, having worked out where the user is:
  // i_now, or nothing if the list knows it already.
  static std::optional<RowsReported> news(const RowListState& i_state,
                                          const RowsReported& i_now);
};

}  // namespace iv::logcat
