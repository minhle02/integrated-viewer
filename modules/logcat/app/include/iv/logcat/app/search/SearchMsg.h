#pragma once

#include <cstdint>
#include <optional>
#include <variant>

#include "iv/base/Error.h"
#include "iv/logcat/api/RequestError.h"
#include "iv/logcat/app/rows/RowListMsg.h"
#include "iv/logcat/core/TextMatch.h"

namespace iv::logcat {

// The search field changed. Typing alone starts nothing.
struct SearchEdited {
  TextMatch entered;
};
// The user switches between searching a regular expression and the text as it
// is. Nothing is searched until Enter.
struct SearchRegexSet {
  bool regex = false;
};
// Enter.
struct SearchPressed {};
// Stop searching and drop the results.
struct SearchClearPressed {};
// The engine's answer to a search: no error if it took it.
struct SearchReplied {
  std::optional<RequestError> error;
};

// From the engine, about the search.
struct SearchProgressed {
  uint64_t rowsCovered = 0U;
  uint64_t rowsSearched = 0U;
  uint64_t hitCount = 0U;
};
struct SearchEnded {};
// Without a file, the search has stopped. With one, it goes on with the others.
struct SearchErrored {
  std::optional<uint32_t> file;
  base::Error error;
};

// The engine has dropped the search: other files.
struct SearchReset {};
// New filters: the engine checks the same lines again, so the results are gone
// for now, and the search goes on with the pattern it has. Nothing happens if
// there is no search.
struct SearchRestarted {};
// Something about the list of results.
struct SearchRows {
  RowListMsg msg;
};
// A result is clicked.
struct SearchResultPressed {
  uint64_t row = 0U;
};

using SearchMsg =
    std::variant<SearchEdited, SearchRegexSet, SearchPressed,
                 SearchClearPressed, SearchReplied, SearchProgressed,
                 SearchEnded, SearchErrored, SearchReset, SearchRestarted,
                 SearchRows, SearchResultPressed>;

}  // namespace iv::logcat
