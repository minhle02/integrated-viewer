#pragma once

#include <variant>
#include <vector>

#include "iv/logcat/core/Filter.h"

// What the filters feature asks of its parent.

namespace iv::logcat {

// Give the engine these filters as this layer, and send FiltersReplied with its
// answer.
struct FiltersSubmitted {
  Layer layer = LAYER_FILTERS;
  std::vector<Filter> filters;
};

using FiltersOut = std::variant<FiltersSubmitted>;

}  // namespace iv::logcat
