#pragma once

#include <variant>

#include "iv/logcat/api/LineId.h"
#include "iv/logcat/app/rows/RowListOut.h"
#include "iv/logcat/core/TextMatch.h"

// What the search feature asks of its parent.

namespace iv::logcat {

// Give the engine this search, and send SearchReplied with its answer. It
// covers the lines the log has now.
struct SearchSubmitted {
  TextMatch pattern;
};
// Have the engine drop the search: its layer is empty again.
struct SearchCancelled {};
// Fetch these results, and send them back in SearchRows.
struct SearchRowsWanted {
  RowsWanted wanted;
};
// Copy results.
struct SearchCopyWanted {
  RowsCopy copy;
};
// The results are gone.
struct SearchResultsDropped {};
// Show this line in the log.
struct SearchResultOpened {
  LineId line;
};

// The case button or the regex button of the search is not as it was.
struct SearchOptionsChanged {};
// The recent list of the search has a new top.
struct SearchRecentChanged {};

using SearchOut =
    std::variant<SearchSubmitted, SearchCancelled, SearchRowsWanted,
                 SearchCopyWanted, SearchResultsDropped, SearchResultOpened,
                 SearchOptionsChanged, SearchRecentChanged>;

}  // namespace iv::logcat
