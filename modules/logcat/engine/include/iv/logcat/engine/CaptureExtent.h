#pragma once

#include <cstdint>

namespace iv::logcat {

// How much of a capture there is.
struct CaptureExtent {
  uint64_t size = 0U;  // bytes that may be read
  bool ended = false;  // no more will come
};

}  // namespace iv::logcat
