#pragma once

#include <variant>

#include "iv/logcat/core/Filter.h"

// What the filters feature asks of its parent.

namespace iv::logcat {

// Give the engine this set, and send FiltersReplied with its answer.
struct FiltersSubmitted {
  FilterSet filters;
};

using FiltersOut = std::variant<FiltersSubmitted>;

}  // namespace iv::logcat
