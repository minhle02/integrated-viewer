#pragma once

#include <filesystem>

#include "iv/logcat/app/bookmarks/BookmarksMsg.h"
#include "iv/logcat/app/bookmarks/BookmarksState.h"
#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/app/search/SearchMsg.h"
#include "iv/logcat/app/search/SearchState.h"
#include "iv/logcat/app/time/TimeMsg.h"
#include "iv/logcat/ui/RowTable.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

// What the search results read: their own state, and what they need of others'.
struct SearchPanelInput {
  const SearchState& search;
  const FiltersState& filters;  // row colors
  const BookmarksState& bookmarks;
  LogPainter* painter = nullptr;
  // The most lines of text that a message takes.
  uint32_t maxLines = 1U;
  // Whether lines separate the rows and the columns.
  bool borders = false;
};

// The search results, under a header saying how the search is going.
class SearchPanel {
 public:
  // Whether it needs another frame although no input may come.
  static bool draw(const SearchPanelInput& i_input, const ui::Look& i_look,
                   RowTableMemory& o_memory,
                   const mvu::Dispatch<SearchMsg>& i_dispatch,
                   const mvu::Dispatch<BookmarksMsg>& i_bookmarks,
                   const mvu::Dispatch<TimeMsg>& i_time);
};

}  // namespace iv::logcat
