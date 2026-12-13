#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/app/rows/RowListState.h"
#include "iv/ui/RowStyle.h"

namespace iv::logcat {

// How a row is colored: by the user's filters, or else by its level.
class RowStyles {
 public:
  // The style of the row at a place in the list, or nothing if the row is not
  // held.
  static std::optional<ui::RowStyle> of(
      const RowListState& i_list, const std::vector<FilterItem>& i_filters,
      const uint64_t i_row);
};

}  // namespace iv::logcat
