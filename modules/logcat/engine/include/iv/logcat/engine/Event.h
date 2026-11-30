#pragma once

#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/engine/Row.h"

// What the engine tells the app. `run` is the number of the load an event
// belongs to: a newer load has a higher one.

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

using Event = std::variant<LoadProgress, RowCountChanged, RowsReady,
                           LoadFinished, EngineError>;

}  // namespace iv::logcat
