#pragma once

#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/core/Filter.h"

namespace iv::logcat {

// What a filter the user makes must be like, for every UI that makes one.
class FilterRules {
 public:
  // The filter with its color as its kind has it: a color filter is there to
  // color, so it has one, and a negative filter, whose lines are hidden, has
  // none.
  static FilterItem normalized(FilterItem i_item);

  // Whether it must not be taken: it is on and has no condition, and so would
  // match every line.
  static bool isBlank(const FilterItem& i_item);
};

}  // namespace iv::logcat
