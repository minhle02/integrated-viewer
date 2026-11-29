#pragma once

#include <cstdint>

namespace iv::logcat {

// Names a line. It stays valid while rows are added or filtered out.
struct LineId {
  uint32_t segment = 0U;  // position of the file in the list, from 0
  uint64_t line = 0U;     // line number in that file, from 0
};

}  // namespace iv::logcat
