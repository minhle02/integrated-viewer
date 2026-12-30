#pragma once

#include <array>
#include <cstdint>

namespace iv::logcat {

// A place that shows the log, with settings of its own.
enum LogViewKind : uint8_t {
  LOG_VIEW_KIND_PAGE = 0,  // the log and the search results of the Logcat page
  LOG_VIEW_KIND_WIDGET,    // the logcat widget of the Integrated page
  LOG_VIEW_KIND_MAX,
};

// The most lines of text that one message takes, for each view.
using MaxLinesOfViews = std::array<uint32_t, LOG_VIEW_KIND_MAX>;

class MaxLines {
 public:
  static constexpr uint32_t LEAST = 1U;  // the default
  static constexpr uint32_t MOST = 10U;

  // Whether a number is from LEAST to MOST.
  static constexpr bool fits(const int64_t i_lines) {
    return i_lines >= int64_t{LEAST} && i_lines <= int64_t{MOST};
  }
};

}  // namespace iv::logcat
