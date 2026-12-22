#pragma once

#include <cstdint>

namespace iv::logcat {

// Which part of each line a copy takes.
enum CopyField : uint8_t {
  COPY_FIELD_LINE = 0,  // the whole line, rebuilt as logcat writes it
  COPY_FIELD_FILE,      // the name of the file it is in, without the folder
  COPY_FIELD_TIME,      // the date and the clock time
  COPY_FIELD_PID,
  COPY_FIELD_TID,
  COPY_FIELD_LEVEL,  // the letter
  COPY_FIELD_TAG,
  COPY_FIELD_MESSAGE,
  COPY_FIELD_MAX,
};

// What a copy gives.
struct CopyAs {
  CopyField field = COPY_FIELD_LINE;
  // A filter for the field that any of the values matches, not the values.
  bool filter = false;

  bool operator==(const CopyAs&) const = default;
};

}  // namespace iv::logcat
