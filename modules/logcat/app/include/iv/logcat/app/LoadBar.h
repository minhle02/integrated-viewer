#pragma once

#include <optional>

#include "iv/logcat/app/AppState.h"

namespace iv::logcat {

// The one bar that says how far the log shown is from whole: during a load of
// files, while the log is checked again after new filters, or both.
class LoadBar {
 public:
  // From 0 to 1, or nothing when the log waits for neither. New filters start
  // it again, also during a load: it then counts what of all the files has
  // been checked with them.
  static std::optional<double> done(const AppState& i_state);
};

}  // namespace iv::logcat
