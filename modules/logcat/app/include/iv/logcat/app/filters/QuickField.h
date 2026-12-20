#pragma once

#include <cstdint>

namespace iv::logcat {

// The four fields of the quick filter, in the order the bar shows them.
enum QuickField : uint8_t {
  QUICK_FIELD_PID = 0,
  QUICK_FIELD_TID,
  QUICK_FIELD_TAG,
  QUICK_FIELD_MESSAGE,
  QUICK_FIELD_MAX,
};

// One bit for each QuickField, at the position of its value.
using QuickFieldMask = uint8_t;
static_assert(QUICK_FIELD_MAX <= 8, "QuickFieldMask has too few bits");

}  // namespace iv::logcat
