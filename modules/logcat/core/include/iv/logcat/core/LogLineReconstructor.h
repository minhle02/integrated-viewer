#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "iv/logcat/core/LogLine.h"

namespace iv::logcat {

// The parts of a shown row, in the order they are joined.
enum ShownField : uint8_t {
  SHOWN_FIELD_TIME = 0,  // the date, one space, and the clock time
  SHOWN_FIELD_PID,
  SHOWN_FIELD_TID,
  SHOWN_FIELD_LEVEL,
  SHOWN_FIELD_TAG,
  SHOWN_FIELD_MESSAGE,
  SHOWN_FIELD_MAX,
};

// Where each part is in a shown row. An empty part has length 0.
struct ShownParts {
  struct Part {
    size_t offset = 0U;
    size_t length = 0U;
  };
  std::array<Part, SHOWN_FIELD_MAX> parts{};
};

// The text of a row as the table shows it, which is what a search matches: the
// time, PID, TID, level, tag and message, joined by one space, with no padding
// and no ':'. Empty fields are left out. A line that is not logcat is its
// message. The line number is not part of it.
//
// Both the text and the cache pipelines build it from the fields, so a search
// gives the same hits from either.
class ShownRow {
 public:
  // Replaces o_out with the row's text. With o_parts, also says where each
  // part is in it.
  static void build(const LogLine& i_line, std::string& o_out,
                    ShownParts* o_parts = nullptr);
};

}  // namespace iv::logcat
