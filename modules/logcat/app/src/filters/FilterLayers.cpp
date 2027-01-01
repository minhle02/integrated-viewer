#include "iv/logcat/app/filters/FilterLayers.h"

#include <algorithm>
#include <iterator>

#include "iv/logcat/app/filters/FilterChanges.h"

namespace iv::logcat {

std::vector<Filter> FilterLayers::timeLayer(const TimeLimits& i_limits) {
  if (!i_limits.from && !i_limits.to) {
    return {};
  }
  Predicate when;
  when.time = i_limits;
  return {Filter{0U, FILTER_KIND_POSITIVE, true, when}};
}

std::vector<Filter> FilterLayers::filtersLayer(const FilterSet& i_set) {
  std::vector<Filter> layer;
  std::ranges::copy_if(
      i_set.filters, std::back_inserter(layer), [](const Filter& i_filter) {
        return i_filter.enabled && i_filter.kind != FILTER_KIND_COLOR;
      });
  return layer;
}

// The one filter of a layer has no id of its own: the user does not know it.
std::vector<Filter> FilterLayers::quickLayer(const Predicate& i_quick) {
  if (!FilterChanges::isSet(i_quick)) {
    return {};
  }
  return {Filter{0U, FILTER_KIND_POSITIVE, true, i_quick}};
}

std::vector<Filter> FilterLayers::searchLayer(const TextMatch& i_pattern) {
  Predicate when;
  when.line = i_pattern;
  return {Filter{0U, FILTER_KIND_POSITIVE, true, when}};
}

}  // namespace iv::logcat
