#pragma once

#include <optional>
#include <vector>

#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/app/search/SearchState.h"
#include "iv/logcat/core/Filter.h"

namespace iv::logcat {

// What a painter of rows may read besides the row: what is applied now.
struct PaintView {
  std::optional<ActiveSearch> search;
  Predicate quick;                  // the quick filter that is applied
  std::vector<FilterItem> filters;  // those that are on, in the user's order
  bool operator==(const PaintView&) const = default;
};

class PaintViews {
 public:
  static PaintView of(const SearchState& i_search,
                      const FiltersState& i_filters);
};

}  // namespace iv::logcat
