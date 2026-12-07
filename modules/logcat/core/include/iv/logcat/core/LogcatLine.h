#pragma once

#include <string>

#include "iv/logcat/core/LogLine.h"

namespace iv::logcat {

// A line rebuilt in logcat's own threadtime layout, which is what a copy gives:
//
//   MM-DD HH:MM:SS.mmm  PID  TID L TAG     : message
//
// The PID and TID are right-aligned to 5 characters and the tag padded to 8,
// as logcat does; longer ones are not cut. A line that is not logcat is its
// message. A line logcat wrote rebuilds byte for byte.
class LogcatLine {
 public:
  // Replaces o_out with the rebuilt line.
  static void build(const LogLine& i_line, std::string& o_out);
};

}  // namespace iv::logcat
