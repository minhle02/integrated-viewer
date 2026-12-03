#pragma once

#include <vector>

#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/core/Filter.h"

namespace iv::logcat {

class FilterChanges {
 public:
  // The set the engine would be given for these filters.
  static FilterSet setOf(const FiltersState& i_state);

  // Whether the engine must read the files again to show what the user has
  // asked for: the lines shown, or which of them a color filter matches, would
  // differ. Order, names and colors only change how rows are drawn, and so does
  // switching a color filter off. This is when Apply has something to do.
  static bool needsReading(const FiltersState& i_state);
};

}  // namespace iv::logcat
