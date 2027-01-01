#pragma once

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/api/LineId.h"
#include "iv/logcat/api/Panel.h"
#include "iv/logcat/core/Filter.h"
#include "iv/ports/FileRef.h"

namespace iv::logcat {

// Closes what is open and loads these files. They are in time order, oldest
// first. One that is opened alone and is still being written, as a stream's is,
// is followed as it grows.
struct OpenFiles {
  std::vector<ports::FileRef> files;
};

// Asks for rows of a panel to show.
struct FetchRows {
  std::variant<uint64_t, LineId> start;  // a row number, or a line
  uint32_t count = 0U;
  // The asker's own number, which the answer repeats.
  uint64_t ticket = 0U;
  Panel panel = PANEL_LOG;
};

// Closes what is open.
struct CloseSession {};

// Which lines a layer covers.
enum LayerExtent : uint8_t {
  // Every line, now and later.
  LAYER_EXTENT_ALL = 0,
  // The lines the log panel has when the engine takes the request, and no later
  // ones: a snapshot. Lines loaded or streamed afterwards are left out until
  // the request is made again.
  LAYER_EXTENT_SHOWN,
  LAYER_EXTENT_MAX,
};

// Sets the filters of a layer, from now on. What is open is checked again in
// place, and what is loaded or streamed meanwhile goes on. Every panel whose
// top layer is this one or above it starts again, with a new view number. The
// layers also apply to what is opened later, except the time and search
// layers, which an open starts empty.
//
// A color filter is refused: the engine never sees one. An empty list is an
// empty layer, which lets every line through and covers every line whatever
// the extent.
struct SetLayer {
  Layer layer = LAYER_FILTERS;
  std::vector<Filter> filters;
  LayerExtent extent = LAYER_EXTENT_ALL;
};

// Rows one after another.
struct RowSpan {
  uint64_t first = 0U;
  uint32_t count = 0U;
};

// Asks for rows to copy, from several places of a panel at once. A fetch of
// rows to show does not take its place. A newer one of these from the same
// panel does, if it is still waiting.
struct FetchCopy {
  Panel from = PANEL_LOG;
  std::vector<RowSpan> spans;  // in row order, none over another
  uint64_t ticket = 0U;        // as in FetchRows
};

// Which ID the lines of a tag are counted by.
enum TagCountId : uint8_t {
  TAG_COUNT_ID_PID = 0,
  TAG_COUNT_ID_TID,
  TAG_COUNT_ID_MAX,
};

// Counts the lines of each tag and PID, or of each tag and TID. It covers all
// the lines loaded when it starts, whatever the layers let through. A line that
// is not logcat does not count.
//
// This and FindLines are scans: each reads the log once, behind any load,
// recheck or fetch, and is answered by one ScanDone. They run one after
// another. A load that takes the place of theirs ends them, with an error.
struct CountLinesByTag {
  uint64_t ticket = 0U;  // as in FetchRows
  TagCountId id = TAG_COUNT_ID_PID;
};

// Finds the first lines that match, in the order of the log, among those that
// CountLinesByTag covers.
struct FindLines {
  uint64_t ticket = 0U;
  Predicate where;  // with at least one condition
  uint32_t limit = 0U;
};

// Asks which days the lines loaded so far have. It reads nothing.
struct ListDays {
  uint64_t ticket = 0U;  // as in FetchRows
};

// What the app can ask of the engine.
using Request = std::variant<OpenFiles, FetchRows, CloseSession, SetLayer,
                             FetchCopy, CountLinesByTag, FindLines, ListDays>;

}  // namespace iv::logcat
