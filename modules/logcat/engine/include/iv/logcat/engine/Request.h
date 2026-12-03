#pragma once

#include <cstdint>
#include <filesystem>
#include <variant>
#include <vector>

#include "iv/logcat/core/Filter.h"
#include "iv/logcat/core/TextMatch.h"
#include "iv/logcat/engine/LineId.h"

namespace iv::logcat {

// Closes what is open and loads these files. They are in time order, oldest
// first.
struct OpenFiles {
  std::vector<std::filesystem::path> paths;
};

// Asks for rows to show.
struct FetchRows {
  std::variant<uint64_t, LineId> start;  // a row number, or a line
  uint32_t count = 0U;
  // The asker's own number, which the answer repeats.
  uint64_t ticket = 0U;
};

// Closes what is open.
struct CloseSession {};

// Shows only what these filters let through, from now on. What is open is read
// again. They also apply to what is opened later.
struct SetFilters {
  FilterSet filters;
};

// Looks for a pattern in the rows there are now, in each line as written. It
// replaces an earlier search. New filters or files drop it.
struct StartSearch {
  TextMatch pattern;
};

// Stops the search and drops its results.
struct ClearSearch {};

// Asks for rows of the search results, as FetchRows does for the log.
struct FetchResults {
  std::variant<uint64_t, LineId> start;  // a result number, or a line
  uint32_t count = 0U;
  uint64_t ticket = 0U;  // as in FetchRows
};

// What the app can ask of the engine.
using Request = std::variant<OpenFiles, FetchRows, CloseSession, SetFilters,
                             StartSearch, ClearSearch, FetchResults>;

}  // namespace iv::logcat
