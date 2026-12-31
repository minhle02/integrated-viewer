#include "iv/logcat/app/filters/FilterChanges.h"

#include <algorithm>
#include <optional>

#include "iv/logcat/core/TextMatch.h"

namespace iv::logcat {
namespace {

bool same(const std::optional<TextMatch>& i_left,
          const std::optional<TextMatch>& i_right) {
  if (!i_left || !i_right) {
    return i_left.has_value() == i_right.has_value();
  }
  return i_left->pattern == i_right->pattern &&
         i_left->ignoreCase == i_right->ignoreCase;
}

bool same(const Predicate& i_left, const Predicate& i_right) {
  return i_left.levels == i_right.levels && same(i_left.pid, i_right.pid) &&
         same(i_left.tid, i_right.tid) && same(i_left.tag, i_right.tag) &&
         same(i_left.message, i_right.message) &&
         same(i_left.line, i_right.line);
}

// Whether a set has this filter, on, and doing the same.
bool has(const FilterSet& i_set, const Filter& i_filter) {
  return std::ranges::any_of(i_set.filters, [&i_filter](const Filter& i_one) {
    return i_one.id == i_filter.id && i_one.enabled &&
           i_one.kind == i_filter.kind && same(i_one.when, i_filter.when);
  });
}

// Whether a filter decides which lines are shown.
bool narrows(const Filter& i_filter) {
  return i_filter.enabled && i_filter.kind != FILTER_KIND_COLOR;
}

}  // namespace

FilterSet FilterChanges::setOf(const FiltersState& i_state) {
  FilterSet set;
  set.filters.reserve(i_state.active.size());
  for (const FilterItem& item : i_state.active) {
    if (item.filter.kind != FILTER_KIND_COLOR) {
      set.filters.push_back(item.filter);
    }
  }
  set.quick = i_state.quick;
  return set;
}

bool FilterChanges::needsReading(const FiltersState& i_state) {
  return quickNeedsReading(i_state) || listNeedsReading(i_state);
}

bool FilterChanges::quickNeedsReading(const FiltersState& i_state) {
  return !same(i_state.quick, i_state.applied.quick);
}

bool FilterChanges::listNeedsReading(const FiltersState& i_state) {
  const FilterSet wanted = setOf(i_state);
  const FilterSet& applied = i_state.applied;
  if (std::ranges::count_if(wanted.filters, narrows) !=
      std::ranges::count_if(applied.filters, narrows)) {
    return true;
  }
  // Every filter that is on must be one the engine has on.
  return std::ranges::any_of(wanted.filters, [&applied](const Filter& i_one) {
    return narrows(i_one) && !has(applied, i_one);
  });
}

bool FilterChanges::samePredicate(const Predicate& i_left,
                                  const Predicate& i_right) {
  return same(i_left, i_right);
}

bool FilterChanges::isSet(const Predicate& i_quick) {
  return i_quick.levels != 0U || i_quick.pid || i_quick.tid || i_quick.tag ||
         i_quick.message;
}

}  // namespace iv::logcat
