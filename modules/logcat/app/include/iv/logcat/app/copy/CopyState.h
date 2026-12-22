#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/api/Request.h"
#include "iv/logcat/api/Row.h"
#include "iv/logcat/app/copy/CopyAs.h"

namespace iv::logcat {

// Nothing has been copied, or what was asked has been dropped.
struct CopyIdle {};
// Waiting for the lines that were not at hand.
struct CopyCollecting {
  Panel from = PANEL_LOG;
  uint64_t ticket = 0U;
  std::vector<RowSpan> wanted;   // the rows asked for
  std::map<uint64_t, Row> rows;  // by row number: those there are so far
  bool cut = false;              // more rows were selected than copied
  CopyAs as;
  std::vector<std::string> files;  // as CopyStarted has them
};
// The clipboard has the text. A filter of no value leaves the clipboard as it
// was.
struct CopyDone {
  uint64_t lineCount = 0U;
  bool cut = false;
  CopyAs as;
  uint64_t valueCount = 0U;  // as CopiedText counts them
};
// Some lines could not be read, so nothing was copied.
struct CopyIncomplete {};
using CopyPhase =
    std::variant<CopyIdle, CopyCollecting, CopyDone, CopyIncomplete>;

struct CopyState {
  CopyPhase phase;
  uint64_t lastTicket = 0U;  // never goes back, so none is reused
};

}  // namespace iv::logcat
