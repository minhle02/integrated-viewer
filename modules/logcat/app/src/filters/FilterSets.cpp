#include "iv/logcat/app/filters/FilterSets.h"

#include <algorithm>

namespace iv::logcat {

std::vector<FilterItem> FilterSets::active(
    const std::span<const NamedFilters> i_sets) {
  std::vector<FilterItem> active;
  active.reserve(count(i_sets));
  for (const NamedFilters& set : i_sets) {
    for (const FilterItem& item : set.items) {
      active.push_back(item);
      active.back().filter.enabled = item.filter.enabled && set.on;
    }
  }
  return active;
}

const NamedFilters* FilterSets::holding(
    const std::span<const NamedFilters> i_sets, const FilterId i_id) {
  for (const NamedFilters& set : i_sets) {
    if (std::ranges::any_of(set.items, [i_id](const FilterItem& i_item) {
          return i_item.filter.id == i_id;
        })) {
      return &set;
    }
  }
  return nullptr;
}

const NamedFilters* FilterSets::find(const std::span<const NamedFilters> i_sets,
                                     const SetId i_id) {
  const auto found = std::ranges::find(i_sets, i_id, &NamedFilters::id);
  return found == i_sets.end() ? nullptr : &*found;
}

size_t FilterSets::count(const std::span<const NamedFilters> i_sets) {
  size_t filters = 0U;
  for (const NamedFilters& set : i_sets) {
    filters += set.items.size();
  }
  return filters;
}

std::vector<std::string> FilterSets::names(
    const std::span<const NamedFilters> i_sets) {
  std::vector<std::string> names;
  names.reserve(i_sets.size());
  for (const NamedFilters& set : i_sets) {
    names.push_back(set.name);
  }
  return names;
}

}  // namespace iv::logcat
