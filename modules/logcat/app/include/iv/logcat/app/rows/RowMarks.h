#pragma once

#include <span>
#include <vector>

#include "iv/logcat/api/Row.h"
#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/core/Filter.h"

namespace iv::logcat {

// The filters that mark rows, which are compared to tell whether the marks must
// be made again.
struct MarkRules {
  // The enabled color filters of the list, and then the enabled positive
  // filters the engine has, each in the order of its set.
  std::vector<Filter> filters;
};

// Which filters match the rows the app holds. The engine never sees a color
// filter, so the app finds them.
class RowMarks {
 public:
  // The rules for the filters as they are now.
  static MarkRules rulesOf(const FiltersState& i_state);

  // Whether two rules are the same filters, in the same order.
  static bool same(const MarkRules& i_left, const MarkRules& i_right);

  // The ids of the filters that match each row, in the order of the rules. A
  // filter whose pattern is not valid marks nothing. Compiles the rules once,
  // and parses the line of each row.
  static std::vector<std::vector<FilterId>> of(const MarkRules& i_rules,
                                               std::span<const Row> i_rows);
};

}  // namespace iv::logcat
