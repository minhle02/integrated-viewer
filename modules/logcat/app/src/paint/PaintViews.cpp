#include "iv/logcat/app/paint/PaintViews.h"

#include <algorithm>
#include <iterator>

namespace iv::logcat {

PaintView PaintViews::of(const SearchState& i_search,
                         const FiltersState& i_filters) {
  PaintView view{i_search.active, i_filters.applied.quick, {}};
  std::ranges::copy_if(
      i_filters.active, std::back_inserter(view.filters),
      [](const FilterItem& i_item) { return i_item.filter.enabled; });
  return view;
}

}  // namespace iv::logcat
