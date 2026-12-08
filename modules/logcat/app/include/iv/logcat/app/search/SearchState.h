#pragma once

#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/api/RequestError.h"
#include "iv/logcat/app/files/FilesState.h"
#include "iv/logcat/app/rows/RowListState.h"
#include "iv/logcat/core/TextMatch.h"

namespace iv::logcat {

// There is no search.
struct SearchIdle {};
// The engine has taken a search, and nothing has been heard of it yet: also
// when it checks the lines again, after new filters.
struct SearchStarting {};
struct SearchRunning {};
// Everything the search covers has been searched.
struct SearchDone {};
// The search stopped. What it had found stays.
struct SearchStopped {
  base::Error error;
};
using SearchPhase = std::variant<SearchIdle, SearchStarting, SearchRunning,
                                 SearchDone, SearchStopped>;

struct SearchState {
  TextMatch entered{"", true};    // in the search field, case ignored at first
  // Whether the field holds a regular expression. If not, what is typed is
  // searched as it is: it is made a pattern that means just those characters.
  bool regex = false;
  std::optional<TextMatch> sent;  // waiting to hear whether it is taken
  std::optional<RequestError> refusal;  // why the last one sent was not
  TextMatch pattern;                    // that of the results, to highlight
  SearchPhase phase;
  uint64_t rowsCovered = 0U;  // the rows there were when it started
  uint64_t rowsSearched = 0U;
  std::vector<FileProblem> problems;  // files it could not read
  RowListState results;               // as many rows as there are hits
};

}  // namespace iv::logcat
