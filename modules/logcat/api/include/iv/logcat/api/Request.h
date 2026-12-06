#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/api/LineId.h"
#include "iv/logcat/core/Filter.h"
#include "iv/logcat/core/TextMatch.h"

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
// again. They also apply to what is opened later. A color filter is refused:
// the engine never sees one.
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

// Rows one after another.
struct RowSpan {
  uint64_t first = 0U;
  uint32_t count = 0U;
};

enum CopySource : uint8_t {
  COPY_SOURCE_LOG = 0,
  COPY_SOURCE_RESULTS,
  COPY_SOURCE_MAX,
};

// Asks for rows to copy, from several places of the log or of the search
// results at once. A fetch of rows to show does not take its place. A newer one
// of these from the same list does, if it is still waiting.
struct FetchCopy {
  CopySource from = COPY_SOURCE_LOG;
  std::vector<RowSpan> spans;  // in row order, none over another
  uint64_t ticket = 0U;        // as in FetchRows
};

// Closes what is open and shows the log of a device as it comes, writing it to
// a temporary file. That file stays when the stream ends.
struct StartStream {
  std::string serial;
};

// Ends the stream. What it brought stays open.
struct StopStream {};

// Tries to reach the devices again, starting their server if need be.
struct RetryDevices {};

// What the app can ask of the engine.
using Request = std::variant<OpenFiles, FetchRows, CloseSession, SetFilters,
                             StartSearch, ClearSearch, FetchResults, FetchCopy,
                             StartStream, StopStream, RetryDevices>;

}  // namespace iv::logcat
