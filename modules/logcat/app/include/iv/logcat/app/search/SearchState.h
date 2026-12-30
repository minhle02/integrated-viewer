#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/api/RequestError.h"
#include "iv/logcat/app/RecentList.h"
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

// The search that the engine took, and that the results belong to.
struct ActiveSearch {
  std::string text;  // as typed
  bool regex = false;
  TextMatch pattern;  // what the engine has
  bool operator==(const ActiveSearch&) const = default;
};

struct SearchState {
  TextMatch entered{"", true};  // in the search field, case ignored at first
  // Whether the field holds a regular expression. If not, what is typed is
  // searched as it is: it is made a pattern that means just those characters.
  bool regex = false;
  std::optional<TextMatch> sent;  // waiting to hear whether it is taken
  // The text in the field when Enter was pressed, as typed: not the pattern
  // that was sent. It is kept while the search waits to be taken.
  std::optional<std::string> sentText;
  // Whether the one sent was taken as a regular expression.
  bool sentRegex = false;
  // The search of the results, if there is one.
  std::optional<ActiveSearch> active;
  std::optional<RequestError> refusal;  // why the last one sent was not
  TextMatch pattern;                    // that of the results, to highlight
  SearchPhase phase;
  uint64_t rowsCovered = 0U;  // the rows there were when it started
  uint64_t rowsSearched = 0U;
  std::vector<FileProblem> problems;  // files it could not read
  RowListState results;               // as many rows as there are hits
  RecentValues recent;                // the texts that searches were taken for
  // Whether texts are added to them. While false, they stay as they are, and do
  // not show.
  bool keepsRecent = true;
};

}  // namespace iv::logcat
