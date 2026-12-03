#pragma once

#include <variant>

#include "iv/logcat/app/rows/RowListOut.h"
#include "iv/logcat/core/TextMatch.h"
#include "iv/logcat/engine/LineId.h"

// What the search feature asks of its parent.

namespace iv::logcat {

// Give the engine this search, and send SearchReplied with its answer.
struct SearchSubmitted {
  TextMatch pattern;
};
// Have the engine drop the search.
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

using SearchOut =
    std::variant<SearchSubmitted, SearchCancelled, SearchRowsWanted,
                 SearchCopyWanted, SearchResultsDropped, SearchResultOpened>;

}  // namespace iv::logcat
