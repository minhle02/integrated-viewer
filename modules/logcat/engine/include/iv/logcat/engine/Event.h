#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/engine/Row.h"
#include "iv/ports/DeviceService.h"

// What the engine tells the app. `run` is the number of the load an event
// belongs to: a newer load has a higher one. Loads are numbered from 1, one for
// each OpenFiles, CloseSession and StartStream, and each SetFilters while files
// or a stream are open, so that the app can tell which load its request starts.
// DeviceList belongs to no load. `search` is the number
// of a search within its run: again, a newer one is higher, and 0 is no search
// yet.

namespace iv::logcat {

struct LoadProgress {
  uint64_t run = 0U;
  uint32_t fileIndex = 0U;  // the file being loaded, from 0
  uint32_t fileCount = 0U;
  uint64_t fileBytesDone = 0U;
  uint64_t fileSize = 0U;
  uint64_t lineCount = 0U;  // lines loaded so far, in all files
};

struct RowCountChanged {
  uint64_t run = 0U;
  uint64_t rowCount = 0U;
};

// The answer to FetchRows.
struct RowsReady {
  uint64_t run = 0U;
  uint64_t firstRow = 0U;             // row number of rows[0]
  uint64_t rowCount = 0U;             // all rows there are
  std::optional<uint64_t> anchorRow;  // row of the line asked for, if one was
  std::vector<Row> rows;
  uint64_t ticket = 0U;  // that of the fetch answered
};

struct LoadFinished {
  uint64_t run = 0U;
};

// Without a file, the load has stopped. With one, it goes on with the others.
struct EngineError {
  uint64_t run = 0U;
  std::optional<uint32_t> fileIndex;
  base::Error error;
};

// How far a search has got.
struct SearchProgress {
  uint64_t run = 0U;
  uint64_t search = 0U;
  uint64_t rowsCovered = 0U;  // the rows there were when it started
  uint64_t rowsSearched = 0U;
  uint64_t hitCount = 0U;  // rows of the results so far
};

// Everything the search covers has been searched.
struct SearchFinished {
  uint64_t run = 0U;
  uint64_t search = 0U;
};

// The answer to FetchResults.
struct ResultsReady {
  uint64_t run = 0U;
  uint64_t search = 0U;
  uint64_t firstRow = 0U;  // result number of rows[0]
  uint64_t rowCount = 0U;  // all results there are
  std::optional<uint64_t>
      anchorRow;  // result of the line asked for, if one was
  std::vector<Row> rows;
  uint64_t ticket = 0U;  // that of the fetch answered
};

// The answer to FetchCopy: the rows of its spans, one after another. There are
// fewer if some are not there, or could not be read.
struct CopyReady {
  uint64_t run = 0U;
  uint64_t ticket = 0U;
  std::vector<Row> rows;
};

// Without a file, the search has stopped. With one, it goes on with the others.
struct SearchError {
  uint64_t run = 0U;
  uint64_t search = 0U;
  std::optional<uint32_t> fileIndex;
  base::Error error;
};

// The devices there are now. It is sent when that changes.
struct DeviceList {
  std::vector<ports::Device> devices;
  std::optional<base::Error> error;  // why they cannot be known
};

enum StreamStatus : uint8_t {
  STREAM_STATUS_STARTING = 0,
  STREAM_STATUS_RUNNING,
  STREAM_STATUS_STOPPED,
  STREAM_STATUS_MAX,
};

// How a stream is doing.
struct StreamChanged {
  uint64_t run = 0U;  // the load the stream began with, not the newest
  StreamStatus status = STREAM_STATUS_STARTING;
  std::optional<base::Error> error;  // why it stopped, if not asked to
  // The file the stream is written to. Empty if none could be made.
  std::filesystem::path file = {};
};

using Event =
    std::variant<LoadProgress, RowCountChanged, RowsReady, LoadFinished,
                 EngineError, SearchProgress, SearchFinished, ResultsReady,
                 SearchError, CopyReady, DeviceList, StreamChanged>;

}  // namespace iv::logcat
