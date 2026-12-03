#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/engine/Request.h"

namespace iv::logcat {

// Nothing has been copied, or what was asked has been dropped.
struct CopyIdle {};
// Waiting for the lines that were not at hand.
struct CopyCollecting {
  CopySource from = COPY_SOURCE_LOG;
  uint64_t ticket = 0U;
  std::vector<RowSpan> wanted;            // the rows asked for
  std::map<uint64_t, std::string> lines;  // by row: those there are so far
  bool cut = false;                       // more rows were selected than copied
};
// The clipboard has the text.
struct CopyDone {
  uint64_t lineCount = 0U;
  bool cut = false;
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
