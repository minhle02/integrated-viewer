#pragma once

#include <string>

#include "iv/logcat/api/Row.h"
#include "iv/logcat/api/RowText.h"
#include "iv/logcat/core/LogcatLine.h"

namespace iv::logcat {

// What a copied row gives: a logcat line rebuilt from its fields, the same
// whether the row came from the text or from the cache.
class CopyLine {
 public:
  static std::string of(const Row& i_row) {
    std::string line;
    LogcatLine::build(RowText::logLine(i_row), line);
    return line;
  }
};

}  // namespace iv::logcat
