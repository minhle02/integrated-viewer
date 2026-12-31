#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <vector>

#include "iv/logcat/app/filters/FiltersState.h"

namespace iv::logcat {

// What follows from the filter sets.
class FilterSets {
 public:
  // The most filters that all sets hold together.
  static constexpr size_t MOST_FILTERS = 500U;

  // The filters of all sets, in one list. A filter of a set that is off is off.
  static std::vector<FilterItem> active(std::span<const NamedFilters> i_sets);
  // The set that holds the filter, or null.
  static const NamedFilters* holding(std::span<const NamedFilters> i_sets,
                                     FilterId i_id);
  // The set with the ID, or null.
  static const NamedFilters* find(std::span<const NamedFilters> i_sets,
                                  SetId i_id);
  // The filters of all sets together.
  static size_t count(std::span<const NamedFilters> i_sets);
  static std::vector<std::string> names(std::span<const NamedFilters> i_sets);
};

}  // namespace iv::logcat
