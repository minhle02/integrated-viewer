#pragma once

#include <vector>

#include "iv/logcat/core/Filter.h"
#include "iv/logcat/core/TextMatch.h"
#include "iv/logcat/core/TimeLimits.h"

namespace iv::logcat {

// What the user has, as the layers the engine is given.
class FilterLayers {
 public:
  // Layer 0: the time limits as one positive filter, or nothing if there is no
  // limit.
  static std::vector<Filter> timeLayer(const TimeLimits& i_limits);

  // Layer 1: the enabled filters of the set, which are positive or negative.
  // Color filters are left out: the engine never sees one.
  static std::vector<Filter> filtersLayer(const FilterSet& i_set);

  // Layer 2: the quick filter as one positive filter, or nothing if it has no
  // condition.
  static std::vector<Filter> quickLayer(const Predicate& i_quick);

  // Layer 3: the search as one positive filter on the whole line.
  static std::vector<Filter> searchLayer(const TextMatch& i_pattern);
};

}  // namespace iv::logcat
