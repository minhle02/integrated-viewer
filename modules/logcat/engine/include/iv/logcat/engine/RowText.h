#pragma once

#include <string_view>

#include "iv/logcat/engine/Row.h"

namespace iv::logcat {

// The text of a row's fields.
class RowText {
 public:
  // The part of the row's line. It is valid for as long as the row is there and
  // unchanged, so do not keep it past a temporary row.
  static std::string_view of(const Row& i_row, const TextRange i_range) {
    return std::string_view(i_row.line).substr(i_range.offset, i_range.length);
  }
};

}  // namespace iv::logcat
