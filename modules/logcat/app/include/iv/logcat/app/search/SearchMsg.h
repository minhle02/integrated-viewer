#pragma once

#include <cstdint>
#include <optional>
#include <variant>

#include "iv/base/Error.h"
#include "iv/logcat/app/rows/RowListMsg.h"
#include "iv/logcat/core/TextMatch.h"
#include "iv/logcat/engine/RequestError.h"

namespace iv::logcat {

// The search field changed. Typing alone starts nothing.
struct SearchEdited {
  TextMatch entered;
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

// The engine has dropped the search: other files, or new filters.
struct SearchReset {};
// Something about the list of results.
struct SearchRows {
  RowListMsg msg;
};
// A result is clicked.
struct SearchResultPressed {
  uint64_t row = 0U;
};

using SearchMsg =
    std::variant<SearchEdited, SearchPressed, SearchClearPressed, SearchReplied,
                 SearchProgressed, SearchEnded, SearchErrored, SearchReset,
                 SearchRows, SearchResultPressed>;

}  // namespace iv::logcat
