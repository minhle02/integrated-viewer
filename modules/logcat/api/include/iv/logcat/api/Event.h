#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/api/Panel.h"
#include "iv/logcat/api/Row.h"

// What the engine tells the app. `run` is the number of the load an event
// belongs to: a newer load has a higher one. Loads are numbered from 1, one for
// each OpenFiles and CloseSession, so that the app can tell which load its
// request starts. A change of filters starts no load. `view` is the number of a
// panel's view within its run: a
// SetLayer that changes what a panel shows gives it a new view, which is
// higher. The first view is 0.

namespace iv::logcat {

// The caches of the files opened are being checked, before they are read: the
// file being checked now, from 0. The app may say so while it takes long.
struct CacheChecking {
  uint64_t run = 0U;
  uint32_t fileIndex = 0U;
  uint32_t fileCount = 0U;
};

// What was found of a file's cache, and so how it is read.
enum CacheState : uint8_t {
  CACHE_STATE_SEALED = 0,  // all of it is in the cache, which is read
  CACHE_STATE_RESUMED,     // a writer stopped part way: it is finished now
  CACHE_STATE_BUILT,       // there was none: it is built as the file is read
  CACHE_STATE_FOLLOWED,    // another engine builds it: its blocks are read
  CACHE_STATE_TEXT,        // it is not used: the file is read as text
  CACHE_STATE_MAX,
};

// The check is over, and the load begins. One state per file, in order.
struct CacheChecked {
  uint64_t run = 0U;
  std::vector<CacheState> files;
};

struct LoadProgress {
  uint64_t run = 0U;
  uint32_t fileIndex = 0U;  // the file being loaded, from 0
  uint32_t fileCount = 0U;
  uint64_t fileBytesDone = 0U;
  uint64_t fileSize = 0U;
  uint64_t lineCount = 0U;  // lines loaded so far, in all files
};

// How far a panel has got: the lines it has checked of those it must, and the
// rows that passed. Lines are counted among those that passed the layer below
// the panel's top layer.
struct PanelProgress {
  uint64_t run = 0U;
  Panel panel = PANEL_LOG;
  uint64_t view = 0U;
  uint64_t rowCount = 0U;
  uint64_t linesChecked = 0U;
  uint64_t linesToCheck = 0U;
};

// Everything the panel covers has been checked. A panel that follows a stream
// says this once it has caught up, and goes on growing after.
struct PanelFinished {
  uint64_t run = 0U;
  Panel panel = PANEL_LOG;
  uint64_t view = 0U;
};

// Without a file, the panel has stopped. With one, it goes on with the others.
struct PanelError {
  uint64_t run = 0U;
  Panel panel = PANEL_LOG;
  uint64_t view = 0U;
  std::optional<uint32_t> fileIndex;
  base::Error error;
};

// The answer to FetchRows.
struct RowsReady {
  uint64_t run = 0U;
  Panel panel = PANEL_LOG;
  uint64_t view = 0U;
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

// The answer to FetchCopy: the rows of its spans, one after another. There are
// fewer if some are not there, or could not be read.
struct CopyReady {
  uint64_t run = 0U;
  uint64_t ticket = 0U;
  std::vector<Row> rows;
};

// The lines of one tag.
struct TagCount {
  std::string tag;
  uint64_t lines = 0U;
  // The IDs that wrote them, the one with the most lines first, and how many
  // each wrote.
  std::vector<uint32_t> ids;
  std::vector<uint64_t> idLines;
};

// The answer to CountLinesByTag or to FindLines. With an error, there is
// nothing else in it.
struct ScanDone {
  uint64_t run = 0U;
  uint64_t ticket = 0U;
  uint64_t lineCount = 0U;  // the lines that it covers
  // Something is missing: lines after the limit, or the tags and IDs with the
  // fewest lines, as there are too many.
  bool cut = false;
  std::vector<TagCount> tags;  // of CountLinesByTag, the most lines first
  std::vector<Row> rows;       // of FindLines
  std::optional<base::Error> error;
};

// The answer to ListDays: each day once, as written, in the order of the log.
struct DaysListed {
  uint64_t run = 0U;
  uint64_t ticket = 0U;
  std::vector<std::string> days;
};

using Event =
    std::variant<LoadProgress, PanelProgress, PanelFinished, PanelError,
                 RowsReady, LoadFinished, EngineError, CopyReady, CacheChecking,
                 CacheChecked, ScanDone, DaysListed>;

}  // namespace iv::logcat
