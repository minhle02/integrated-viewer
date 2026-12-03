#pragma once

#include <string>
#include <variant>

#include "iv/logcat/engine/Request.h"

// What the copy feature asks of its parent.

namespace iv::logcat {

// Fetch these rows, and send CopyArrived with the same ticket.
struct CopyRowsWanted {
  FetchCopy fetch;
};
// Put this on the clipboard.
struct CopyTextReady {
  std::string text;
};

using CopyOut = std::variant<CopyRowsWanted, CopyTextReady>;

}  // namespace iv::logcat
