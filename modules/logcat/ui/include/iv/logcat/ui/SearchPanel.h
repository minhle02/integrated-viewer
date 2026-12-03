#pragma once

#include <filesystem>

#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/app/search/SearchMsg.h"
#include "iv/logcat/app/search/SearchState.h"
#include "iv/logcat/ui/RowTable.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

// The search results, under a header saying how the search is going.
class SearchPanel {
 public:
  // Whether it needs another frame although no input may come.
  static bool draw(const SearchState& i_state,
                   const std::vector<FilterItem>& i_filters,
                   const ui::Look& i_look, RowTableMemory& o_memory,
                   const mvu::Dispatch<SearchMsg>& i_dispatch);
};

}  // namespace iv::logcat
