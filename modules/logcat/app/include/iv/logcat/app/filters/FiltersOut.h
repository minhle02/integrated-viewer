#pragma once

#include <variant>
#include <vector>

#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/app/filters/QuickField.h"
#include "iv/logcat/core/Filter.h"

// What the filters feature asks of its parent.

namespace iv::logcat {

// Give the engine these filters as this layer, and send FiltersReplied with its
// answer.
struct FiltersSubmitted {
  Layer layer = LAYER_FILTERS;
  std::vector<Filter> filters;
};

// The filter sets are not the same as they were.
struct SetsChanged {
  std::vector<SetId> changed;  // new ones too
  std::vector<SetId> removed;
};
// A set was opened or closed in the tab.
struct SetsClosedChanged {};
// A quick field matches case where it did not, or the other way.
struct QuickCaseChanged {};
// The recent list of this quick field has a new top.
struct QuickRecentChanged {
  QuickField field = QUICK_FIELD_PID;
};

using FiltersOut =
    std::variant<FiltersSubmitted, SetsChanged, SetsClosedChanged,
                 QuickCaseChanged, QuickRecentChanged>;

}  // namespace iv::logcat
