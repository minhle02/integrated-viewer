#pragma once

#include <vector>

#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/core/Filter.h"

namespace iv::logcat {

class FilterChanges {
 public:
  // The set the engine would be given for these filters. Color filters are left
  // out: the engine never sees one.
  static FilterSet setOf(const FiltersState& i_state);

  // Whether the engine must read the files again to show what the user has
  // asked for: the lines shown would differ. Order, names and colors only
  // change how rows are drawn, and so does anything about a color filter. This
  // is when Apply has something to do.
  static bool needsReading(const FiltersState& i_state);

  // The same, of the list of filters alone: this is when its Apply button has
  // something to do. The quick filter applies by itself.
  static bool listNeedsReading(const FiltersState& i_state);

  // Whether the quick filter as entered is not the one the engine has.
  static bool quickNeedsReading(const FiltersState& i_state);

  // Whether a quick filter has any condition.
  static bool isSet(const Predicate& i_quick);

  // Whether two predicates have the same conditions.
  static bool samePredicate(const Predicate& i_left, const Predicate& i_right);
};

}  // namespace iv::logcat
